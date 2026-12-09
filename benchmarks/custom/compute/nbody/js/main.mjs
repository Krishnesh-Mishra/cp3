const BODIES = 5;
const STEPS = 200000;
const DT = 0.01;
const G = 1.0;
const DAYS_PER_YEAR = 365.24;
const SOLAR_MASS = 39.47841760435743;
const MOD = 65521;

class Body {
    constructor(x, y, z, vx, vy, vz, mass) {
        this.x = x;
        this.y = y;
        this.z = z;
        this.vx = vx;
        this.vy = vy;
        this.vz = vz;
        this.mass = mass;
    }
}

function makeBodies() {
    const bodies = [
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
    ];
    let px = 0.0;
    let py = 0.0;
    let pz = 0.0;
    for (let k = 0; k < BODIES; ++k) {
        px = px + bodies[k].vx * bodies[k].mass;
        py = py + bodies[k].vy * bodies[k].mass;
        pz = pz + bodies[k].vz * bodies[k].mass;
    }
    bodies[0].vx = -px / SOLAR_MASS;
    bodies[0].vy = -py / SOLAR_MASS;
    bodies[0].vz = -pz / SOLAR_MASS;
    return bodies;
}

function advance(bodies) {
    for (let i = 0; i < BODIES; ++i) {
        for (let j = i + 1; j < BODIES; ++j) {
            const bi = bodies[i];
            const bj = bodies[j];
            const dx = bj.x - bi.x;
            const dy = bj.y - bi.y;
            const dz = bj.z - bi.z;
            const distSq = dx * dx + dy * dy + dz * dz;
            const mag = DT / (distSq * Math.sqrt(distSq));
            bi.vx = bi.vx + dx * mag * bj.mass;
            bi.vy = bi.vy + dy * mag * bj.mass;
            bi.vz = bi.vz + dz * mag * bj.mass;
            bj.vx = bj.vx - dx * mag * bi.mass;
            bj.vy = bj.vy - dy * mag * bi.mass;
            bj.vz = bj.vz - dz * mag * bi.mass;
        }
    }
    for (let i = 0; i < BODIES; ++i) {
        const b = bodies[i];
        b.x = b.x + b.vx * DT;
        b.y = b.y + b.vy * DT;
        b.z = b.z + b.vz * DT;
    }
}

function energy(bodies) {
    let e = 0.0;
    for (let i = 0; i < BODIES; ++i) {
        const b = bodies[i];
        e = e + 0.5 * b.mass * (b.vx * b.vx + b.vy * b.vy + b.vz * b.vz);
    }
    for (let i = 0; i < BODIES; ++i) {
        for (let j = i + 1; j < BODIES; ++j) {
            const bi = bodies[i];
            const bj = bodies[j];
            const dx = bi.x - bj.x;
            const dy = bi.y - bj.y;
            const dz = bi.z - bj.z;
            const distSq = dx * dx + dy * dy + dz * dz;
            const dist = Math.sqrt(distSq);
            e = e - G * bi.mass * bj.mass / dist;
        }
    }
    return e;
}

const bodies = makeBodies();
for (let step = 0; step < STEPS; ++step) {
    advance(bodies);
}
const e = energy(bodies);
let total = 0;
const q = Math.trunc(Math.abs(e) * 1e9);
total = (total * 31 + (q % MOD)) % MOD;
for (let k = 0; k < BODIES; ++k) {
    const v = Math.trunc(bodies[k].x * 1000.0);
    const norm = ((v % MOD) + MOD) % MOD;
    total = (total * 31 + norm) % MOD;
}
console.log(BODIES);
console.log(total);
