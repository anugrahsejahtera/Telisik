// Monocypher dikompilasi apa adanya agar serial pembeli lama (EdDSA-BLAKE2b) tetap sah.
fn main() {
    let dir = "../../third_party/monocypher";
    cc::Build::new().file(format!("{dir}/monocypher.c")).include(dir).opt_level(2).compile("monocypher");
    println!("cargo:rerun-if-changed={dir}/monocypher.c");
}
