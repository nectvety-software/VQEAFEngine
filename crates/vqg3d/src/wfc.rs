//! WaveFunctionCollapse (tiled + overlapping) ported to Rust with a seeded PRNG.
//! Based on the algorithm by Maxim Gumin (mxgmn/WaveFunctionCollapse, MIT),
//! including bounded backtracking on contradictions.

use std::collections::VecDeque;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Dir { Up = 0, Right = 1, Down = 2, Left = 3 }
impl Dir {
    pub const ALL: [Dir; 4] = [Dir::Up, Dir::Right, Dir::Down, Dir::Left];
    pub fn delta(self) -> (i32, i32) {
        match self { Dir::Up => (0, -1), Dir::Right => (1, 0),
                     Dir::Down => (0, 1), Dir::Left => (-1, 0) }
    }
}

fn rng(seed: u64) -> impl FnMut() -> f64 {
    let mut s = seed | 1;
    move || {
        s ^= s << 13; s ^= s >> 7; s ^= s << 17;
        (s >> 11) as f64 / ((1u64 << 53) as f64)
    }
}

fn popcount(mut x: u64) -> u32 {
    let mut n = 0;
    while x != 0 { x &= x - 1; n += 1; }
    n
}

fn propagate(board: &mut [u64], rules: &[[u64; 4]], w: usize, h: usize,
             seed_cell: usize, periodic: bool) -> Result<(), String> {
    let mut queue = VecDeque::new();
    queue.push_back(seed_cell);
    let mut steps = 0usize;
    let limit = board.len() * 32 + 32;
    while let Some(cell) = queue.pop_front() {
        steps += 1;
        if steps > limit { return Err("WFC propagation did not converge".into()); }
        let (cx, cy) = ((cell % w) as i32, (cell / w) as i32);
        // Arc-consistency: keep only states supported by every neighbour's domain.
        let mut supported = 0u64;
        let mut mask = board[cell];
        while mask != 0 {
            let bit = mask & (!mask + 1);
            let s = bit.trailing_zeros() as usize;
            mask ^= bit;
            let mut ok = true;
            for dir in Dir::ALL {
                let (dx, dy) = dir.delta();
                let (nx, ny) = if periodic {
                    ((cx + dx).rem_euclid(w as i32), (cy + dy).rem_euclid(h as i32))
                } else {
                    (cx + dx, cy + dy)
                };
                if nx < 0 || ny < 0 || nx as usize >= w || ny as usize >= h { continue; }
                let ni = ny as usize * w + nx as usize;
                let allowed = rules.get(s).map(|r| r[dir as usize]).unwrap_or(0);
                if board[ni] & allowed == 0 { ok = false; break; }
            }
            if ok { supported |= bit; }
        }
        if supported == 0 { return Err("WFC contradiction".into()); }
        if supported != board[cell] {
            board[cell] = supported;
            for dir in Dir::ALL {
                let (dx, dy) = dir.delta();
                let (nx, ny) = if periodic {
                    ((cx + dx).rem_euclid(w as i32), (cy + dy).rem_euclid(h as i32))
                } else {
                    (cx + dx, cy + dy)
                };
                if nx < 0 || ny < 0 || nx as usize >= w || ny as usize >= h { continue; }
                let ni = ny as usize * w + nx as usize;
                if !queue.contains(&ni) { queue.push_back(ni); }
            }
        }
    }
    Ok(())
}

fn bits(mut mask: u64) -> Vec<u64> {
    let mut out = Vec::new();
    while mask != 0 {
        let bit = mask & (!mask + 1);
        out.push(bit);
        mask ^= bit;
    }
    out
}

fn search(board: &mut [u64], rules: &[[u64; 4]], w: usize, h: usize,
          periodic: bool, rand: &mut impl FnMut() -> f64, budget: &mut usize) -> bool {
    if *budget == 0 { return false; }
    *budget -= 1;
    let mut best = None;
    let mut best_score = u64::MAX;
    for i in 0..w * h {
        let n = popcount(board[i]);
        if n <= 1 { continue; }
        let score = (n as u64) * 1024 + (rand() * 8.0) as u64;
        if score < best_score { best_score = score; best = Some(i); }
    }
    let Some(cell) = best else { return true };
    let mut options = bits(board[cell]);
    // Prefer lower-index states on entropy ties with slight deterministic jitter.
    options.sort_by_key(|v| v.trailing_zeros());
    if options.len() > 1 && rand() < 0.5 {
        let j = (rand() * options.len().min(4) as f64) as usize;
        options.swap(0, j);
    }
    for opt in options {
        let saved = board.to_vec();
        board[cell] = opt;
        if propagate(board, rules, w, h, cell, periodic).is_ok()
            && search(board, rules, w, h, periodic, rand, budget) {
            return true;
        }
        board.copy_from_slice(&saved);
    }
    false
}

