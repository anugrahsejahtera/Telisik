// Ikon dan info versi Windows untuk telisik.exe; versi diambil dari Cargo.toml (satu sumber).
fn main() {
    let v = std::env::var("CARGO_PKG_VERSION").unwrap();
    let mut a: Vec<u32> = v.split('.').map(|x| x.parse().unwrap_or(0)).collect();
    a.resize(3, 0);
    let ikon = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../res/telisik.ico").canonicalize().unwrap();
    let ikon = ikon.to_string_lossy().trim_start_matches(r"\\?\").replace('\\', "/");
    let rc = format!(
        r#"#include <winver.h>
1 ICON "{ikon}"
VS_VERSION_INFO VERSIONINFO
FILEVERSION {a0},{a1},{a2},0
PRODUCTVERSION {a0},{a1},{a2},0
FILEOS VOS_NT_WINDOWS32
FILETYPE VFT_APP
BEGIN
  BLOCK "StringFileInfo"
  BEGIN
    BLOCK "042104B0"
    BEGIN
      VALUE "CompanyName", "Anugrah Sejahtera"
      VALUE "FileDescription", "TELISIK - penampil, pengukur, dan penyunting gambar DWG/DXF"
      VALUE "FileVersion", "{v}"
      VALUE "InternalName", "telisik"
      VALUE "LegalCopyright", "Hak cipta (c) 2026 Anugrah Sejahtera"
      VALUE "OriginalFilename", "telisik.exe"
      VALUE "ProductName", "TELISIK"
      VALUE "ProductVersion", "{v}"
    END
  END
  BLOCK "VarFileInfo"
  BEGIN
    VALUE "Translation", 0x0421, 1200
  END
END
"#,
        a0 = a[0],
        a1 = a[1],
        a2 = a[2]
    );
    let keluar = std::path::Path::new(&std::env::var("OUT_DIR").unwrap()).join("telisik.rc");
    std::fs::write(&keluar, rc).unwrap();
    embed_resource::compile(&keluar, embed_resource::NONE).manifest_optional().unwrap();
    println!("cargo:rerun-if-changed=../../res/telisik.ico");
}
