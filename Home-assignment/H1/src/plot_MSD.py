import numpy as np

N = 256
dtau = 0.02  # ps: dt * output_stride = 0.002 * 10


def load(fname):
    data = np.loadtxt(fname, delimiter=",", skiprows=1)
    M = data.shape[0]
    arr = data[:, 1:].reshape(M, N, 6)
    return arr[:, :, :3].copy(), arr[:, :, 3:].copy()  # pos, vel (Å, Å/ps)


def msd(pos, lmax, stride=1):
    """Direct algorithm: average over particles and time origins."""
    M = pos.shape[0]
    out = np.zeros(lmax + 1)
    for l in range(lmax + 1):
        d = (
            pos[l:M:stride] - pos[: M - l : stride]
            if stride > 1
            else pos[l:] - pos[: M - l]
        )
        out[l] = np.mean(np.sum(d**2, axis=2))
    return out


pos_s, _ = load("data/solid_trajectories_velocities.csv")
pos_l, _ = load("data/liquid_trajectories_velocities.csv")

lmax = pos_s.shape[0] // 4
t = np.arange(lmax + 1) * dtau
msd_s = msd(pos_s, lmax)
msd_l = msd(pos_l, lmax)
