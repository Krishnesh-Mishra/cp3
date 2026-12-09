import std;
import math;

let BODIES: i64 = 5;
let STEPS: i64 = 200000;
let DT: f64 = 0.01;
let G: f64 = 1.0;
let DAYS_PER_YEAR: f64 = 365.24;
let SOLAR_MASS: f64 = 39.47841760435743;
let MOD: i64 = 65521;

struct Body {
    x: f64,
    y: f64,
    z: f64,
    vx: f64,
    vy: f64,
    vz: f64,
    mass: f64,
}

var bodies: Body[>..] = [];

fn make_bodies() {
    bodies.push(Body { x: 0.0, y: 0.0, z: 0.0, vx: 0.0, vy: 0.0, vz: 0.0, mass: SOLAR_MASS });
    bodies.push(Body {
        x: 4.84143144e+00,
        y: -1.16032004e+00,
        z: -1.03622044e-01,
        vx: 1.66007664e-03 * DAYS_PER_YEAR,
        vy: 7.69901118e-03 * DAYS_PER_YEAR,
        vz: -6.90460016e-05 * DAYS_PER_YEAR,
        mass: 9.54791938e-04 * SOLAR_MASS,
    });
    bodies.push(Body {
        x: 8.34336671e+00,
        y: 4.12479856e+00,
        z: -4.03523417e-01,
        vx: -2.76742510e-03 * DAYS_PER_YEAR,
        vy: 4.99852801e-03 * DAYS_PER_YEAR,
        vz: 2.30417297e-05 * DAYS_PER_YEAR,
        mass: 2.85885980e-04 * SOLAR_MASS,
    });
    bodies.push(Body {
        x: 1.28943695e+01,
        y: -1.51111514e+01,
        z: -2.23307578e-01,
        vx: 2.96460137e-03 * DAYS_PER_YEAR,
        vy: 2.37847173e-03 * DAYS_PER_YEAR,
        vz: -2.96589568e-05 * DAYS_PER_YEAR,
        mass: 4.36624404e-05 * SOLAR_MASS,
    });
    bodies.push(Body {
        x: 1.53796971e+01,
        y: -2.59193146e+01,
        z: 1.79258772e-01,
        vx: 2.68067772e-03 * DAYS_PER_YEAR,
        vy: 1.62824170e-03 * DAYS_PER_YEAR,
        vz: -9.51592254e-05 * DAYS_PER_YEAR,
        mass: 5.15138902e-05 * SOLAR_MASS,
    });
    var px: f64 = 0.0;
    var py: f64 = 0.0;
    var pz: f64 = 0.0;
    for k in BODIES {
        px = px + bodies[k].vx * bodies[k].mass;
        py = py + bodies[k].vy * bodies[k].mass;
        pz = pz + bodies[k].vz * bodies[k].mass;
    }
    bodies[0].vx = -px / SOLAR_MASS;
    bodies[0].vy = -py / SOLAR_MASS;
    bodies[0].vz = -pz / SOLAR_MASS;
}

fn advance() {
    for i in BODIES {
        for j in i + 1..BODIES {
            let dx: f64 = bodies[j].x - bodies[i].x;
            let dy: f64 = bodies[j].y - bodies[i].y;
            let dz: f64 = bodies[j].z - bodies[i].z;
            let distSq: f64 = dx * dx + dy * dy + dz * dz;
            let mag: f64 = DT / (distSq * sqrt(distSq));
            bodies[i].vx = bodies[i].vx + dx * mag * bodies[j].mass;
            bodies[i].vy = bodies[i].vy + dy * mag * bodies[j].mass;
            bodies[i].vz = bodies[i].vz + dz * mag * bodies[j].mass;
            bodies[j].vx = bodies[j].vx - dx * mag * bodies[i].mass;
            bodies[j].vy = bodies[j].vy - dy * mag * bodies[i].mass;
            bodies[j].vz = bodies[j].vz - dz * mag * bodies[i].mass;
        }
    }
    for i in BODIES {
        bodies[i].x = bodies[i].x + bodies[i].vx * DT;
        bodies[i].y = bodies[i].y + bodies[i].vy * DT;
        bodies[i].z = bodies[i].z + bodies[i].vz * DT;
    }
}

fn energy() -> f64 {
    var e: f64 = 0.0;
    for i in BODIES {
        e = e + 0.5 * bodies[i].mass * (bodies[i].vx * bodies[i].vx + bodies[i].vy * bodies[i].vy + bodies[i].vz * bodies[i].vz);
    }
    for i in BODIES {
        for j in i + 1..BODIES {
            let dx: f64 = bodies[i].x - bodies[j].x;
            let dy: f64 = bodies[i].y - bodies[j].y;
            let dz: f64 = bodies[i].z - bodies[j].z;
            let distSq: f64 = dx * dx + dy * dy + dz * dz;
            let dist: f64 = sqrt(distSq);
            e = e - G * bodies[i].mass * bodies[j].mass / dist;
        }
    }
    return e;
}

fn main() {
    make_bodies();
    for step in STEPS {
        advance();
    }
    let e: f64 = energy();
    var total: i64 = 0;
    let q: i64 = (abs(e) * 1e9) as i64;
    total = (total * 31 + (q % MOD)) % MOD;
    for k in BODIES {
        let v: i64 = (bodies[k].x * 1000.0) as i64;
        let norm: i64 = ((v % MOD) + MOD) % MOD;
        total = (total * 31 + norm) % MOD;
    }
    print(BODIES);
    print(total);
}
