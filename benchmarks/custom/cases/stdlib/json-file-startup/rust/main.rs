use std::{error::Error, fs};

fn main() -> Result<(), Box<dyn Error>> {
    let text = fs::read_to_string("sample.json")?;
    let value: serde_json::Value = serde_json::from_str(&text)?;
    println!("{value}");
    Ok(())
}
