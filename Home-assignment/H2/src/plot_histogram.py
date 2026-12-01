from pathlib import Path

import numpy as np
import matplotlib.pyplot as plt


csv_file = Path(__file__).parent / "data" / "sampled_r1.csv"
data = np.genfromtxt(csv_file, delimiter=",", names=True)

step = data["step"]
x1 = data["x"]
y1 = data["y"]
z1 = data["z"]
r1 = data["r"]

csv_file = Path(__file__).parent / "data" / "sampled_r2.csv"
data = np.genfromtxt(csv_file, delimiter=",", names=True)

x2 = data["x"]
y2 = data["y"]
z2 = data["z"]
r2 = data["r"]

r1_r2 = np.concatenate((r1, r2))
joined = np.concatenate((step, step))


def rho(r, Z):
    return Z**3 * 4*r**2 * np.exp(-2*Z*r)

r_list = np.linspace(0,5, 1000)
plt.plot(r_list, rho(r_list, 2), label = 'Z = 2')
plt.plot(r_list, rho(r_list, 27/16), label = 'Z = 27/16')
plt.hist(r1_r2, bins=100, density = True)
plt.xlabel("r")
plt.ylabel("Frequency")
plt.legend()

plt.show()

def theta(x1, y1, z1, x2, y2, z2):
    dot_product = x1*x2 + y1*y2 + z1*z2
    length_r1 = np.sqrt(x1**2 + y1**2 + z1**2)
    length_r2 = np.sqrt(x2**2 + y2**2 + z2**2)

    return np.acos(dot_product/(length_r1 * length_r2))

x_dist = np.zeros(len(step))
for i in range(len(step)):
    x_dist[i] = np.cos(theta(x1[i],y1[i],z1[i],x2[i],y2[i],z2[i]))


plt.hist(x_dist, bins=50, density = True)
plt.xlabel("x")
plt.ylabel("Frequency")
plt.legend()
plt.show()