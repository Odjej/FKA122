#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <gsl/gsl_rng.h>
#include <gsl/gsl_randist.h>

#include "lattice.h"
#include "potential.h"
#include "tools.h"
#include "verlet.h"

void 
scale_speeds(double **velocities, int n_atoms, double dt, double tau_T, double T_t, double T_eq ){
    // Simple velocity rescaling, used to bring the instantaneous
    // temperature closer to the chosen target.
    double alpha_T = 1. + 2.*dt / (tau_T) * (T_eq - T_t) / T_t;

    for(int i = 0; i < n_atoms; i++){
        for(int j = 0; j < 3; j++){
            velocities[i][j] *= sqrt(alpha_T);
        }
    }
}

void 
scale_positions(double **positions, int n_atoms, double dt, double tau_P, double P_t, double P_eq, double kappa_T){
    // Rescale all positions isotropically to reduce the pressure difference.
    double alpha_P = 1 - kappa_T*dt / (tau_P) * (P_eq - P_t);

    for(int i = 0; i < n_atoms; i++){
        for(int j = 0; j < 3; j++){
            positions[i][j] *= cbrt(alpha_P); // cubic root
        }
    }
}

void
scale_lattice_param(double *lattice_param, double dt, double tau_P, double P_t, double P_eq, double kappa_T){
    // The simulation box and lattice parameter must be changed in the same way.
    double alpha_P = 1 - kappa_T*dt / (tau_P) * (P_eq - P_t);
    *lattice_param *= cbrt(alpha_P);
}

double calculate_pressure(double volume, double kinetic_energy, double virial)
{
    // Pressure in the code units used by the potential.
    return (2.0 * kinetic_energy / 3.0 + virial) / volume;
}

double calculate_temperature(double n_atoms, double **velocities, double *masses){
    // The factor 3*n_atoms corresponds to the three velocity components.
    double T_sum = 0.0;
    double boltzmann = 8.617333262E-5;
    for(int i = 0; i < n_atoms; i++){
        for(int j = 0; j < 3; j++){
            T_sum += masses[i] * velocities[i][j] *  velocities[i][j];
        }
    }
    return T_sum / (3 * n_atoms * boltzmann);
}



// Thermostat target as a function of the step.
// Solid: constant T_eq. Liquid: hold at T_melt, ramp linearly down to T_eq,
// then stay at T_eq.
static double target_temperature(int i, bool solid, double T_eq,
                                 double T_melt, int melt_steps, int cool_steps)
{
    if (solid) {
        return T_eq;
    }
    if (i <= melt_steps) {
        return T_melt;
    }
    if (i <= melt_steps + cool_steps) {
        double frac = (double)(i - melt_steps) / cool_steps;
        return T_melt + frac * (T_eq - T_melt);
    }
    return T_eq;
}