/// Core WFC constraint solver over bitmask domains (<= 64 states), with
/// minimum-entropy heuristic, deterministic seeded PRNG and backtracking.
pub fn solve(w: usize, h: usize, initial: Vec<u64>, rules: Vec<[u64; 4]>,
             seed: u64, periodic: bool) -> Result<Vec<usize>, String> {
    if w == 0 || h == 0 || initial.len() != w * h { return Err("invalid WFC grid".into()); }
    if rules.len() > 64 { return Err("WFC supports at most 64 states".into()); }
    let mut rand = rng(seed);
    let mut board = initial;
    let mut budget = 200_000usize;
    if !search(&mut board, &rules, w, h, periodic, &mut rand, &mut budget) {
        return Err("WFC contradiction (no solution within search budget)".into());
    }
    let mut out = Vec::with_capacity(w * h);
    for (i, &domain) in board.iter().enumerate() {
        if domain == 0 || domain & (domain - 1) != 0 {
            return Err(format!("WFC cell {i} is unresolved"));
        }
        out.push(domain.trailing_zeros() as usize);
    }
    Ok(out)
}

/// Tiled WFC model: derive adjacency from a sample grid or explicit rules.
pub struct TiledModel {
    pub tile_count: usize,
    pub rules: Vec<[u64; 4]>,
}

impl TiledModel {
    pub fn from_sample(sample: &[usize], sw: usize, sh: usize, tile_count: usize) -> Result<Self, String> {
        if tile_count > 64 || sw == 0 || sh == 0 || sample.len() != sw * sh {
            return Err("invalid tiled WFC sample".into());
        }
        let mut rules = vec![[0u64; 4]; tile_count];
        for y in 0..sh {
            for x in 0..sw {
                let a = sample[y * sw + x];
                if a >= tile_count { return Err("sample tile id out of range".into()); }
                for dir in Dir::ALL {
                    let (dx, dy) = dir.delta();
                    let nx = (x as i32 + dx).rem_euclid(sw as i32) as usize;
                    let ny = (y as i32 + dy).rem_euclid(sh as i32) as usize;
                    let b = sample[ny * sw + nx];
                    rules[a][dir as usize] |= 1u64 << b;
                }
            }
        }
        Ok(Self { tile_count, rules })
    }
    pub fn generate(&self, w: usize, h: usize, seed: u64) -> Result<Vec<usize>, String> {
        let all = if self.tile_count == 64 { u64::MAX } else { (1u64 << self.tile_count) - 1 };
        solve(w, h, vec![all; w * h], self.rules.clone(), seed, true)
    }
}

/// Overlapping WFC model (N×N patterns extracted from a sample tile grid).
pub struct OverlappingModel {
    pub n: usize,
    pub patterns: Vec<Vec<usize>>,
    pub rules: Vec<[u64; 4]>,
}

impl OverlappingModel {
    pub fn from_sample(sample: &[usize], sw: usize, sh: usize, n: usize) -> Result<Self, String> {
        if n == 0 || sw < n || sh < n || sw * sh != sample.len() {
            return Err("invalid overlapping WFC sample".into());
        }
        let mut patterns: Vec<Vec<usize>> = Vec::new();
        for y in 0..sh {
            for x in 0..sw {
                let mut p = Vec::with_capacity(n * n);
                for dy in 0..n {
                    for dx in 0..n {
                        p.push(sample[(y + dy) % sh * sw + (x + dx) % sw]);
                    }
                }
                if !patterns.contains(&p) { patterns.push(p); }
            }
        }
        if patterns.len() > 64 { return Err("too many overlapping patterns (max 64)".into()); }
        let count = patterns.len();
        let mut rules = vec![[0u64; 4]; count];
        for (a, pa) in patterns.iter().enumerate() {
            for (b, pb) in patterns.iter().enumerate() {
                if (0..n - 1).all(|dy| (0..n - 1).all(|dx| pa[dy * n + dx + 1] == pb[dy * n + dx])) {
                    rules[a][Dir::Right as usize] |= 1u64 << b;
                    rules[b][Dir::Left as usize] |= 1u64 << a;
                }
                if (0..n - 1).all(|dx| (0..n - 1).all(|dy| pa[(dy + 1) * n + dx] == pb[dy * n + dx])) {
                    rules[a][Dir::Down as usize] |= 1u64 << b;
                    rules[b][Dir::Up as usize] |= 1u64 << a;
                }
            }
        }
        let all = (1u64 << count) - 1;
        for r in &mut rules {
            for dir in 0..4 { if r[dir] == 0 { r[dir] = all; } }
        }
        Ok(Self { n, patterns, rules })
    }
    pub fn generate(&self, w: usize, h: usize, seed: u64) -> Result<Vec<usize>, String> {
        let all = (1u64 << self.patterns.len()) - 1;
        let solved = solve(w, h, vec![all; w * h], self.rules.clone(), seed, true)?;
        Ok(solved.into_iter().map(|p| self.patterns[p][0]).collect())
    }
}
