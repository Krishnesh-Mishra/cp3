use std::f64::consts::PI;
type Body = [f64; 7];
fn dist2(p: &Body, q: &Body) -> f64 {
    (0..3).map(|i| (p[i] - q[i]).powi(2)).sum()
}
fn energy(bodies: &[Body]) -> f64 {
    let mut sum = 0.;
    for (i, p) in bodies.iter().enumerate() {
        sum += 0.5 * p[6] * p[3..6].iter().map(|x| x * x).sum::<f64>();
        for q in &bodies[i + 1..] {
            sum -= p[6] * q[6] / dist2(p, q).sqrt();
        }
    }
    sum
}
fn main() {
    let steps: usize = std::env::args().nth(1).unwrap().parse().unwrap();
    let mut bodies: [Body; 5] = [
        [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 1.0],
        [
            4.84143144246472090,
            -1.16032004402742839,
            -0.103622044471123109,
            0.00166007664274403694,
            0.00769901118419740425,
            -0.0000690460016972063023,
            0.000954791938424326609,
        ],
        [
            8.34336671824457987,
            4.12479856412430479,
            -0.403523417114321381,
            -0.00276742510726862411,
            0.00499852801234917238,
            0.0000230417297573763929,
            0.000285885980666130812,
        ],
        [
            12.8943695621391310,
            -15.1111514016986312,
            -0.223307578892655734,
            0.00296460137564761618,
            0.00237847173959480950,
            -0.0000296589568540237556,
            0.0000436624404335156298,
        ],
        [
            15.3796971148509165,
            -25.9193146099879641,
            0.179258772950371181,
            0.00268067772490389322,
            0.00162824170038242295,
            -0.0000951592254519715870,
            0.0000515138902046611451,
        ],
    ];
    let mut momentum = [0.; 3];
    for p in &mut bodies {
        p[6] *= 4. * PI * PI;
        for i in 0..3 {
            p[3 + i] *= 365.24;
            momentum[i] += p[i + 3] * p[6];
        }
    }
    for i in 0..3 {
        bodies[0][i + 3] = -momentum[i] / bodies[0][6];
    }
    println!("{:.9}", energy(&bodies));
    for _ in 0..steps {
        for i in 0..bodies.len() {
            let (head, tail) = bodies.split_at_mut(i + 1);
            let p = &mut head[i];
            for q in tail {
                let d = dist2(p, q);
                let scale = 0.01 / (d * d.sqrt());
                for axis in 0..3 {
                    let delta = p[axis] - q[axis];
                    p[axis + 3] -= delta * (q[6] * scale);
                    q[axis + 3] += delta * (p[6] * scale);
                }
            }
        }
        for p in &mut bodies {
            for i in 0..3 {
                p[i] += 0.01 * p[i + 3];
            }
        }
    }
    println!("{:.9}", energy(&bodies));
}
