#![allow(dead_code)]

#[derive(Clone, Copy)]
struct Pair {
    a: u64,
    b: u64,
}

#[derive(Clone, Copy)]
struct Trio {
    a: u64,
    b: u64,
    c: u64,
}

#[derive(Clone, Copy)]
struct Quad {
    a: u64,
    b: u64,
    c: u64,
    d: u64,
}

#[derive(Clone, Copy)]
struct Hexad {
    a: u64,
    b: u64,
    c: u64,
    d: u64,
    e: u64,
    f: u64,
}

fn main() {
    let mut sum: u64 = 0;
    let mut pairs = [Pair { a: 1, b: 2 }, Pair { a: 3, b: 4 }];
    let mut trios = [Trio { a: 1, b: 2, c: 3 }, Trio { a: 4, b: 5, c: 6 }];
    let mut quads = [Quad { a: 1, b: 2, c: 3, d: 4 }, Quad { a: 5, b: 6, c: 7, d: 8 }];
    let mut hexads = [
        Hexad { a: 1, b: 2, c: 3, d: 4, e: 5, f: 6 },
        Hexad { a: 7, b: 8, c: 9, d: 10, e: 11, f: 12 },
    ];
    for i in 0..500_000u64 {
        let mut pair_copy = pairs[0];
        let mut trio_copy = trios[0];
        let mut quad_copy = quads[0];
        let mut hexad_copy = hexads[0];
        pair_copy.a = pair_copy.a + pair_copy.b + i;
        trio_copy.b = trio_copy.a + trio_copy.c + i;
        quad_copy.c = quad_copy.b + quad_copy.d + i;
        hexad_copy.f = hexad_copy.a + hexad_copy.e + i;
        pairs[0] = pairs[1];
        trios[0] = trios[1];
        quads[0] = quads[1];
        hexads[0] = hexads[1];
        pairs[1] = pair_copy;
        trios[1] = trio_copy;
        quads[1] = quad_copy;
        hexads[1] = hexad_copy;
        sum = sum + pairs[1].a + trios[1].b + quads[1].c + hexads[1].f;
    }
    println!("{}", sum);
}
