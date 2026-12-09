import math

BODIES = 5
STEPS = 200000
DT = 0.01
G = 1.0
DAYS_PER_YEAR = 365.24
SOLAR_MASS = 39.47841760435743
MOD = 65521


class Body:
    def __init__(self, x, y, z, vx, vy, vz, mass):
        self.x = x
        self.y = y
        self.z = z
        self.vx = vx
        self.vy = vy
        self.vz = vz
        self.mass = mass


def make_bodies():
    bodies = [
        Body(0.0, 0.0, 0.0, 0.0, 0.0, 0.0, SOLAR_MASS),
        Body(4.84143144e+00, -1.16032004e+00, -1.03622044e-01,
             1.66007664e-03 * DAYS_PER_YEAR, 7.69901118e-03 * DAYS_PER_YEAR,
             -6.90460016e-05 * DAYS_PER_YEAR, 9.54791938e-04 * SOLAR_MASS),
        Body(8.34336671e+00, 4.12479856e+00, -4.03523417e-01,
             -2.76742510e-03 * DAYS_PER_YEAR, 4.99852801e-03 * DAYS_PER_YEAR,
             2.30417297e-05 * DAYS_PER_YEAR, 2.85885980e-04 * SOLAR_MASS),
        Body(1.28943695e+01, -1.51111514e+01, -2.23307578e-01,
             2.96460137e-03 * DAYS_PER_YEAR, 2.37847173e-03 * DAYS_PER_YEAR,
             -2.96589568e-05 * DAYS_PER_YEAR, 4.36624404e-05 * SOLAR_MASS),
        Body(1.53796971e+01, -2.59193146e+01, 1.79258772e-01,
             2.68067772e-03 * DAYS_PER_YEAR, 1.62824170e-03 * DAYS_PER_YEAR,
             -9.51592254e-05 * DAYS_PER_YEAR, 5.15138902e-05 * SOLAR_MASS),
    ]
    px = 0.0
    py = 0.0
    pz = 0.0
    for k in range(BODIES):
        px = px + bodies[k].vx * bodies[k].mass
        py = py + bodies[k].vy * bodies[k].mass
        pz = pz + bodies[k].vz * bodies[k].mass
    bodies[0].vx = -px / SOLAR_MASS
    bodies[0].vy = -py / SOLAR_MASS
    bodies[0].vz = -pz / SOLAR_MASS
    return bodies


def advance(bodies):
    for i in range(BODIES):
        for j in range(i + 1, BODIES):
            bi = bodies[i]
            bj = bodies[j]
            dx = bj.x - bi.x
            dy = bj.y - bi.y
            dz = bj.z - bi.z
            distSq = dx * dx + dy * dy + dz * dz
            mag = DT / (distSq * math.sqrt(distSq))
            bi.vx = bi.vx + dx * mag * bj.mass
            bi.vy = bi.vy + dy * mag * bj.mass
            bi.vz = bi.vz + dz * mag * bj.mass
            bj.vx = bj.vx - dx * mag * bi.mass
            bj.vy = bj.vy - dy * mag * bi.mass
            bj.vz = bj.vz - dz * mag * bi.mass
    for i in range(BODIES):
        b = bodies[i]
        b.x = b.x + b.vx * DT
        b.y = b.y + b.vy * DT
        b.z = b.z + b.vz * DT


def energy(bodies):
    e = 0.0
    for i in range(BODIES):
        b = bodies[i]
        e = e + 0.5 * b.mass * (b.vx * b.vx + b.vy * b.vy + b.vz * b.vz)
    for i in range(BODIES):
        for j in range(i + 1, BODIES):
            bi = bodies[i]
            bj = bodies[j]
            dx = bi.x - bj.x
            dy = bi.y - bj.y
            dz = bi.z - bj.z
            distSq = dx * dx + dy * dy + dz * dz
            dist = math.sqrt(distSq)
            e = e - G * bi.mass * bj.mass / dist
    return e


def main():
    bodies = make_bodies()
    for _step in range(STEPS):
        advance(bodies)
    e = energy(bodies)
    total = 0
    q = int(abs(e) * 1e9)
    total = (total * 31 + (q % MOD)) % MOD
    for k in range(BODIES):
        v = int(bodies[k].x * 1000.0)
        norm = ((v % MOD) + MOD) % MOD
        total = (total * 31 + norm) % MOD
    print(BODIES)
    print(total)


if __name__ == "__main__":
    main()
