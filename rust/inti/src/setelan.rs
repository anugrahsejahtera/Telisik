//! Setelan pengguna di registri, di kunci yang sama dengan versi C++ (QSettings):
//! HKCU\Software\Firdaus Dabamona\TELISIK. Nilai bool ditulis "true"/"false" seperti QSettings.

use winreg::enums::HKEY_CURRENT_USER;
use winreg::RegKey;

const AKAR: &str = r"Software\Firdaus Dabamona\TELISIK";

/// "grup/nama" → (subkunci, nama nilai), seperti pemetaan QSettings.
fn letak(kunci: &str) -> (String, &str) {
    match kunci.rsplit_once('/') {
        Some((grup, nama)) => (format!(r"{AKAR}\{}", grup.replace('/', "\\")), nama),
        None => (AKAR.to_string(), kunci),
    }
}

pub fn teks(kunci: &str) -> Option<String> {
    let (sub, nama) = letak(kunci);
    RegKey::predef(HKEY_CURRENT_USER).open_subkey(sub).ok()?.get_value(nama).ok()
}

pub fn atur_teks(kunci: &str, nilai: &str) {
    let (sub, nama) = letak(kunci);
    if let Ok((k, _)) = RegKey::predef(HKEY_CURRENT_USER).create_subkey(sub) {
        let _ = k.set_value(nama, &nilai);
    }
}

pub fn bool(kunci: &str, bawaan: bool) -> bool {
    teks(kunci).map(|t| t == "true").unwrap_or(bawaan)
}

pub fn atur_bool(kunci: &str, nilai: bool) {
    atur_teks(kunci, if nilai { "true" } else { "false" });
}

/// Daftar teks (REG_MULTI_SZ, seperti QStringList).
pub fn daftar(kunci: &str) -> Vec<String> {
    let (sub, nama) = letak(kunci);
    RegKey::predef(HKEY_CURRENT_USER)
        .open_subkey(sub)
        .ok()
        .and_then(|k| k.get_value::<Vec<String>, _>(nama).ok())
        .unwrap_or_default()
}

pub fn atur_daftar(kunci: &str, nilai: &[String]) {
    let (sub, nama) = letak(kunci);
    if let Ok((k, _)) = RegKey::predef(HKEY_CURRENT_USER).create_subkey(sub) {
        let _ = k.set_value(nama, &nilai.to_vec());
    }
}