static int generate_trajectory_velocities(bool solid)
{
    // This run produces a CSV file with positions and velocities.
    // The first scaling_steps are used to equilibrate the system.
    int N = 4;
    double lattice_param = 4.03230237;
    int n_atoms = 4 * N * N * N;
    int total_timesteps = 200000;
    double dt = .002; // chosen from analysis
    double T_eq = (solid ? 500.0 : 700.0) + 273.15;
    double tau_T = dt * 300;
    double tau_P = dt * 300;
    bool steady_state = false;
    double pressure_conversion = 1.602176634E11;
    double P_eq = 1.E5 / pressure_conversion;
    double kappa_T = pressure_conversion / 76.E9;

    // Equilibration schedule (liquid only uses T_melt, melt_steps, cool_steps)
    double T_melt = 1500.0;        // K, well above melting 
    int melt_steps = 30000;        // hold at T_melt
    int cool_steps = 20000;        // linear ramp T_melt -> T_eq
    int scaling_steps = 100000;    // total equilibration with scaling on
    int output_stride = 10;        // store every 10th step after equilibration

    double **positions = create_2D_array(n_atoms, 3);
    double **forces = create_2D_array(n_atoms, 3);
    double **accelerations = create_2D_array(n_atoms, 3);
    double **velocities = create_2D_array(n_atoms, 3);
    double *masses = malloc(sizeof(double) * n_atoms);
    const double AL_mass = 0.00279640;
    const char *filename = solid
        ? "data/solid_trajectories_velocities.csv"
        : "data/liquid_trajectories_velocities.csv";
    const char *log_filename = solid
        ? "data/solid_equilibration_log.csv"
        : "data/liquid_equilibration_log.csv";
    FILE *file = NULL;
    FILE *log_file = NULL;
    gsl_rng *r = NULL;
    int result = EXIT_FAILURE;

    if (!positions || !forces || !accelerations || !velocities || !masses) {
        fprintf(stderr, "Failed to allocate trajectory simulation state.\n");
        goto cleanup;
    }

    gsl_rng_env_setup();
    r = gsl_rng_alloc(gsl_rng_default);
    if (!r) {
        fprintf(stderr, "Failed to allocate random number generator.\n");
        goto cleanup;
    }

    // Start in an FCC lattice and add small, reproducible
    // displacements so that the atoms begin in slightly different positions.
    init_fcc(positions, N, lattice_param);
    gsl_rng_set(r, 42);
    for (int i = 0; i < n_atoms; i++) {
        masses[i] = AL_mass;
        for (int j = 0; j < 3; j++) {
            positions[i][j] += lattice_param * 0.065 * (1 - 2 * gsl_rng_uniform(r));
            velocities[i][j] = 0;
        }
    }

    double potential_energy;
    double virial;
    calculate(&potential_energy, &virial, forces, positions,
              N * lattice_param, n_atoms);
    calculate_acceleration(accelerations, forces, n_atoms, masses);

    // Create separate output files for the trajectories and equilibration data.
    file = fopen(filename, "w");
    if (!file) {
        perror(filename);
        goto cleanup;
    }
    log_file = fopen(log_filename, "w");
    if (!log_file) {
        perror(log_filename);
        goto cleanup;
    }

    fprintf(log_file, "step,T_target,T,P,E_pot,lattice_param\n");

    fprintf(file, "time_ps");
    for (int i = 0; i < n_atoms; i++) {
        fprintf(file, ",atom_%d_x,atom_%d_y,atom_%d_z"
                      ",atom_%d_vx,atom_%d_vy,atom_%d_vz",
                i, i, i, i, i, i);
    }
    fputc('\n', file);

    for (int i = 0; i <= total_timesteps; i++) {
        if (i > 0) {
            // Advance the full system by one velocity Verlet step.
            velocity_verlet_one_step(accelerations, forces, positions, velocities,
                                     dt, N * lattice_param, n_atoms, masses,
                                     &potential_energy, &virial);

            // Stop the thermostat/barostat once the requested equilibration
            // period has passed, so the following trajectory is less controlled.
            if (i > scaling_steps) {
                steady_state = true;
            }
            if (!steady_state) {
                double T_target = target_temperature(i, solid, T_eq, T_melt,
                                                     melt_steps, cool_steps);
                double temperature = calculate_temperature(n_atoms, velocities, masses);
                double kinetic_energy = calculate_kinetic_energy(velocities, masses, n_atoms);
                double pressure = calculate_pressure(pow(N * lattice_param, 3),
                                                     kinetic_energy, virial);

                // Write some equilibration values every 100 steps so we can
                // check whether temperature and pressure are approaching their targets.
                if (i % 100 == 0) {
                    fprintf(log_file, "%d,%.6g,%.6g,%.6g,%.8g,%.8g\n",
                            i, T_target, temperature,
                            pressure * pressure_conversion / 1.E9, // GPa
                            potential_energy, lattice_param);
                }

                // Couple the system to the temperature and pressure targets.
                scale_positions(positions, n_atoms, dt, tau_P, pressure, P_eq, kappa_T);
                scale_speeds(velocities, n_atoms, dt, tau_T, temperature, T_target);
                scale_lattice_param(&lattice_param, dt, tau_P, pressure, P_eq, kappa_T);
                calculate(&potential_energy, &virial, forces, positions,
                          N * lattice_param, n_atoms);
                calculate_acceleration(accelerations, forces, n_atoms, masses);
            }
        }

        // Save the positions and velocities only after equilibration.
        // Output is sampled every few steps to keep the file manageable.
        if (i > scaling_steps && (i - scaling_steps) % output_stride == 0) {
            fprintf(file, "%.12g", dt * i);
            for (int atom = 0; atom < n_atoms; atom++) {
                fprintf(file, ",%.12g,%.12g,%.12g,%.12g,%.12g,%.12g",
                        positions[atom][0], positions[atom][1], positions[atom][2],
                        velocities[atom][0], velocities[atom][1], velocities[atom][2]);
            }
            fputc('\n', file);
        }
    }

    result = (ferror(file) || ferror(log_file)) ? EXIT_FAILURE : EXIT_SUCCESS;
    if (fclose(file) != 0) {
        perror("fclose");
        result = EXIT_FAILURE;
    }
    file = NULL;
    if (fclose(log_file) != 0) {
        perror("fclose");
        result = EXIT_FAILURE;
    }
    log_file = NULL;

cleanup:
    if (file) {
        fclose(file);
    }
    if (log_file) {
        fclose(log_file);
    }
    if (r) {
        gsl_rng_free(r);
    }
    if (positions) {
        destroy_2D_array(positions, n_atoms);
    }
    if (forces) {
        destroy_2D_array(forces, n_atoms);
    }
    if (accelerations) {
        destroy_2D_array(accelerations, n_atoms);
    }
    if (velocities) {
        destroy_2D_array(velocities, n_atoms);
    }
    free(masses);
    return result;
}

