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

#[cfg(test)]
mod uji {
    #[test]
    fn format_indonesia() {
        assert_eq!(super::angka(1234567.891, 2), "1.234.567,89");
        assert_eq!(super::angka(-0.001, 2), "0,00");
        assert_eq!(super::panjang(2500.0, 4), "2.500,00 mm (2,500 m)");
        assert_eq!(super::luas(2.0e6, 4), "2,000 m² (2.000.000 mm²)");
    }
}
