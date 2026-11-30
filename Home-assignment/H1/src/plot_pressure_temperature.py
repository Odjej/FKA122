import argparse
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Plot solid or liquid temperature and pressure."
    )
    parser.add_argument("--phase", choices=("solid", "liquid"), default="liquid")
    parser.add_argument(
        "--equilibrated-at",
        type=float,
        default=100.0,
        metavar="PS",
        help="Identified equilibration",
    )
    parser.add_argument(
        "--average-from",
        type=float,
        default=150.0,
        metavar="PS",
        help="Time-averaging start",
    )
    args = parser.parse_args()
    data_path = (
        Path(__file__).resolve().parent
        / f"{args.phase}_temperature_pressure"
        / "pressure_temperature_over_time_fixed units.csv"
    )

    time, temperature, pressure = np.loadtxt(
        data_path, delimiter=",", skiprows=1, usecols=(0, 4, 5), ndmin=2
    ).T
    temperature = temperature - 273.15
    pressure = pressure * 10_000  # GPa to bar.
    if not (
        np.isfinite(args.equilibrated_at)
        and np.isfinite(args.average_from)
        and time.min() <= args.equilibrated_at <= args.average_from <= time.max()
    ):
        parser.error(
            f"Choose {time.min():g} <= equilibrated-at <= average-from "
            f"<= {time.max():g} ps"
        )
    averaging = time >= args.average_from

    average_temperature = temperature[averaging].mean()
    average_pressure = pressure[averaging].mean()
    print(
        f"{args.phase.title()} averages from {args.average_from:g} ps onward "
        f"({averaging.sum()} samples):"
    )
    print(f"  Temperature: {average_temperature:.6f} °C")
    print(f"  Pressure:    {average_pressure:.9f} bar")

    fig, (temperature_ax, pressure_ax) = plt.subplots(
        2, 1, sharex=True, figsize=(11, 8), layout="constrained"
    )

    temperature_ax.plot(time, temperature, linewidth=0.7, color="tab:red", alpha=0.8)
    temperature_ax.set_xlabel("Time (ps)")
    temperature_ax.tick_params(axis="x", labelbottom=True)
    temperature_ax.set_ylabel("Temperature (°C)")

    pressure_ax.plot(time, pressure, linewidth=0.7, color="tab:blue", alpha=0.8)
    pressure_ax.set_xlabel("Time (ps)")
    pressure_ax.set_ylabel("Pressure (bar)")
    for ax, average, unit in (
        (temperature_ax, average_temperature, "°C"),
        (pressure_ax, average_pressure, "bar"),
    ):
        ax.axvline(
            args.equilibrated_at,
            color="tab:purple",
            linestyle=":",
            linewidth=2,
            label=f"Identified equilibration at {args.equilibrated_at:g} ps",
        )
        ax.axvline(
            args.average_from,
            color="tab:green",
            linestyle=":",
            linewidth=2,
            label=f"Time-average start at {args.average_from:g} ps",
        )
        ax.axvspan(args.average_from, time.max(), color="tab:green", alpha=0.06)
        ax.hlines(
            average,
            args.average_from,
            time.max(),
            color="black",
            linestyle="--",
            linewidth=1.2,
            label=f"Mean: {average:.4g} {unit}",
        )
        ax.set_xlim(time.min(), time.max())
        ax.grid(True, alpha=0.2)
        ax.legend(loc="upper left", bbox_to_anchor=(1.01, 1), frameon=False)

    output_path = data_path.with_name(f"pressure_temperature_{args.phase}.png")
    fig.savefig(output_path, dpi=150)
    print(f"Saved plot to {output_path}")
    plt.show()


if __name__ == "__main__":
    main()
