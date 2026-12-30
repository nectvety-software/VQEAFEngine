fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    match vqg_forge::cli::run(&args) {
        Ok(text) => println!("{text}"),
        Err(err) => {
            eprintln!("vqg-forge: {err}");
            std::process::exit(1);
        }
    }
}
