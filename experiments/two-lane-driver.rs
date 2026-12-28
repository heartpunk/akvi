#[path = "tinymemory.rs"]
mod tinymemory;
use tinymemory::{State,step};
use std::hint::black_box;
#[no_mangle]
#[inline(never)]
pub fn tm_memory_window(state: &State) -> State {
    let after_store=black_box(step(black_box(state))).unwrap();
    black_box(step(black_box(&after_store))).unwrap()
}
fn main() {
    let args:Vec<String>=std::env::args().collect();
    let mut state=State::default();
    state.regs[1]=args[2].parse().unwrap();
    state.regs[2]=args[3].parse().unwrap();
    if args[1]=="branch" {
        state.mem[..4].copy_from_slice(&[5,1,2,8]);
        let out=black_box(step(black_box(&state))).unwrap();
        println!("pc={}",out.pc);
    } else {
        let immediate=args[4].parse::<i8>().unwrap() as u8;
        state.mem[..8].copy_from_slice(&[4,2,1,immediate,3,3,1,immediate]);
        let out=tm_memory_window(black_box(&state));
        println!("loaded={} pc={}",out.regs[3],out.pc);
    }
}
