import contextlib
import io
import unittest
from unittest.mock import patch

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
from plot_pressure_temperature import main


class PlotTests(unittest.TestCase):
    def tearDown(self):
        plt.close("all")

    def test_phases_markers_and_averages(self):
        for phase in ("solid", "liquid"):
            with (
                self.subTest(phase=phase),
                patch(
                    "sys.argv",
                    [
                        "plot",
                        "--phase",
                        phase,
                        "--equilibrated-at",
                        "80",
                        "--average-from",
                        "120",
                    ],
                ),
                patch("matplotlib.pyplot.show"),
                patch("matplotlib.figure.Figure.savefig") as save,
                contextlib.redirect_stdout(io.StringIO()),
            ):
                main()
                fig = plt.gcf()
                self.assertIsNone(fig._suptitle)
                self.assertEqual(
                    save.call_args.args[0].name, f"pressure_temperature_{phase}.png"
                )
                self.assertEqual(
                    save.call_args.args[0].parent.name, f"{phase}_temperature_pressure"
                )
                for ax in fig.axes:
                    time, values = ax.lines[0].get_data()
                    np.testing.assert_allclose(ax.lines[1].get_xdata(), [80] * 2)
                    np.testing.assert_allclose(ax.lines[2].get_xdata(), [120] * 2)
                    self.assertAlmostEqual(time[0], 0.002)
                    mean_line = ax.collections[0].get_segments()[0]
                    np.testing.assert_allclose(mean_line[:, 0], [120, time.max()])
                    np.testing.assert_allclose(
                        mean_line[:, 1], values[time >= 120].mean()
                    )
                fig.canvas.draw()
                plt.close(fig)

    def test_invalid_averaging_times(self):
        for start in ("50", "9999", "nan"):
            with (
                self.subTest(start=start),
                patch(
                    "sys.argv",
                    [
                        "plot",
                        "--equilibrated-at",
                        "100",
                        "--average-from",
                        start,
                    ],
                ),
                contextlib.redirect_stderr(io.StringIO()),
            ):
                with self.assertRaises(SystemExit) as error:
                    main()
                self.assertEqual(error.exception.code, 2)


if __name__ == "__main__":
    unittest.main()
