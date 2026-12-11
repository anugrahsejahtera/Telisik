//! Satuan gambar ($INSUNITS) dan format angka hasil ukur (gaya Indonesia: 1.234,56).

pub fn nama(kode: i32) -> &'static str {
    match kode {
        1 => "inci",
        2 => "kaki",
        4 => "mm",
        5 => "cm",
        6 => "m",
        7 => "km",
        14 => "dm",
        _ => "tanpa satuan",
    }
}

/// Faktor ke meter; 0 bila tanpa satuan.
pub fn faktor_meter(kode: i32) -> f64 {
    match kode {
        1 => 0.0254,
        2 => 0.3048,
        4 => 0.001,
        5 => 0.01,
        6 => 1.0,
        7 => 1000.0,
        14 => 0.1,
        _ => 0.0,
    }
}

/// Angka dengan pemisah ribuan titik dan desimal koma.
pub fn angka(v: f64, desimal: usize) -> String {
    let s = format!("{:.*}", desimal, v.abs());
    let (bulat, pecahan) = s.split_once('.').unwrap_or((&s, ""));
    let mut hasil = String::new();
    for (i, c) in bulat.chars().enumerate() {
        if i > 0 && (bulat.len() - i) % 3 == 0 {
            hasil.push('.');
        }
        hasil.push(c);
    }
    if !pecahan.is_empty() {
        hasil.push(',');
        hasil.push_str(pecahan);
    }
    let nol = hasil.chars().all(|c| matches!(c, '0' | '.' | ','));
    if v < 0.0 && !nol {
        hasil.insert(0, '-');
    }
    hasil
}

pub fn panjang(v: f64, kode: i32) -> String {
    let f = faktor_meter(kode);
    if f <= 0.0 {
        format!("{} satuan", angka(v, 3))
    } else if kode == 6 {
        format!("{} m", angka(v, 3))
    } else {
        format!("{} {} ({} m)", angka(v, 2), nama(kode), angka(v * f, 3))
    }
}

pub fn luas(v: f64, kode: i32) -> String {
    let f = faktor_meter(kode);
    if f <= 0.0 {
        format!("{} satuan²", angka(v, 3))
    } else if kode == 6 {
        format!("{} m²", angka(v, 3))
    } else {
        format!("{} m² ({} {}²)", angka(v * f * f, 3), angka(v, 0), nama(kode))
    }
}

/// Koreksi satuan dan skala gambar (DWG lama sering berlabel inci padahal mm/cm/m).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Koreksi {
    /// Ukuran sebenarnya (dalam `satuan`) = skala × panjang di gambar.
    pub skala: f64,
    /// Satuan yang dipakai ($INSUNITS).
    pub satuan: i32,
    /// Dimensi yang sepakat dari seluruh dimensi berangka; 0 dari 0 = diatur pengguna.
    pub cocok: usize,
    pub total: usize,
}

/// Kode satuan dari nama: "mm", "cm", "m", "inci", "kaki", "dm", "km".
pub fn kode(nama: &str) -> Option<i32> {
    match nama.trim().to_lowercase().as_str() {
        "inci" | "inch" | "in" => Some(1),
        "kaki" | "feet" | "ft" => Some(2),
        "mm" => Some(4),
        "cm" => Some(5),
        "m" => Some(6),
        "km" => Some(7),
        "dm" => Some(14),
        _ => None,
    }
}

/// Angka pertama pada teks dimensi. Satu jenis pemisah = desimal ("21,00", "3.5");
/// dua jenis = yang terakhir desimal ("1.234,5"); pemisah sama berulang = ribuan.
pub fn angka_dimensi(teks: &str) -> Option<f64> {
    // Format kaki-inci (12'-6") tidak dipakai menebak
    if teks.contains(['\'', '"']) {
        return None;
    }
    let mut mulai = teks.find(|c: char| c.is_ascii_digit())?;
    // ".5" dan ",5": pemisah di depan angka ikut dibaca
    if mulai > 0 && matches!(teks.as_bytes()[mulai - 1], b'.' | b',') {
        mulai -= 1;
    }
    let isi: String = teks[mulai..].chars().take_while(|c| c.is_ascii_digit() || matches!(c, '.' | ',')).collect();
    let isi = isi.trim_end_matches(['.', ',']);
    let desimal = match (isi.rfind('.'), isi.rfind(',')) {
        (Some(a), Some(b)) => Some(a.max(b)),
        (Some(a), None) if isi.matches('.').count() == 1 => Some(a),
        (None, Some(b)) if isi.matches(',').count() == 1 => Some(b),
        _ => None,
    };
    let bersih: String = isi.char_indices().filter_map(|(i, c)| if c.is_ascii_digit() { Some(c) } else if Some(i) == desimal { Some('.') } else { None }).collect();
    bersih.parse().ok()
}

