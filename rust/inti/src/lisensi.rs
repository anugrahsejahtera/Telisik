//! Lisensi berbasis nomor mesin — sama persis dengan versi C++ (src/lisensi.cpp),
//! agar serial pembeli lama tetap berlaku.
//!
//! Alur: aplikasi menampilkan Nomor Mesin -> pembeli mengirimkannya ke penjual ->
//! penjual menerbitkan serial dengan telisik-kunci (kunci privat hanya di komputer
//! penjual) -> pembeli memasukkan serial -> aplikasi memeriksa tanda tangan EdDSA
//! (BLAKE2b, Monocypher) dengan kunci publik yang tertanam di sini.

use sha2::{Digest, Sha256};

/// Kunci publik TELISIK (dibuat telisik-kunci buat-pasangan, 2026-11-18). Hanya dapat memeriksa.
const KUNCI_PUBLIK: [u8; 32] = [
    0xac, 0x14, 0xb4, 0x4a, 0x5b, 0xdc, 0xe5, 0x76, 0x99, 0xeb, 0x0f, 0xb4, 0x61, 0x29, 0x66, 0xfb,
    0x06, 0xea, 0x19, 0xfb, 0x9d, 0x0e, 0xf1, 0x96, 0x30, 0x27, 0x41, 0x9d, 0x82, 0x58, 0x51, 0x57,
];

const ABJAD: &[u8; 32] = b"0123456789ABCDEFGHJKMNPQRSTVWXYZ"; // Crockford Base32

/// Letak setelan; sama dengan QSettings versi C++ (nama organisasi sengaja tidak diubah).
const KUNCI_REGISTRI: &str = r"Software\Firdaus Dabamona\TELISIK\lisensi";

extern "C" {
    fn crypto_eddsa_check(tanda: *const u8, kunci: *const u8, pesan: *const u8, panjang: usize) -> i32;
}

/// ID unik Windows (MachineGuid); sama dengan QSysInfo::machineUniqueId.
fn id_mesin() -> Option<Vec<u8>> {
    use winreg::enums::{HKEY_LOCAL_MACHINE, KEY_READ, KEY_WOW64_64KEY};
    let k = winreg::RegKey::predef(HKEY_LOCAL_MACHINE)
        .open_subkey_with_flags(r"SOFTWARE\Microsoft\Cryptography", KEY_READ | KEY_WOW64_64KEY)
        .ok()?;
    let s: String = k.get_value("MachineGuid").ok()?;
    (!s.is_empty()).then(|| s.into_bytes())
}

/// Nomor mesin komputer ini, mis. "TLSK-7F3A-92C1-0B4E-55D0".
pub fn nomor_mesin() -> String {
    let id = id_mesin().unwrap_or_else(|| {
        let mut h = std::env::var("COMPUTERNAME").unwrap_or_default().into_bytes();
        h.extend_from_slice(b"|cadangan");
        h
    });
    let mut sha = Sha256::new();
    sha.update(b"TELISIK-MESIN-v1|");
    sha.update(&id);
    let h = sha.finalize();
    let hex: String = h[..8].iter().map(|b| format!("{b:02X}")).collect();
    format!("TLSK-{}-{}-{}-{}", &hex[0..4], &hex[4..8], &hex[8..12], &hex[12..16])
}

/// 16 digit heksadesimal tanpa awalan, atau None bila tidak sah.
pub fn inti_nomor_mesin(nomor: &str) -> Option<String> {
    let mut s: String = nomor.to_uppercase().chars().filter(|c| !c.is_whitespace()).collect();
    if let Some(sisa) = s.strip_prefix("TLSK") {
        s = sisa.to_string();
    }
    s.retain(|c| c != '-');
    (s.len() == 16 && s.chars().all(|c| c.is_ascii_digit() || ('A'..='F').contains(&c))).then_some(s)
}

fn pesan_tanda_tangan(inti: &str) -> Vec<u8> {
    format!("TELISIK|L1|SEUMUR-HIDUP|{inti}").into_bytes()
}

fn nilai_huruf(c: char) -> Option<u32> {
    let c = match c.to_ascii_uppercase() {
        'O' => '0',
        'I' | 'L' => '1',
        c => c,
    };
    ABJAD.iter().position(|&a| a as char == c).map(|i| i as u32)
}

