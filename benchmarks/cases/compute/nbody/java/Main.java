public class Main {
    static final int BODIES = 5;
    static final int STEPS = 200000;
    static final double DT = 0.01;
    static final double G = 1.0;
    static final double DAYS_PER_YEAR = 365.24;
    static final double SOLAR_MASS = 39.47841760435743;
    static final long MOD = 65521;

    static class Body {
        double x;
        double y;
        double z;
        double vx;
        double vy;
        double vz;
        double mass;

        Body(double x, double y, double z, double vx, double vy, double vz, double mass) {
            this.x = x;
            this.y = y;
            this.z = z;
            this.vx = vx;
            this.vy = vy;
            this.vz = vz;
            this.mass = mass;
        }
    }

    static Body[] makeBodies() {
        Body[] bodies = new Body[] {
            new Body(0.0, 0.0, 0.0, 0.0, 0.0, 0.0, SOLAR_MASS),
            new Body(4.84143144e+00, -1.16032004e+00, -1.03622044e-01,
                    1.66007664e-03 * DAYS_PER_YEAR, 7.69901118e-03 * DAYS_PER_YEAR,
                    -6.90460016e-05 * DAYS_PER_YEAR, 9.54791938e-04 * SOLAR_MASS),
            new Body(8.34336671e+00, 4.12479856e+00, -4.03523417e-01,
                    -2.76742510e-03 * DAYS_PER_YEAR, 4.99852801e-03 * DAYS_PER_YEAR,
                    2.30417297e-05 * DAYS_PER_YEAR, 2.85885980e-04 * SOLAR_MASS),
            new Body(1.28943695e+01, -1.51111514e+01, -2.23307578e-01,
                    2.96460137e-03 * DAYS_PER_YEAR, 2.37847173e-03 * DAYS_PER_YEAR,
                    -2.96589568e-05 * DAYS_PER_YEAR, 4.36624404e-05 * SOLAR_MASS),
            new Body(1.53796971e+01, -2.59193146e+01, 1.79258772e-01,
                    2.68067772e-03 * DAYS_PER_YEAR, 1.62824170e-03 * DAYS_PER_YEAR,
                    -9.51592254e-05 * DAYS_PER_YEAR, 5.15138902e-05 * SOLAR_MASS),
        };
        double px = 0.0;
        double py = 0.0;
        double pz = 0.0;
        for (int k = 0; k < BODIES; ++k) {
            px = px + bodies[k].vx * bodies[k].mass;
            py = py + bodies[k].vy * bodies[k].mass;
            pz = pz + bodies[k].vz * bodies[k].mass;
        }
        bodies[0].vx = -px / SOLAR_MASS;
        bodies[0].vy = -py / SOLAR_MASS;
        bodies[0].vz = -pz / SOLAR_MASS;
        return bodies;
    }

    static void advance(Body[] bodies) {
        for (int i = 0; i < BODIES; ++i) {
            for (int j = i + 1; j < BODIES; ++j) {
                Body bi = bodies[i];
                Body bj = bodies[j];
                double dx = bj.x - bi.x;
                double dy = bj.y - bi.y;
                double dz = bj.z - bi.z;
                double distSq = dx * dx + dy * dy + dz * dz;
                double mag = DT / (distSq * Math.sqrt(distSq));
                bi.vx = bi.vx + dx * mag * bj.mass;
                bi.vy = bi.vy + dy * mag * bj.mass;
                bi.vz = bi.vz + dz * mag * bj.mass;
                bj.vx = bj.vx - dx * mag * bi.mass;
                bj.vy = bj.vy - dy * mag * bi.mass;
                bj.vz = bj.vz - dz * mag * bi.mass;
            }
        }
        for (int i = 0; i < BODIES; ++i) {
            Body b = bodies[i];
            b.x = b.x + b.vx * DT;
            b.y = b.y + b.vy * DT;
            b.z = b.z + b.vz * DT;
        }
    }

    static double energy(Body[] bodies) {
        double e = 0.0;
        for (int i = 0; i < BODIES; ++i) {
            Body b = bodies[i];
            e = e + 0.5 * b.mass * (b.vx * b.vx + b.vy * b.vy + b.vz * b.vz);
        }
        for (int i = 0; i < BODIES; ++i) {
            for (int j = i + 1; j < BODIES; ++j) {
                Body bi = bodies[i];
                Body bj = bodies[j];
                double dx = bi.x - bj.x;
                double dy = bi.y - bj.y;
                double dz = bi.z - bj.z;
                double distSq = dx * dx + dy * dy + dz * dz;
                double dist = Math.sqrt(distSq);
                e = e - G * bi.mass * bj.mass / dist;
            }
        }
        return e;
    }

    public static void main(String[] args) {
        Body[] bodies = makeBodies();
        for (int step = 0; step < STEPS; ++step) {
            advance(bodies);
        }
        double e = energy(bodies);
        long total = 0;
        long q = (long) (Math.abs(e) * 1e9);
        total = (total * 31 + (q % MOD)) % MOD;
        for (int k = 0; k < BODIES; ++k) {
            long v = (long) (bodies[k].x * 1000.0);
            long norm = ((v % MOD) + MOD) % MOD;
            total = (total * 31 + norm) % MOD;
        }
        System.out.println(BODIES);
        System.out.println(total);
    }
}
