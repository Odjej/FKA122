
import os
import re
import glob

import numpy as np
import pandas as pd
import matplotlib.pyplot as plt
from scipy.stats import linregress


base_dir = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
data_dir = os.path.join(base_dir, "data")
fig_dir = os.path.join(base_dir, "figures")

os.makedirs(fig_dir, exist_ok=True)


# Parameters
max_lag_fraction = 0.2
sample_stride = 1

# Liquid: linear fitting interval
liquid_fit_start = 0.3
liquid_fit_end = 0.9

# Solid: plateau averaging interval
solid_fit_start = 0.7
solid_fit_end = 1.0


def calculate_msd(filename, max_lag_fraction=0.2, sample_stride=1):

    df = pd.read_csv(filename)

    # Identify particle indices
    atom_indices = sorted({
        int(re.match(r"atom_(\d+)_x$", col).group(1))
        for col in df.columns
        if re.match(r"atom_(\d+)_x$", col)
    })

    N = len(atom_indices)

    # Extract positions: shape (M, N, 3)
    position_columns = [
        [f"atom_{i}_x", f"atom_{i}_y", f"atom_{i}_z"]
        for i in atom_indices
    ]

    positions = np.stack(
        [df[cols].to_numpy(dtype=float) for cols in position_columns],
        axis=1
    )

    # Subsample trajectory
    positions = positions[::sample_stride]
    time = df["time_ps"].to_numpy()[::sample_stride]

    M = len(time)

    # Maximum lag
    l_max = min(max(1, int(max_lag_fraction * M)), M - 1)

    # Calculate MSD
    msd = np.zeros(l_max + 1)

    for l in range(l_max + 1):

        displacement = positions[l:] - positions[:M-l]
        squared_displacement = np.sum(displacement**2, axis=2)

        msd[l] = np.mean(squared_displacement)

    # Time lag
    lag_time = time[:l_max + 1] - time[0]

    return lag_time, msd, N, M, l_max


# Find trajectory files
files = sorted(glob.glob(
    os.path.join(data_dir, "*_trajectories_velocities.csv")
))

if not files:
    raise FileNotFoundError(f"No trajectory files found in {data_dir}")


# Store results
diffusion_results = []
solid_results = []


# ----------------------------------
# Figure 1: Combined MSD comparison
# ----------------------------------

fig, ax = plt.subplots(figsize=(6, 4))


# ----------------------------------
# Figure 2: Liquid MSD and linear fit
# ----------------------------------

fig_liquid, ax_liquid = plt.subplots(figsize=(6, 4))


for filename in files:

    lag_time, msd, N, M, l_max = calculate_msd(
        filename,
        max_lag_fraction=max_lag_fraction,
        sample_stride=sample_stride
    )

    name = os.path.basename(filename).replace(
        "_trajectories_velocities.csv", ""
    )

    label = name.capitalize()


    # Save MSD data
    output = pd.DataFrame({
        "time_lag_ps": lag_time,
        "MSD": msd
    })

    output.to_csv(
        os.path.join(data_dir, f"{name}_msd.csv"),
        index=False
    )


    # Plot original MSD in comparison figure
    ax.plot(
        lag_time[1:],
        msd[1:],
        label=label
    )


    # ----------------------------------
    # Liquid: linear fit and diffusion
    # ----------------------------------

    if "liquid" in name.lower():

        t_start = liquid_fit_start * lag_time[-1]
        t_end = liquid_fit_end * lag_time[-1]

        fit_mask = (
            (lag_time >= t_start) &
            (lag_time <= t_end)
        )

        fit = linregress(
            lag_time[fit_mask],
            msd[fit_mask]
        )

        slope = fit.slope
        intercept = fit.intercept
        r_squared = fit.rvalue**2

        # Einstein relation (3D)
        Ds = slope / 6

        # Convert to SI units
        Ds_SI = Ds * 1e-8

        diffusion_results.append({
            "System": name,
            "Ds (A²/ps)": Ds,
            "Ds (m²/s)": Ds_SI,
            "Slope": slope,
            "Intercept": intercept,
            "R²": r_squared
        })


        # Plot liquid MSD in separate linear-scale figure
        ax_liquid.plot(
            lag_time[1:],
            msd[1:],
            label="Liquid MSD"
        )

        # Plot regression line
        t_fit = lag_time[fit_mask]
        msd_fit = slope * t_fit + intercept

        ax_liquid.plot(
            t_fit,
            msd_fit,
            "--",
            linewidth=2,
            label=f"Linear fit ($D_s$ = {Ds:.4f} Å²/ps)"
        )


        # Print liquid results
        print(f"\n{name.upper()}:")
        print(f"  Fit interval: {t_start:.3f} - {t_end:.3f} ps")
        print(f"  Slope: {slope:.6f} Å²/ps")
        print(f"  Ds = {Ds:.6f} Å²/ps")
        print(f"  Ds = {Ds_SI:.4e} m²/s")
        print(f"  R² = {r_squared:.5f}")


    # ----------------------------------
    # Solid: determine MSD plateau
    # ----------------------------------

    elif "solid" in name.lower():

        t_start = solid_fit_start * lag_time[-1]
        t_end = solid_fit_end * lag_time[-1]

        fit_mask = (
            (lag_time >= t_start) &
            (lag_time <= t_end)
        )

        # Average MSD in plateau region
        plateau = np.mean(msd[fit_mask])
        plateau_std = np.std(msd[fit_mask])

        solid_results.append({
            "System": name,
            "MSD plateau (A²)": plateau,
            "Plateau std (A²)": plateau_std
        })

        # Plot constant plateau line
        ax.hlines(
            plateau,
            t_start,
            t_end,
            colors="black",
            linestyles="--",
            label=f"{label} plateau = {plateau:.4f} Å²"
        )

        print(f"\n{name.upper()}:")
        print(f"  MSD plateau = {plateau:.6f} Å²")
        print(f"  Plateau standard deviation = {plateau_std:.6f} Å²")


    else:
        print(f"\nWarning: Could not classify {name} as liquid or solid.")


    print(
        f"  N={N}, M={M}, l_max={l_max}, "
        f"maximum lag={lag_time[-1]:.3f} ps"
    )


# ----------------------------------
# Save numerical results
# ----------------------------------

if diffusion_results:

    pd.DataFrame(diffusion_results).to_csv(
        os.path.join(data_dir, "diffusion_coefficients.csv"),
        index=False
    )

if solid_results:

    pd.DataFrame(solid_results).to_csv(
        os.path.join(data_dir, "solid_msd_plateau.csv"),
        index=False
    )


# ----------------------------------
# Format Figure 1: MSD comparison
# ----------------------------------

ax.set_yscale("log")

ax.set_xlabel(r"Time lag $t$ (ps)")
ax.set_ylabel(r"Mean squared displacement ($\mathrm{\AA}^2$)")

ax.legend(fontsize=8)
ax.grid(alpha=0.3, which="both")

fig.tight_layout()

fig.savefig(
    os.path.join(fig_dir, "msd_comparison.png"),
    dpi=300
)


# ----------------------------------
# Format Figure 2: Liquid MSD fit
# ----------------------------------

ax_liquid.set_xlabel(r"Time lag $t$ (ps)")
ax_liquid.set_ylabel(
    r"Mean squared displacement ($\mathrm{\AA}^2$)"
)

ax_liquid.legend()
ax_liquid.grid(alpha=0.3)

fig_liquid.tight_layout()

fig_liquid.savefig(
    os.path.join(fig_dir, "msd_liquid_fit.png"),
    dpi=300
)


plt.show()
