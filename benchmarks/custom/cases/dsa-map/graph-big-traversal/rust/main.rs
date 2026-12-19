const VERTICES: i64 = 200000;
const MOD: i64 = 65521;

fn main() {
    let mut adj: Vec<Vec<i64>> = vec![Vec::new(); VERTICES as usize];
    let mut visited: Vec<bool> = vec![false; VERTICES as usize];

    // Undirected edges, appended in the same order in every entry.
    for i in 0..VERTICES {
        let targets = [
            (i + 1) % VERTICES,
            (i * 3 + 7) % VERTICES,
            (i * 7 + 3) % VERTICES,
            (i * 13 + 29) % VERTICES,
            (i * 31 + 101) % VERTICES,
        ];
        for j in targets {
            if j != i {
                adj[i as usize].push(j);
                adj[j as usize].push(i);
            }
        }
    }

    let mut total: i64 = 0;
    let mut visited_count: i64 = 0;

    // BFS from 0: mark visited when enqueued, fold when dequeued.
    {
        let mut queue: Vec<i64> = Vec::new();
        visited[0] = true;
        queue.push(0);
        let mut qh: usize = 0;
        while qh < queue.len() {
            let cur = queue[qh];
            total = (total * 31 + (cur + 1)) % MOD;
            visited_count += 1;
            for &nb in &adj[cur as usize] {
                if !visited[nb as usize] {
                    visited[nb as usize] = true;
                    queue.push(nb);
                }
            }
            qh += 1;
        }
    }

    for i in 0..VERTICES {
        visited[i as usize] = false;
    }

    // Iterative DFS from 0: mark visited on push, fold on pop;
    // neighbours are pushed in adj order, so they pop in reverse.
    {
        let mut stack: Vec<i64> = Vec::new();
        visited[0] = true;
        stack.push(0);
        while let Some(cur) = stack.pop() {
            total = (total * 31 + (cur + 1)) % MOD;
            visited_count += 1;
            for &nb in &adj[cur as usize] {
                if !visited[nb as usize] {
                    visited[nb as usize] = true;
                    stack.push(nb);
                }
            }
        }
    }

    for i in 0..VERTICES {
        visited[i as usize] = false;
    }

    // Components pass: BFS (same queue discipline, no folding) from every
    // unvisited start node; fold the component count once at the end.
    let mut components: i64 = 0;
    for s in 0..VERTICES {
        if !visited[s as usize] {
            components += 1;
            let mut queue: Vec<i64> = Vec::new();
            visited[s as usize] = true;
            queue.push(s);
            let mut qh: usize = 0;
            while qh < queue.len() {
                let cur = queue[qh];
                for &nb in &adj[cur as usize] {
                    if !visited[nb as usize] {
                        visited[nb as usize] = true;
                        queue.push(nb);
                    }
                }
                qh += 1;
            }
        }
    }
    total = (total * 31 + components) % MOD;

    let _ = visited_count;
    println!("{VERTICES}\n{total}");
}