/// Menebak koreksi dari pasangan (panjang terukur di gambar, angka tertulis di dimensi).
/// None bila dimensi kurang dari 3, tidak sepakat, atau satuan berkas sudah cocok.
pub fn tebak(satuan_berkas: i32, dimensi: &[(f64, f64)]) -> Option<Koreksi> {
    let pakai: Vec<&(f64, f64)> = dimensi.iter().filter(|(u, a)| *u > 1e-9 && *a > 0.0 && u.is_finite() && a.is_finite()).collect();
    if pakai.len() < 3 {
        return None;
    }
    let tengah = |mut v: Vec<f64>| {
        v.sort_by(f64::total_cmp);
        v[v.len() / 2]
    };
    let r = tengah(pakai.iter().map(|(u, a)| a / u).collect());
    let cocok = pakai.iter().filter(|(u, a)| (a / u / r - 1.0).abs() < 0.01).count();
    // Minimal 60% dimensi harus sepakat
    if cocok * 10 < pakai.len() * 6 {
        return None;
    }
    let skala = if (r - 1.0).abs() < 0.01 { 1.0 } else { r };
    let satuan = if matches!(satuan_berkas, 4 | 5 | 6 | 7 | 14) {
        // Satuan metrik di berkas dipercaya; rasio 10^n hanya berarti dimensi ditampilkan dalam satuan lain
        let p = r.log10();
        if skala == 1.0 || (p - p.round()).abs() < 0.002 {
            return None;
        }
        satuan_berkas
    } else {
        // shortcut: satuan ditebak dari besar angka dimensi (ruang bangunan); gambar inci/kaki
        // sungguhan atau site plan besar bisa salah tebak, pengguna dapat mengaturnya sendiri.
        let a = tengah(pakai.iter().map(|(_, a)| *a).collect());
        if a < 200.0 {
            6
        } else if a < 2000.0 {
            5
        } else {
            4
        }
    };
    Some(Koreksi { skala, satuan, cocok, total: pakai.len() })
}

#[cfg(test)]
mod uji {
    #[test]
    fn format_indonesia() {
        assert_eq!(super::angka(1234567.891, 2), "1.234.567,89");
        assert_eq!(super::angka(-0.001, 2), "0,00");
        assert_eq!(super::panjang(2500.0, 4), "2.500,00 mm (2,500 m)");
        assert_eq!(super::luas(2.0e6, 4), "2,000 m² (2.000.000 mm²)");
    }

    #[test]
    fn angka_dimensi() {
        use super::angka_dimensi as a;
        assert_eq!(a("21,00"), Some(21.0));
        assert_eq!(a("L=3.000"), Some(3.0));
        assert_eq!(a("1.234,5"), Some(1234.5));
        assert_eq!(a("1.234.567"), Some(1234567.0));
        assert_eq!(a("3000 mm"), Some(3000.0));
        assert_eq!(a(".5"), Some(0.5));
        assert_eq!(a("L=,75"), Some(0.75));
        assert_eq!(a("12'-6\""), None);
        assert_eq!(a("tanpa"), None);
    }

    #[test]
    fn tebak_koreksi() {
        // Contoh hatchery: berlabel inci, teks 21,00 pada garis 13,1 → meter dengan skala 1,603
        let d = [(13.1, 21.0), (6.238, 10.0), (3.119, 5.0), (1.0, 7.0)];
        let k = super::tebak(1, &d).unwrap();
        assert!((k.skala - 1.603).abs() < 0.001 && k.satuan == 6 && k.cocok == 3 && k.total == 4);
        // Berlabel inci, digambar mm: skala 1, satuan mm
        let k = super::tebak(1, &[(3000.0, 3000.0), (4500.0, 4500.0), (1200.0, 1200.0)]).unwrap();
        assert_eq!((k.skala, k.satuan), (1.0, 4));
        // Berlabel m, dimensi ditampilkan mm (DIMLFAC 1000): tidak dikoreksi
        assert_eq!(super::tebak(6, &[(3.0, 3000.0), (4.5, 4500.0), (1.2, 1200.0)]), None);
        // Berlabel mm dan cocok: tidak dikoreksi
        assert_eq!(super::tebak(4, &[(3000.0, 3000.0), (4500.0, 4500.0), (1200.0, 1200.0)]), None);
        // Tidak sepakat atau terlalu sedikit
        assert_eq!(super::tebak(1, &[(1.0, 2.0), (1.0, 3.0), (1.0, 5.0)]), None);
        assert_eq!(super::tebak(1, &[(1.0, 2.0), (1.0, 2.0)]), None);
    }
}
