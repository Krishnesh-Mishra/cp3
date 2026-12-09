const BODIES: usize = 5;
const STEPS: i32 = 200000;
const DT: f64 = 0.01;
const G: f64 = 1.0;
const DAYS_PER_YEAR: f64 = 365.24;
const SOLAR_MASS: f64 = 39.47841760435743;
const MOD: i64 = 65521;

struct Body {
    x: f64,
    y: f64,
    z: f64,
    vx: f64,
    vy: f64,
    vz: f64,
    mass: f64,
}

fn make_bodies() -> Vec<Body> {
    let bodies = vec![
        Body { x: 0.0, y: 0.0, z: 0.0, vx: 0.0, vy: 0.0, vz: 0.0, mass: SOLAR_MASS },
        Body {
            x: 4.84143144e+00,
            y: -1.16032004e+00,
            z: -1.03622044e-01,
            vx: 1.66007664e-03 * DAYS_PER_YEAR,
            vy: 7.69901118e-03 * DAYS_PER_YEAR,
            vz: -6.90460016e-05 * DAYS_PER_YEAR,
            mass: 9.54791938e-04 * SOLAR_MASS,
        },
        Body {
            x: 8.34336671e+00,
            y: 4.12479856e+00,
            z: -4.03523417e-01,
            vx: -2.76742510e-03 * DAYS_PER_YEAR,
            vy: 4.99852801e-03 * DAYS_PER_YEAR,
            vz: 2.30417297e-05 * DAYS_PER_YEAR,
            mass: 2.85885980e-04 * SOLAR_MASS,
        },
        Body {
            x: 1.28943695e+01,
            y: -1.51111514e+01,
            z: -2.23307578e-01,
            vx: 2.96460137e-03 * DAYS_PER_YEAR,
            vy: 2.37847173e-03 * DAYS_PER_YEAR,
            vz: -2.96589568e-05 * DAYS_PER_YEAR,
            mass: 4.36624404e-05 * SOLAR_MASS,
        },
        Body {
            x: 1.53796971e+01,
            y: -2.59193146e+01,
            z: 1.79258772e-01,
            vx: 2.68067772e-03 * DAYS_PER_YEAR,
            vy: 1.62824170e-03 * DAYS_PER_YEAR,
            vz: -9.51592254e-05 * DAYS_PER_YEAR,
            mass: 5.15138902e-05 * SOLAR_MASS,
        },
    ];
    let mut bodies = bodies;
    let mut px: f64 = 0.0;
    let mut py: f64 = 0.0;
    let mut pz: f64 = 0.0;
    for k in 0..BODIES {
        px = px + bodies[k].vx * bodies[k].mass;
        py = py + bodies[k].vy * bodies[k].mass;
        pz = pz + bodies[k].vz * bodies[k].mass;
    }
    bodies[0].vx = -px / SOLAR_MASS;
    bodies[0].vy = -py / SOLAR_MASS;
    bodies[0].vz = -pz / SOLAR_MASS;
    bodies
}

fn advance(bodies: &mut Vec<Body>) {
    for i in 0..BODIES {
        for j in (i + 1)..BODIES {
            let dx = bodies[j].x - bodies[i].x;
            let dy = bodies[j].y - bodies[i].y;
            let dz = bodies[j].z - bodies[i].z;
            let dist_sq = dx * dx + dy * dy + dz * dz;
            let mag = DT / (dist_sq * dist_sq.sqrt());
            bodies[i].vx = bodies[i].vx + dx * mag * bodies[j].mass;
            bodies[i].vy = bodies[i].vy + dy * mag * bodies[j].mass;
            bodies[i].vz = bodies[i].vz + dz * mag * bodies[j].mass;
            bodies[j].vx = bodies[j].vx - dx * mag * bodies[i].mass;
            bodies[j].vy = bodies[j].vy - dy * mag * bodies[i].mass;
            bodies[j].vz = bodies[j].vz - dz * mag * bodies[i].mass;
        }
    }
    for i in 0..BODIES {
        bodies[i].x = bodies[i].x + bodies[i].vx * DT;
        bodies[i].y = bodies[i].y + bodies[i].vy * DT;
        bodies[i].z = bodies[i].z + bodies[i].vz * DT;
    }
}

fn energy(bodies: &Vec<Body>) -> f64 {
    let mut e: f64 = 0.0;
    for i in 0..BODIES {
        let b = &bodies[i];
        e = e + 0.5 * b.mass * (b.vx * b.vx + b.vy * b.vy + b.vz * b.vz);
    }
    for i in 0..BODIES {
        for j in (i + 1)..BODIES {
            let bi = &bodies[i];
            let bj = &bodies[j];
            let dx = bi.x - bj.x;
            let dy = bi.y - bj.y;
            let dz = bi.z - bj.z;
            let dist_sq = dx * dx + dy * dy + dz * dz;
            let dist = dist_sq.sqrt();
            e = e - G * bi.mass * bj.mass / dist;
        }
    }
    e
}

fn main() {
    let mut bodies = make_bodies();
    for _step in 0..STEPS {
        advance(&mut bodies);
    }
    let e = energy(&bodies);
    let mut total: i64 = 0;
    let q: i64 = (e.abs() * 1e9) as i64;
    total = (total * 31 + (q % MOD)) % MOD;
    for k in 0..BODIES {
        let v: i64 = (bodies[k].x * 1000.0) as i64;
        let norm: i64 = ((v % MOD) + MOD) % MOD;
        total = (total * 31 + norm) % MOD;
    }
    println!("{BODIES}\n{total}");
}
