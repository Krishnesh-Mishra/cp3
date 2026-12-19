#include <cmath>
#include <cstdint>
#include <iostream>

const int BODIES = 5;
const int STEPS = 200000;
const double DT = 0.01;
const double G = 1.0;
const double DAYS_PER_YEAR = 365.24;
const double SOLAR_MASS = 39.47841760435743;
const std::int64_t MOD = 65521;

struct Body {
    double x;
    double y;
    double z;
    double vx;
    double vy;
    double vz;
    double mass;
};

Body* make_bodies() {
    Body* bodies = new Body[BODIES]{
        {0.0, 0.0, 0.0, 0.0, 0.0, 0.0, SOLAR_MASS},
        {4.84143144e+00, -1.16032004e+00, -1.03622044e-01,
         1.66007664e-03 * DAYS_PER_YEAR, 7.69901118e-03 * DAYS_PER_YEAR,
         -6.90460016e-05 * DAYS_PER_YEAR, 9.54791938e-04 * SOLAR_MASS},
        {8.34336671e+00, 4.12479856e+00, -4.03523417e-01,
         -2.76742510e-03 * DAYS_PER_YEAR, 4.99852801e-03 * DAYS_PER_YEAR,
         2.30417297e-05 * DAYS_PER_YEAR, 2.85885980e-04 * SOLAR_MASS},
        {1.28943695e+01, -1.51111514e+01, -2.23307578e-01,
         2.96460137e-03 * DAYS_PER_YEAR, 2.37847173e-03 * DAYS_PER_YEAR,
         -2.96589568e-05 * DAYS_PER_YEAR, 4.36624404e-05 * SOLAR_MASS},
        {1.53796971e+01, -2.59193146e+01, 1.79258772e-01,
         2.68067772e-03 * DAYS_PER_YEAR, 1.62824170e-03 * DAYS_PER_YEAR,
         -9.51592254e-05 * DAYS_PER_YEAR, 5.15138902e-05 * SOLAR_MASS},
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

void advance(Body* bodies) {
    for (int i = 0; i < BODIES; ++i) {
        for (int j = i + 1; j < BODIES; ++j) {
            Body& bi = bodies[i];
            Body& bj = bodies[j];
            double dx = bj.x - bi.x;
            double dy = bj.y - bi.y;
            double dz = bj.z - bi.z;
            double distSq = dx * dx + dy * dy + dz * dz;
            double mag = DT / (distSq * std::sqrt(distSq));
            bi.vx = bi.vx + dx * mag * bj.mass;
            bi.vy = bi.vy + dy * mag * bj.mass;
            bi.vz = bi.vz + dz * mag * bj.mass;
            bj.vx = bj.vx - dx * mag * bi.mass;
            bj.vy = bj.vy - dy * mag * bi.mass;
            bj.vz = bj.vz - dz * mag * bi.mass;
        }
    }
    for (int i = 0; i < BODIES; ++i) {
        Body& b = bodies[i];
        b.x = b.x + b.vx * DT;
        b.y = b.y + b.vy * DT;
        b.z = b.z + b.vz * DT;
    }
}

double energy(Body* bodies) {
    double e = 0.0;
    for (int i = 0; i < BODIES; ++i) {
        Body& b = bodies[i];
        e = e + 0.5 * b.mass * (b.vx * b.vx + b.vy * b.vy + b.vz * b.vz);
    }
    for (int i = 0; i < BODIES; ++i) {
        for (int j = i + 1; j < BODIES; ++j) {
            Body& bi = bodies[i];
            Body& bj = bodies[j];
            double dx = bi.x - bj.x;
            double dy = bi.y - bj.y;
            double dz = bi.z - bj.z;
            double distSq = dx * dx + dy * dy + dz * dz;
            double dist = std::sqrt(distSq);
            e = e - G * bi.mass * bj.mass / dist;
        }
    }
    return e;
}

int main() {
    Body* bodies = make_bodies();
    for (int step = 0; step < STEPS; ++step) {
        advance(bodies);
    }
    double e = energy(bodies);
    std::int64_t total = 0;
    std::int64_t q = static_cast<std::int64_t>(std::fabs(e) * 1e9);
    total = (total * 31 + (q % MOD)) % MOD;
    for (int k = 0; k < BODIES; ++k) {
        std::int64_t v = static_cast<std::int64_t>(bodies[k].x * 1000.0);
        std::int64_t norm = ((v % MOD) + MOD) % MOD;
        total = (total * 31 + norm) % MOD;
    }
    std::cout << BODIES << '\n' << total << '\n';
    delete[] bodies;
}
