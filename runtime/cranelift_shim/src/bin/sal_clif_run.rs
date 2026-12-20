//! Read the trusted command stream from stdin and argument words from argv.
#![forbid(unsafe_code)]
use std::{env, io};

fn main() -> Result<(), String> {
    let words = env::args()
        .skip(1)
        .map(|s| s.parse::<i64>())
        .collect::<Result<Vec<_>, _>>()
        .map_err(|e| e.to_string())?;
    let stream = io::read_to_string(io::stdin()).map_err(|e| e.to_string())?;
    let (value, trap) = cranelift_sal::replay::run(&stream, &words)?;
    println!("{value} {trap}");
    Ok(())
}