static int run_default(void)
{
    // Run a general thermodynamic simulation and save the results to CSV.
    int N = 4;
    double lattice_param = 4.03230237;
    int n_atoms = 4 * N * N * N;
    int total_timesteps = 200000;
    double dt = .002;
    
    double T_eq = 1200 + 273.15;
    double T_aim = 700 + 273.15;
    bool melt = true;


    double temperature;
    double pressure;

    double tau_T = dt * 300;
    double tau_P = dt * 300;

    double pressure_conversion = 1.602176634E11;

    double P_eq = 1.E5 / pressure_conversion;
    double kappa_T = pressure_conversion / 76.E9;

    double **positions = create_2D_array(n_atoms, 3);
    double **forces = create_2D_array(n_atoms, 3);
    double **accelerations = create_2D_array(n_atoms, 3);
    double **velocities = create_2D_array(n_atoms, 3);
    
    double *masses = malloc(sizeof(double) * n_atoms);
    
    double potential_energy;
    double kinetic_energy;
    double total_energy;
    double virial;
    
    bool steady_state = false;

    const double AL_mass = 0.00279640;

    // The initial structure is FCC, with a small random perturbation
    // added to avoid placing every atom in a perfectly symmetric setup.
    init_fcc(positions, N, lattice_param);
    
    const gsl_rng_type * T;
    gsl_rng * r;
    gsl_rng_env_setup();
    T = gsl_rng_default;
    r = gsl_rng_alloc(T);
    int seed = 42;
    gsl_rng_set(r, seed);

    for(int i = 0; i < n_atoms; i++){
        masses[i] = AL_mass;
        for(int j = 0; j < 3; j++){
            positions[i][j] += lattice_param * 0.065 * (1- 2 *gsl_rng_uniform(r));
            velocities[i][j] = 0;
        }
    }


    calculate(&potential_energy, &virial, forces, positions, N * lattice_param, n_atoms);
    calculate_acceleration(accelerations, forces, n_atoms, masses);
    
    // Open the thermodynamic log and one file for each of ten sampled atoms.
    FILE *file = fopen("data/pressure_temperature_over_time_fixed units.csv", "w");
    
    FILE *files[10];
    char filename[50];

    for(int i = 0; i < 10; i++){
        snprintf(filename, sizeof(filename), "data/positions_%d.csv", i);
        files[i] = fopen(filename, "w");
        fprintf(files[i], "time,x,y,z,steady_state\n");
    }
    
    fprintf(file, "time,potential_energy,kinetic_energy,total_energy,temperature,pressure,lattice_param,steady_state\n");

    printf("Running simulations \n");
    for (int i = 0; i < total_timesteps; i++) {
        // Propagate positions and velocities one timestep with velocity Verlet.
        velocity_verlet_one_step(accelerations, forces, positions, velocities, dt, lattice_param * N, n_atoms, masses, &potential_energy, &virial);
        kinetic_energy = calculate_kinetic_energy(velocities, masses, n_atoms);
        total_energy = potential_energy + kinetic_energy;

        // Calculate the current state from the updated velocities and forces.
        pressure = calculate_pressure(pow(N * lattice_param, 3), kinetic_energy, virial);
        temperature = calculate_temperature(n_atoms, velocities, masses);
        
        // After 100000 steps, assume that the main equilibration is finished.
        if(steady_state == false){
            if(i > 100000){
                steady_state = true;
            }}

        // Temperature and pressure scaling is applied during equilibration,
        // but not once steady_state is reached.
        if(steady_state == false){
        scale_positions(positions, n_atoms, dt, tau_P, pressure, P_eq, kappa_T);
        scale_speeds(velocities, n_atoms, dt, tau_T, temperature, T_eq);
        scale_lattice_param(&lattice_param, dt, tau_P, pressure, P_eq, kappa_T);
        }

        calculate(&potential_energy, NULL, forces, positions, N * lattice_param, n_atoms);
        calculate_acceleration(accelerations, forces, n_atoms, masses);

        fprintf(file, "%.4f,%.12f,%.12f,%.12f,%.12f,%.12f,%.12f,%d\n", dt * (1 + i) ,potential_energy, kinetic_energy, total_energy, temperature, pressure * pressure_conversion / 1e9, lattice_param, steady_state);
        if ((i + 1) % 2000 == 0){
            // Lower the target temperature in steps of 50 K every 2000 steps.
            if(T_eq > T_aim && melt){
                T_eq = fmax(T_aim, T_eq - 50);
            }
            printf("Timestep %d done \n", (1 + i));

            for(int j = 0; j < 10; j++){
                fprintf(files[j], "%.4f,%.12f,%.12f,%.12f,%d\n", dt * (1 + i), positions[j*10][0], positions[j*10][1], positions[j*10][2], steady_state);
            }
        }
    }
    for(int i = 0; i < 10; i++){
        fclose(files[i]);
        }
    fclose(file);

    destroy_2D_array(positions, n_atoms);
    destroy_2D_array(velocities, n_atoms);
    destroy_2D_array(forces, n_atoms);
    destroy_2D_array(accelerations, n_atoms);
    free(masses);
    gsl_rng_free(r);
    return 0;
}

