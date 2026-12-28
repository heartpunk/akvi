#[path = "tinymemory.rs"]
mod tinymemory;
use tinymemory::{State, step};
use std::hint::black_box;
fn main() {
    let values: Vec<String> = std::env::args().collect();
    let mut state = State::default();
    state.mem[..4].copy_from_slice(&[1, 2, 1, values[2].parse::<i8>().unwrap() as u8]);
    state.regs[1] = values[1].parse().unwrap();
    let result = black_box(step(black_box(&state))).unwrap();
    println!("result={} pc={}", result.regs[2], result.pc);
}
