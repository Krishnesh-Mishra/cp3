package main

import (
	"fmt"
	"math"
	"os"
	"strconv"
)

type body struct{ x, y, z, vx, vy, vz, m float64 }

func advance(b []body) {
	for i := range b {
		p := &b[i]
		for j := i + 1; j < len(b); j++ {
			q := &b[j]
			dx, dy, dz := p.x-q.x, p.y-q.y, p.z-q.z
			d2 := dx*dx + dy*dy + dz*dz
			scale := .01 / (d2 * math.Sqrt(d2))
			a, other := scale*q.m, scale*p.m
			p.vx -= dx * a
			p.vy -= dy * a
			p.vz -= dz * a
			q.vx += dx * other
			q.vy += dy * other
			q.vz += dz * other
		}
	}
	for i := range b {
		p := &b[i]
		p.x += .01 * p.vx
		p.y += .01 * p.vy
		p.z += .01 * p.vz
	}
}
func energy(b []body) float64 {
	sum := 0.0
	for i, p := range b {
		sum += .5 * p.m * (p.vx*p.vx + p.vy*p.vy + p.vz*p.vz)
		for _, q := range b[i+1:] {
			dx, dy, dz := p.x-q.x, p.y-q.y, p.z-q.z
			sum -= p.m * q.m / math.Sqrt(dx*dx+dy*dy+dz*dz)
		}
	}
	return sum
}
func main() {
	b := []body{
		{0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 1.0},
		{4.84143144246472090, -1.16032004402742839, -0.103622044471123109, 0.00166007664274403694, 0.00769901118419740425, -0.0000690460016972063023, 0.000954791938424326609},
		{8.34336671824457987, 4.12479856412430479, -0.403523417114321381, -0.00276742510726862411, 0.00499852801234917238, 0.0000230417297573763929, 0.000285885980666130812},
		{12.8943695621391310, -15.1111514016986312, -0.223307578892655734, 0.00296460137564761618, 0.00237847173959480950, -0.0000296589568540237556, 0.0000436624404335156298},
		{15.3796971148509165, -25.9193146099879641, 0.179258772950371181, 0.00268067772490389322, 0.00162824170038242295, -0.0000951592254519715870, 0.0000515138902046611451},
	}
	year, solar := 365.24, 4*math.Pi*math.Pi
	px, py, pz := 0.0, 0.0, 0.0
	for i := range b {
		p := &b[i]
		p.vx *= year
		p.vy *= year
		p.vz *= year
		p.m *= solar
		px += p.vx * p.m
		py += p.vy * p.m
		pz += p.vz * p.m
	}
	b[0].vx = -px / solar
	b[0].vy = -py / solar
	b[0].vz = -pz / solar
	fmt.Printf("%.9f\n", energy(b))
	n, _ := strconv.Atoi(os.Args[1])
	for i := 0; i < n; i++ {
		advance(b)
	}
	fmt.Printf("%.9f\n", energy(b))
}