static int run_task1(void)
{
    // Scan lattice parameters and calculate the corresponding potential energy.
    int N = 4;
    int n_atoms = 4 * N * N * N;
    double **positions = create_2D_array(n_atoms, 3);
    FILE *file = fopen("data/lattice_potential_energy.csv", "w");

    for (int i = 1; i < 200; i++) {
        double lattice_param = 3.5 + 0.01 * i;
        init_fcc(positions, N, lattice_param);

        double potential_energy = get_energy_AL(positions, N * lattice_param, n_atoms);
        fprintf(file, "%.6f,%.6f,\n", lattice_param, potential_energy);
    }

    fclose(file);
    destroy_2D_array(positions, n_atoms);
    return 0;
}

static int run_task2(void)
{
    // Compare energy conservation for several timestep lengths.
    int N = 4;
    double lattice_param = 4.03230237;
    int n_atoms = 4 * N * N * N;
    const double AL_mass = 0.00279640;
    const double fs = 1e-3;   // 1 fs = 0.001 ps

    double dt_fs[] = {0.5, 1, 2, 4, 6, 8, 12, 16, 18, 20, 24};
    int n_dt = sizeof(dt_fs) / sizeof(dt_fs[0]);
    double t_total = 5000.0 * fs;        // same physical time (5 ps) for every dt

    double **positions = create_2D_array(n_atoms, 3);
    double **forces = create_2D_array(n_atoms, 3);
    double **accelerations = create_2D_array(n_atoms, 3);
    double **velocities = create_2D_array(n_atoms, 3);
    double *masses = malloc(sizeof(double) * n_atoms);


    gsl_rng_env_setup();
    gsl_rng *r = gsl_rng_alloc(gsl_rng_default);

    for (int k = 0; k < n_dt; k++) {
        double dt = dt_fs[k] * fs;
        int total_timesteps = (int)(t_total / dt);

        // Identical starting configuration for every dt
        init_fcc(positions, N, lattice_param);
        gsl_rng_set(r, 42);
        for (int i = 0; i < n_atoms; i++) {
            masses[i] = AL_mass;
            for (int j = 0; j < 3; j++) {
                positions[i][j] += lattice_param * 0.065 * (1 - 2 * gsl_rng_uniform(r));
                velocities[i][j] = 0;
            }
        }

        double potential_energy, kinetic_energy, total_energy;
        calculate(&potential_energy, NULL, forces, positions,
                  N * lattice_param, n_atoms);
        calculate_acceleration(accelerations, forces, n_atoms, masses);

        char filename[128];
        snprintf(filename, sizeof(filename), "data/energies_dt_%.1ffs.csv", dt_fs[k]);
        FILE *file = fopen(filename, "w");
        if (!file) { perror("fopen"); return 1; }
        fprintf(file, "time_fs,potential_energy,kinetic_energy,total_energy\n");

        // Log t = 0 so we can plot E_tot(t) - E_tot(0)
        kinetic_energy = calculate_kinetic_energy(velocities, masses, n_atoms);
        fprintf(file, "%.6e,%.12f,%.12f,%.12f\n", 0.0, potential_energy,
                kinetic_energy, potential_energy + kinetic_energy);

        printf("dt = %.1f fs, %d steps\n", dt_fs[k], total_timesteps);
        for (int i = 0; i < total_timesteps; i++) {
            velocity_verlet_one_step(accelerations, forces, positions, velocities, dt,
                                     lattice_param * N, n_atoms, masses,
                                     &potential_energy, NULL);
            kinetic_energy = calculate_kinetic_energy(velocities, masses, n_atoms);
            total_energy = potential_energy + kinetic_energy;

            fprintf(file, "%.6e,%.12f,%.12f,%.12f\n", dt_fs[k] * (i + 1),
                    potential_energy, kinetic_energy, total_energy);

            // Stop early if the run has blown up
            if (!isfinite(total_energy)) {
                printf("  energy diverged at step %d, stopping this dt\n", i + 1);
                break;
            }
        }
        fclose(file);
    }

    destroy_2D_array(positions, n_atoms);
    destroy_2D_array(velocities, n_atoms);
    destroy_2D_array(forces, n_atoms);
    destroy_2D_array(accelerations, n_atoms);
    free(masses);
    gsl_rng_free(r);
    return 0;
}

int run(int argc, char *argv[])
{
    // The command-line argument decides which simulation to run.
    if (argc == 1) {
        return run_default();
    }
    if (argc == 3 && strcmp(argv[1], "trajectory") == 0) {
        if (strcmp(argv[2], "solid") == 0) {
            return generate_trajectory_velocities(true);
        }
        if (strcmp(argv[2], "liquid") == 0) {
            return generate_trajectory_velocities(false);
        }
    }
    if (argc == 2) {
        if (strcmp(argv[1], "task1") == 0) {
            return run_task1();
        }
        if (strcmp(argv[1], "task2") == 0) {
            return run_task2();
        }
    }

    fprintf(stderr, "Usage: %s [task1|task2|trajectory solid|liquid]\n", argv[0]);
    return EXIT_FAILURE;
}