/// Serial berbentuk "T1-XXXXXXXX-..." (Base32 Crockford per 8 huruf).
pub fn kodekan_serial(tt: &[u8]) -> String {
    let mut huruf = String::new();
    let (mut penampung, mut bit) = (0u32, 0);
    for &b in tt {
        penampung = (penampung << 8) | b as u32;
        bit += 8;
        while bit >= 5 {
            huruf.push(ABJAD[((penampung >> (bit - 5)) & 31) as usize] as char);
            bit -= 5;
        }
    }
    if bit > 0 {
        huruf.push(ABJAD[((penampung << (5 - bit)) & 31) as usize] as char);
    }
    let mut hasil = String::from("T1");
    for potong in huruf.as_bytes().chunks(8) {
        hasil.push('-');
        hasil.push_str(std::str::from_utf8(potong).unwrap_or_default());
    }
    hasil
}

/// 64 bita tanda tangan, atau None bila serial tidak sah.
pub fn dekodekan_serial(serial: &str) -> Option<Vec<u8>> {
    let s = serial.trim().to_uppercase();
    let s = s.strip_prefix("T1")?;
    let mut keluar = Vec::new();
    let (mut penampung, mut bit) = (0u32, 0);
    for c in s.chars().filter(|&c| c != '-' && !c.is_whitespace()) {
        penampung = (penampung << 5) | nilai_huruf(c)?;
        bit += 5;
        if bit >= 8 {
            keluar.push(((penampung >> (bit - 8)) & 0xFF) as u8);
            bit -= 8;
        }
    }
    (keluar.len() == 64).then_some(keluar)
}

/// Memeriksa serial untuk satu nomor mesin dengan kunci publik tertanam.
pub fn periksa_serial(serial: &str, nomor: &str) -> bool {
    let (Some(inti), Some(tt)) = (inti_nomor_mesin(nomor), dekodekan_serial(serial)) else {
        return false;
    };
    let pesan = pesan_tanda_tangan(&inti);
    // SAFETY: tt 64 bita, kunci 32 bita, pesan dibaca sepanjang len — sesuai kontrak Monocypher.
    unsafe { crypto_eddsa_check(tt.as_ptr(), KUNCI_PUBLIK.as_ptr(), pesan.as_ptr(), pesan.len()) == 0 }
}

/// Serial yang tersimpan di komputer ini.
pub fn serial_tersimpan() -> Option<String> {
    let k = winreg::RegKey::predef(winreg::enums::HKEY_CURRENT_USER).open_subkey(KUNCI_REGISTRI).ok()?;
    k.get_value::<String, _>("serial").ok().filter(|s| !s.is_empty())
}

/// Menyimpan serial bila cocok untuk komputer ini; false bila tidak cocok.
pub fn simpan_serial(serial: &str) -> bool {
    if !periksa_serial(serial, &nomor_mesin()) {
        return false;
    }
    let Some(tt) = dekodekan_serial(serial) else { return false };
    winreg::RegKey::predef(winreg::enums::HKEY_CURRENT_USER)
        .create_subkey(KUNCI_REGISTRI)
        .and_then(|(k, _)| k.set_value("serial", &kodekan_serial(&tt)))
        .is_ok()
}

/// true bila serial tersimpan sah untuk komputer ini.
pub fn aktif() -> bool {
    serial_tersimpan().is_some_and(|s| periksa_serial(&s, &nomor_mesin()))
}

/// Pesan baku untuk fitur yang terkunci.
pub fn pesan_terkunci(fitur: &str) -> String {
    format!(
        "{fitur} hanya tersedia di TELISIK berlisensi. Versi gratis dapat membuka dan mengukur gambar. \
         Untuk mengaktifkan: buka Aktivasi, salin Nomor Mesin ({}), kirimkan kepada penjual, \
         lalu masukkan serial yang Anda terima.",
        nomor_mesin()
    )
}

#[cfg(test)]
mod uji {
    use super::*;

    #[test]
    fn base32_bolak_balik() {
        let tt: Vec<u8> = (0..64).map(|i| (i * 37 + 5) as u8).collect();
        let s = kodekan_serial(&tt);
        assert!(s.starts_with("T1-"));
        assert_eq!(dekodekan_serial(&s).as_deref(), Some(&tt[..]));
        // huruf yang mudah tertukar dan huruf kecil tetap diterima
        assert_eq!(dekodekan_serial(&s.to_lowercase().replace('0', "o")).as_deref(), Some(&tt[..]));
    }

    #[test]
    fn nomor_mesin_dinormalkan() {
        assert_eq!(inti_nomor_mesin(" tlsk-7f3a-92c1-0b4e-55d0 ").as_deref(), Some("7F3A92C10B4E55D0"));
        assert_eq!(inti_nomor_mesin("TLSK-XYZ"), None);
    }

    #[test]
    fn serial_palsu_ditolak() {
        let palsu = kodekan_serial(&[7u8; 64]);
        assert!(!periksa_serial(&palsu, "TLSK-7F3A-92C1-0B4E-55D0"));
    }
}
