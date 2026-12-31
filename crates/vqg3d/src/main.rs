fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    match vqg3d::cli::run(&args) {
        Ok(text) => println!("{text}"),
        Err(err) => { eprintln!("vqg3d: {err}"); std::process::exit(1); }
    }
}
