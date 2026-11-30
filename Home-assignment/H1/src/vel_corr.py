import os
import numpy as np
import matplotlib.pyplot as plt

base_dir = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
data_dir = os.path.join(base_dir, "data")
fig_dir = os.path.join(base_dir, "figures")
os.makedirs(fig_dir, exist_ok=True)

N = 256
dtau = 0.02          # ps = dt * output_stride
lmax = 500           # lags kept (10 ps)
n_chunks = 5
kB, m = 8.617333e-5, 0.0027964    # eV/K, eV ps^2/Å^2

# ---------- load ----------
def load_vel(fname):
    data = np.loadtxt(os.path.join(data_dir, fname), delimiter=",", skiprows=1)
    M = data.shape[0]
    return data[:, 1:].reshape(M, N, 6)[:, :, 3:].copy()   # (M, N, 3), Å/ps

vel = load_vel("liquid_trajectories_velocities.csv")
vel = vel[: (len(vel) // n_chunks) * n_chunks]              # equal-length chunks
chunks = np.array_split(vel, n_chunks)
M = chunks[0].shape[0]

# ---------- VACF: direct and FFT ----------
def vacf_direct(v, lmax):
    Mv = v.shape[0]
    return np.array([np.mean(np.sum(v[l:] * v[:Mv - l], axis=2))
                     for l in range(lmax + 1)])

def vacf_fft(v):
    Mv = v.shape[0]
    H = np.fft.rfft(v, n=2 * Mv, axis=0)               # zero-padded, L = 2M
    P = np.sum(np.abs(H) ** 2, axis=(1, 2))            # sum over particles, x/y/z
    S = np.fft.irfft(P, n=2 * Mv)[:Mv]                 # S_l = N (M-l) Phi_l
    phi = S / (N * (Mv - np.arange(Mv)))
    return phi, P

phi_dir = np.mean([vacf_direct(c, lmax) for c in chunks], axis=0)
res = [vacf_fft(c) for c in chunks]
phi_fft = np.mean([r[0][:lmax + 1] for r in res], axis=0)
P_sum = np.mean([r[1] for r in res], axis=0)

t = np.arange(lmax + 1) * dtau
print("max |direct - FFT| =", np.max(np.abs(phi_dir - phi_fft)))
print(f"Phi(0) = {phi_dir[0]:.3f} Å^2/ps^2 -> T = {m * phi_dir[0] / (3 * kB):.1f} K")

# ---------- raw FFT power spectrum (Å^2/ps) ----------
# dtau * P/(N*M) is the transform of the biased correlation, so it is
# directly comparable to Phi_hat(omega).
omega_raw = 2 * np.pi * np.fft.rfftfreq(2 * M, d=dtau)      # rad/ps
Phi_raw = dtau * P_sum / (N * M)

# ---------- Phi_hat(omega) = 2 * int Phi(t) cos(wt) dt ----------
omega = np.linspace(0, 100, 1001)                           # rad/ps
w = np.ones_like(phi_fft); w[0] = 0.5                       # trapezoid rule
Phi_hat = 2 * dtau * np.cos(np.outer(omega, t)) @ (w * phi_fft)

D_spec = Phi_hat[0] / 6                                     # Å^2/ps
print(f"Phi_hat(0) = {Phi_hat[0]:.4f} Å^2/ps")
print(f"D_s (spectrum) = {D_spec:.4f} Å^2/ps = {D_spec * 1e-8:.3e} m^2/s")
print(f"Phi_raw(0)/6   = {Phi_raw[0] / 6:.4f} Å^2/ps  (cross-check)")

# running integral D(t) = (1/3) int_0^t Phi dt'
D_run = (np.cumsum(w * phi_fft) * dtau) / 3
print(f"D_s (running integral at t_max) = {D_run[-1]:.4f} Å^2/ps")

# ---------- save ----------
np.savetxt(os.path.join(data_dir, "liquid_vacf.csv"),
           np.column_stack([t, phi_dir, phi_fft, D_run]), delimiter=",",
           header="t_ps,phi_direct,phi_fft,D_running_A2_per_ps")
np.savetxt(os.path.join(data_dir, "liquid_spectrum.csv"),
           np.column_stack([omega, Phi_hat]), delimiter=",",
           header="omega_rad_per_ps,Phi_hat_A2_per_ps")
np.savetxt(os.path.join(data_dir, "liquid_power_raw.csv"),
           np.column_stack([omega_raw, Phi_raw]), delimiter=",",
           header="omega_rad_per_ps,Phi_raw_A2_per_ps")

# ---------- VACF ----------
fig, axs = plt.subplots(1, 2, figsize=(10, 4))
for ax, tmax in zip(axs, (t[-1], 1.0)):
    sel = t <= tmax
    ax.plot(t[sel], phi_dir[sel] / phi_dir[0], label="Direct")
    ax.plot(t[sel], phi_fft[sel] / phi_fft[0], "--", label="FFT")
    ax.axhline(0, color="gray", lw=0.5)
    ax.set_xlabel("Time (ps)")
    ax.set_ylabel(r"$\Phi(t)/\Phi(0)$")
axs[0].legend()
axs[1].legend()

fig.tight_layout()
fig.savefig(os.path.join(fig_dir, "vacf_liquid.png"))

# ---------- spectrum ----------
fig, ax = plt.subplots(figsize=(6, 4))
ax.plot(omega, Phi_hat, label=r"$\hat\Phi(\omega)$ (cosine transform)")
sel = omega_raw <= omega[-1]
ax.plot(omega_raw[sel], Phi_raw[sel], lw=0.5, alpha=0.5, label="Raw FFT power spectrum")
ax.set_xlabel(r"$\omega$ (rad/ps)")
ax.set_ylabel(r"$\hat\Phi(\omega)$ (Å$^2$/ps)")
ax.legend()
fig.tight_layout()
fig.savefig(os.path.join(fig_dir, "spectrum_liquid.png"))
plt.show()