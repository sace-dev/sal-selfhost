//! Native object driver for trusted SAL command streams.
#![forbid(unsafe_code)]
use std::{env, fs, path::Path, thread};

fn main() -> Result<(), String> {
    let mut arguments = env::args().skip(1);
    let input = arguments.next().ok_or("usage: sal_clif_object STREAM DIRECTORY [JOBS [SHARD]]")?;
    let directory = arguments.next().ok_or("missing object directory")?;
    let integer = |text: String| text.parse::<usize>().map_err(|error| error.to_string());
    let jobs = match arguments.next() {
        Some(value) => integer(value)?,
        None => thread::available_parallelism().map_or(1, usize::from),
    };
    let selected = arguments.next().map(integer).transpose()?;
    if arguments.next().is_some() || jobs > 1024 {
        return Err("invalid arguments".into());
    }
    let stream = fs::read_to_string(input).map_err(|error| error.to_string())?;
    let count = cranelift_sal::object::build(&stream, Path::new(&directory), (jobs, selected))?;
    println!("{count}");
    Ok(())
}
