from pathlib import Path

import matplotlib
import numpy as np

matplotlib.use("TkAgg")  # Open an interactive window instead of an inline image.
import matplotlib.pyplot as plt
from matplotlib.lines import Line2D

start_time = 204.0
data_dir = Path(__file__).resolve().parent

fig = plt.figure(figsize=(10, 8), layout="constrained")
ax = fig.add_subplot(111, projection="3d")
largest_displacement = -1.0

for i in range(10):
    data = np.loadtxt(
        data_dir / f"positions_{i}.csv", delimiter=",", skiprows=1, ndmin=2
    )
    data = data[data[:, 0] >= start_time]
    if len(data) == 0:
        raise ValueError(f"Atom {i + 1}: no samples at or after t = {start_time:g}")

    x = data[:, 1]
    y = data[:, 2]
    z = data[:, 3]

    positions = data[:, 1:4]
    ranges = np.ptp(positions, axis=0)
    axis = int(np.argmax(ranges))
    if ranges[axis] > largest_displacement:
        largest_displacement = float(ranges[axis])
        first, last = sorted(
            (np.argmin(positions[:, axis]), np.argmax(positions[:, axis]))
        )
        largest_atom = i + 1
        largest_axis = "xyz"[axis]
        endpoint_times = data[[first, last], 0]
        endpoint_positions = positions[[first, last], axis]

    (line,) = ax.plot(x, y, z, label=f"Atom {i + 1}", linewidth=1.5, alpha=0.8)
    ax.scatter(
        x[0],
        y[0],
        z[0],
        facecolors="none",
        edgecolors=line.get_color(),
        marker="o",
        s=90,
        linewidths=2,
        depthshade=False,
    )
    ax.scatter(
        x[-1],
        y[-1],
        z[-1],
        color=line.get_color(),
        marker="x",
        s=80,
        linewidths=2,
        depthshade=False,
    )

print(
    f"Maximum 1D displacement for t >= {start_time:g} ps: {largest_displacement:.6f} Å"
)
print(
    f"Atom {largest_atom}, {largest_axis}-axis: "
    f"{endpoint_positions[0]:.6f} Å at {endpoint_times[0]:g} ps -> "
    f"{endpoint_positions[1]:.6f} Å at {endpoint_times[1]:g} ps"
)

ax.set_xlabel("x [Å]")
ax.set_ylabel("y [Å]")
ax.set_zlabel("z [Å]")

ax.set_aspect("equal")
ax.view_init(elev=25, azim=-55)
ax.mouse_init(rotate_btn=1, pan_btn=2, zoom_btn=3)
handles, _ = ax.get_legend_handles_labels()
handles.extend(
    [
        Line2D(
            [],
            [],
            color="black",
            marker="o",
            markerfacecolor="none",
            linestyle="none",
            markersize=8,
            markeredgewidth=2,
            label="Start",
        ),
        Line2D(
            [],
            [],
            color="black",
            marker="x",
            linestyle="none",
            markersize=8,
            markeredgewidth=2,
            label="End",
        ),
    ]
)
ax.legend(handles=handles, loc="upper left", bbox_to_anchor=(1.02, 1), frameon=False)

output_path = data_dir / "3d_plot.png"
fig.savefig(output_path, dpi=300, bbox_inches="tight")
print(f"Saved plot to {output_path}")

plt.show(block=True)
