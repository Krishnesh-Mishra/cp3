package main

import (
	"fmt"
	"math"
)

const BODIES = 5
const STEPS = 200000
const DT = 0.01
const G = 1.0
const DAYS_PER_YEAR = 365.24
const SOLAR_MASS = 39.47841760435743
const MOD = 65521

type Body struct {
	x    float64
	y    float64
	z    float64
	vx   float64
	vy   float64
	vz   float64
	mass float64
}

func makeBodies() []Body {
	bodies := []Body{
		{x: 0.0, y: 0.0, z: 0.0, vx: 0.0, vy: 0.0, vz: 0.0, mass: SOLAR_MASS},
		{x: 4.84143144e+00, y: -1.16032004e+00, z: -1.03622044e-01,
			vx:   1.66007664e-03 * DAYS_PER_YEAR,
			vy:   7.69901118e-03 * DAYS_PER_YEAR,
			vz:   -6.90460016e-05 * DAYS_PER_YEAR,
			mass: 9.54791938e-04 * SOLAR_MASS},
		{x: 8.34336671e+00, y: 4.12479856e+00, z: -4.03523417e-01,
			vx:   -2.76742510e-03 * DAYS_PER_YEAR,
			vy:   4.99852801e-03 * DAYS_PER_YEAR,
			vz:   2.30417297e-05 * DAYS_PER_YEAR,
			mass: 2.85885980e-04 * SOLAR_MASS},
		{x: 1.28943695e+01, y: -1.51111514e+01, z: -2.23307578e-01,
			vx:   2.96460137e-03 * DAYS_PER_YEAR,
			vy:   2.37847173e-03 * DAYS_PER_YEAR,
			vz:   -2.96589568e-05 * DAYS_PER_YEAR,
			mass: 4.36624404e-05 * SOLAR_MASS},
		{x: 1.53796971e+01, y: -2.59193146e+01, z: 1.79258772e-01,
			vx:   2.68067772e-03 * DAYS_PER_YEAR,
			vy:   1.62824170e-03 * DAYS_PER_YEAR,
			vz:   -9.51592254e-05 * DAYS_PER_YEAR,
			mass: 5.15138902e-05 * SOLAR_MASS},
	}
	px := 0.0
	py := 0.0
	pz := 0.0
	for k := 0; k < BODIES; k++ {
		px = px + bodies[k].vx*bodies[k].mass
		py = py + bodies[k].vy*bodies[k].mass
		pz = pz + bodies[k].vz*bodies[k].mass
	}
	bodies[0].vx = -px / SOLAR_MASS
	bodies[0].vy = -py / SOLAR_MASS
	bodies[0].vz = -pz / SOLAR_MASS
	return bodies
}

func advance(bodies []Body) {
	for i := 0; i < BODIES; i++ {
		for j := i + 1; j < BODIES; j++ {
			dx := bodies[j].x - bodies[i].x
			dy := bodies[j].y - bodies[i].y
			dz := bodies[j].z - bodies[i].z
			distSq := dx*dx + dy*dy + dz*dz
			mag := DT / (distSq * math.Sqrt(distSq))
			bodies[i].vx = bodies[i].vx + dx*mag*bodies[j].mass
			bodies[i].vy = bodies[i].vy + dy*mag*bodies[j].mass
			bodies[i].vz = bodies[i].vz + dz*mag*bodies[j].mass
			bodies[j].vx = bodies[j].vx - dx*mag*bodies[i].mass
			bodies[j].vy = bodies[j].vy - dy*mag*bodies[i].mass
			bodies[j].vz = bodies[j].vz - dz*mag*bodies[i].mass
		}
	}
	for i := 0; i < BODIES; i++ {
		bodies[i].x = bodies[i].x + bodies[i].vx*DT
		bodies[i].y = bodies[i].y + bodies[i].vy*DT
		bodies[i].z = bodies[i].z + bodies[i].vz*DT
	}
}

func energy(bodies []Body) float64 {
	e := 0.0
	for i := 0; i < BODIES; i++ {
		b := bodies[i]
		e = e + 0.5*b.mass*(b.vx*b.vx+b.vy*b.vy+b.vz*b.vz)
	}
	for i := 0; i < BODIES; i++ {
		for j := i + 1; j < BODIES; j++ {
			bi := bodies[i]
			bj := bodies[j]
			dx := bi.x - bj.x
			dy := bi.y - bj.y
			dz := bi.z - bj.z
			distSq := dx*dx + dy*dy + dz*dz
			dist := math.Sqrt(distSq)
			e = e - G*bi.mass*bj.mass/dist
		}
	}
	return e
}

func main() {
	bodies := makeBodies()
	for step := 0; step < STEPS; step++ {
		advance(bodies)
	}
	e := energy(bodies)
	var total int64
	q := int64(math.Abs(e) * 1e9)
	total = (total*31 + (q % MOD)) % MOD
	for k := 0; k < BODIES; k++ {
		v := int64(bodies[k].x * 1000.0)
		norm := ((v % MOD) + MOD) % MOD
		total = (total*31 + norm) % MOD
	}
	fmt.Println(BODIES)
	fmt.Println(total)
}
