//! Warna indeks AutoCAD (ACI) ke RGB — sama dengan tabel di src/warna_aci.cpp versi C++.

/// RGB untuk indeks ACI 1–255; indeks lain menjadi hitam.
pub fn aci_ke_rgb(indeks: u8) -> [u8; 3] {
    match indeks {
        1 => [255, 0, 0],
        2 => [255, 255, 0],
        3 => [0, 255, 0],
        4 => [0, 255, 255],
        5 => [0, 0, 255],
        6 => [255, 0, 255],
        7 => [255, 255, 255],
        8 => [128, 128, 128],
        9 => [192, 192, 192],
        10..=249 => {
            // 24 rona (langkah 15°) × 5 kecerahan × 2 kejenuhan, pola tabel standar AutoCAD
            let urut = (indeks - 10) as u32;
            let rona = (urut / 10) as f64 * 15.0;
            let k = urut % 10;
            let nilai = [1.0, 165.0 / 255.0, 127.0 / 255.0, 76.0 / 255.0, 38.0 / 255.0][(k / 2) as usize];
            let jenuh = if k % 2 == 0 { 1.0 } else { 0.5 };
            hsv_ke_rgb(rona, jenuh, nilai)
        }
        250 => [0x33; 3],
        251 => [0x50; 3],
        252 => [0x69; 3],
        253 => [0x82; 3],
        254 => [0xBE; 3],
        255 => [0xFF; 3],
        _ => [0, 0, 0],
    }
}

fn hsv_ke_rgb(h: f64, s: f64, v: f64) -> [u8; 3] {
    let c = v * s;
    let x = c * (1.0 - ((h / 60.0) % 2.0 - 1.0).abs());
    let m = v - c;
    let (r, g, b) = match (h / 60.0) as u32 {
        0 => (c, x, 0.0),
        1 => (x, c, 0.0),
        2 => (0.0, c, x),
        3 => (0.0, x, c),
        4 => (x, 0.0, c),
        _ => (c, 0.0, x),
    };
    [r, g, b].map(|t| ((t + m) * 255.0).round() as u8)
}

#[cfg(test)]
mod uji {
    use super::*;
    #[test]
    fn warna_dasar_dan_rona() {
        assert_eq!(aci_ke_rgb(1), [255, 0, 0]);
        assert_eq!(aci_ke_rgb(10), [255, 0, 0]); // rona 0°, terang, jenuh penuh
        assert_eq!(aci_ke_rgb(11), [255, 128, 128]); // setengah jenuh
        assert_eq!(aci_ke_rgb(50), [255, 255, 0]); // rona 60°
        assert_eq!(aci_ke_rgb(0), [0, 0, 0]);
    }
}
