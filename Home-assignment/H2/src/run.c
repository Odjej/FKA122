#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include "tools.h"
#include <gsl/gsl_rng.h>
#include <gsl/gsl_randist.h>

const double ALPHA = 0.1;
const int dimensions = 3;
const double displacement_factor = 1.5;


double
trial_wave_function(double *r1, double *r2, double r12){
    double r1_norm = vector_norm(r1, dimensions);
    double r2_norm = vector_norm(r2, dimensions);

    return exp(-2 * r1_norm) * exp(-2*r2_norm) * exp(r12/(2 * (1 + ALPHA * r12)));
}

double local_energy(double *r1, double *r2, double r12){
    double r1_hat[dimensions];
    double r2_hat[dimensions];

    for (int i = 0; i < dimensions; i++) {
        r1_hat[i] = r1[i];
        r2_hat[i] = r2[i];
    }

    normalize_vector(r1_hat, dimensions);
    normalize_vector(r2_hat, dimensions);

    double r1_hat_minus_r2_hat[dimensions];
    double r1_minus_r2[dimensions];

    elementwise_subtraction(r1_hat_minus_r2_hat, r1_hat, r2_hat, dimensions);
    elementwise_subtraction(r1_minus_r2, r1, r2, dimensions);

    double upper_multiplication = dot_product(r1_hat_minus_r2_hat, r1_minus_r2, dimensions);

    return -4 + upper_multiplication / (r12 *  (1 + ALPHA * r12) * (1 + ALPHA * r12)) - 1 / (r12 * pow((1 + ALPHA * r12), 3)) - 1 / (4 * pow((1 + ALPHA * r12), 4)) + 1 / r12;
}   

void
displace_position(double *r, double *r_new, gsl_rng *rng){
    for(int i = 0; i < dimensions; i++){
        r_new[i] = r[i] + displacement_factor*(gsl_rng_uniform(rng) - 0.5);
    }   
}

int
run(
    int argc,
    char *argv[]
   )
{
    double r1[dimensions];
    double r2[dimensions];

    double r12;

    double r1_new[dimensions];
    double r2_new[dimensions];

    int total_steps = 1E6;
    int burn_in = 8E4;
    double w_old;
    double w_new;

    FILE *file_r1 = fopen("data/sampled_r1.csv", "w");
    FILE *file_r2 = fopen("data/sampled_r2.csv", "w");

    fprintf(file_r1, "step,x,y,z,r\n");
    fprintf(file_r2, "step,x,y,z,r\n");


    const gsl_rng_type * T;
    gsl_rng * rng;
    gsl_rng_env_setup();
    T = gsl_rng_default;
    rng = gsl_rng_alloc(T);
    int seed = 42;
    gsl_rng_set(rng, seed);

    int accepted = 0;
    double energy_sum = 0;
    for (int i = 0; i < 3; i++) {
        r1[i] = gsl_rng_uniform(rng);
        r2[i] = gsl_rng_uniform(rng);
    }
    
    r12 = distance_between_vectors(r1, r2, dimensions);

    w_old = pow(trial_wave_function(r1, r2, r12), 2);


    for(int step = 0; step < total_steps; step++){
        displace_position(r1, r1_new, rng);
        displace_position(r2, r2_new, rng);
        
        double r12_new = distance_between_vectors(r1_new, r2_new, dimensions);
        w_new = pow(trial_wave_function(r1_new, r2_new, r12_new), 2);
    
        if (gsl_rng_uniform(rng) < fmin(1.0, w_new/w_old)){
            
            for(int i = 0; i < dimensions; i++){
                r1[i] = r1_new[i];
                r2[i] = r2_new[i];
            }
            r12 = r12_new;
            w_old = w_new;
            accepted++;    
        }
        if ((step +1) % 1000 == 0){
            printf("Current acceptance rate: %f \n", (double) accepted/step);
        }
        if (step >= burn_in){
            energy_sum += local_energy(r1, r2, r12);
            fprintf(file_r1, "%d,%f,%f,%f,%f\n", step, r1[0], r1[1], r1[2], vector_norm(r1, dimensions));
            fprintf(file_r2, "%d,%f,%f,%f,%f\n", step, r2[0], r2[1], r2[2], vector_norm(r1, dimensions));


        }

    }
    double energy = energy_sum / (total_steps - burn_in);
    double acceptance_rate = (double)accepted / total_steps;

    printf("Local Energy = %f  \n", energy);
    printf("Acceptance rate = %f \n", acceptance_rate);
    
    gsl_rng_free(rng);

    return 0;
}
