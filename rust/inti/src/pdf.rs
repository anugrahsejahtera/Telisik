//! Ekspor PDF vektor: seluruh objek yang tampil, dipaskan ke satu halaman kertas.
//! Pengganti "Cetak" versi C++; mencetak ke printer dilakukan dari pembaca PDF.

use crate::geometri::titik_busur;
use crate::{Bentuk, Gambar, Titik};
use pdf_writer::{Content, Name, Pdf, Rect, Ref, Str};

#[derive(Clone, Copy, PartialEq, Eq, Default, Debug)]
pub enum Kertas {
    #[default]
    A4,
    A3,
    A2,
}

impl Kertas {
    pub const SEMUA: [Kertas; 3] = [Kertas::A4, Kertas::A3, Kertas::A2];
    pub fn nama(self) -> &'static str {
        match self {
            Kertas::A4 => "A4",
            Kertas::A3 => "A3",
            Kertas::A2 => "A2",
        }
    }
    /// Sisi panjang dan pendek dalam poin (1/72 inci).
    fn ukuran(self) -> (f32, f32) {
        match self {
            Kertas::A4 => (841.89, 595.28),
            Kertas::A3 => (1190.55, 841.89),
            Kertas::A2 => (1683.78, 1190.55),
        }
    }
}

/// Cara warna objek dicetak.
#[derive(Clone, Copy, PartialEq, Eq, Default, Debug)]
pub enum ModeWarna {
    /// Warna asli; putih (ACI 7) dicetak hitam.
    #[default]
    Asli,
    /// Semua objek hitam (hemat tinta, jelas saat difotokopi).
    HitamPutih,
    /// Warna diubah ke tingkat abu-abu menurut kecerahannya.
    Abu,
}

impl ModeWarna {
    pub const SEMUA: [ModeWarna; 3] = [ModeWarna::Asli, ModeWarna::HitamPutih, ModeWarna::Abu];
    pub fn nama(self) -> &'static str {
        match self {
            ModeWarna::Asli => "Warna asli",
            ModeWarna::HitamPutih => "Hitam-putih",
            ModeWarna::Abu => "Abu-abu",
        }
    }
    /// Warna cetak dari warna objek.
    pub fn ubah(self, w: [u8; 3]) -> [u8; 3] {
        let terang = w.iter().map(|&x| x as u32).sum::<u32>() > 600;
        match self {
            ModeWarna::HitamPutih => [0, 0, 0],
            _ if terang => [0, 0, 0],
            ModeWarna::Asli => w,
            ModeWarna::Abu => {
                // Kecerahan dipadatkan ke 0..160 agar garis terang tetap terbaca di kertas putih
                let l = (0.299 * w[0] as f64 + 0.587 * w[1] as f64 + 0.114 * w[2] as f64) / 255.0;
                let v = (l * 160.0).round() as u8;
                [v, v, v]
            }
        }
    }
}

/// Kotak keterangan standar tanpa kop di pojok kanan bawah.
#[derive(Clone, Default, Debug)]
pub struct Etiket {
    pub judul: String,
    /// Kosong = tanggal hari ini (UTC).
    pub tanggal: String,
}

/// Pilihan cetak lengkap.
#[derive(Clone, Default, Debug)]
pub struct Opsi {
    pub kertas: Kertas,
    /// Bagian gambar yang dicetak (mis. tampilan layar); None = semua objek yang tampil.
    pub batas: Option<(Titik, Titik)>,
    pub warna: ModeWarna,
    pub etiket: Option<Etiket>,
    /// Skala tetap 1:n (mis. 50, 100, 200); None = dipaskan ke kertas.
    /// Diabaikan bila satuan gambar tidak diketahui.
    pub skala: Option<u32>,
}

/// Poin kertas per satuan gambar pada skala tetap 1:n; None bila satuan tidak diketahui.
fn pt_tetap(g: &Gambar, n: u32) -> Option<f64> {
    let f = crate::satuan::faktor_meter(g.satuan);
    (f > 0.0 && n > 0).then(|| g.skala() * f * 1000.0 / n as f64 * 72.0 / 25.4)
}

/// Penyebut skala bila gambar dipaskan ke kertas (mis. 183,4 untuk ±1:183);
/// dipakai untuk memberi tahu bila skala tetap tidak muat. None bila satuan tidak diketahui.
pub fn skala_pas(g: &Gambar, tampil: impl Fn(usize) -> bool, opsi: &Opsi) -> Option<f64> {
    Some(pt_tetap(g, 1)? / tata(g, &tampil, opsi).3)
}

/// Tanggal hari ini (UTC) dalam bentuk "11-12-2026".
pub fn tanggal_hari_ini() -> String {
    let detik = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0);
    let (t, b, h) = tanggal_dari_hari((detik / 86_400) as i64);
    format!("{h:02}-{b:02}-{t}")
}

/// Hari sejak 1-1-1970 ke (tahun, bulan, tanggal); algoritme civil_from_days.
fn tanggal_dari_hari(z: i64) -> (i64, u32, u32) {
    let z = z + 719_468;
    let era = z.div_euclid(146_097);
    let doe = z.rem_euclid(146_097);
    let yoe = (doe - doe / 1460 + doe / 36_524 - doe / 146_096) / 365;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let d = (doy - (153 * mp + 2) / 5 + 1) as u32;
    let m = if mp < 10 { mp + 3 } else { mp - 9 } as u32;
    (yoe + era * 400 + if m <= 2 { 1 } else { 0 }, m, d)
}

/// Keterangan skala: skala dipaskan ke kertas, dibulatkan agar mudah dibaca.
pub fn teks_skala(k_pt_per_satuan: f64, satuan: i32) -> String {
    let f = crate::satuan::faktor_meter(satuan);
    if f <= 0.0 || k_pt_per_satuan <= 0.0 {
        return "Tidak berskala (satuan tidak diketahui)".into();
    }
    // 1 pt = 25,4/72 mm di kertas
    let n = f * 1000.0 / (k_pt_per_satuan * 25.4 / 72.0);
    format!("± 1:{} (dipaskan ke kertas)", crate::satuan::angka(n, 0))
}

/// Teks ke WinAnsi (huruf di luar Latin-1 diganti '?').
fn win_ansi(t: &str) -> Vec<u8> {
    t.chars().map(|c| if (c as u32) < 0x100 && !c.is_control() { c as u8 } else { b'?' }).collect()
}

/// `batas`: bagian gambar yang dicetak (mis. tampilan layar); None = semua objek yang tampil.
pub fn buat(g: &Gambar, tampil: impl Fn(usize) -> bool, kertas: Kertas, batas: Option<(Titik, Titik)>) -> Vec<u8> {
    buat_dengan(g, tampil, &Opsi { kertas, batas, ..Default::default() })
}

/// Tinggi pita etiket (poin) yang disisihkan di bawah gambar.
const TINGGI_ETIKET: f32 = 48.0;

/// Tata letak: (batas gambar, ukuran kertas, tepi bawah, poin per satuan bila dipaskan).
fn tata(g: &Gambar, tampil: &impl Fn(usize) -> bool, opsi: &Opsi) -> ((Titik, Titik), (f32, f32), f32, f64) {
    let kotak: Vec<(Titik, Titik)> = g.objek.iter().map(|o| o.bentuk.kotak()).collect();
    // Batas objek yang tampil, tanpa pencilan
    let (mut a, mut z) = crate::geometri::batas_utama(&kotak, tampil).unwrap_or(([0.0, 0.0], [1.0, 1.0]));
    if let Some(b) = opsi.batas {
        (a, z) = b;
    }
    let (lebar, tinggi) = ((z[0] - a[0]).max(1e-9), (z[1] - a[1]).max(1e-9));
    let (panjang, pendek) = opsi.kertas.ukuran();
    // Orientasi mengikuti bentuk gambar
    let (w, h) = if lebar >= tinggi { (panjang, pendek) } else { (pendek, panjang) };
    let tepi = 28.35; // 10 mm
    // Etiket menempati pita di bawah agar tidak menimpa gambar
    let bawah = tepi + if opsi.etiket.is_some() { TINGGI_ETIKET + 6.0 } else { 0.0 };
    let k = ((w - 2.0 * tepi) as f64 / lebar).min((h - tepi - bawah) as f64 / tinggi);
    ((a, z), (w, h), bawah, k)
}

/// Ekspor PDF dengan pilihan warna, etiket dan skala.
pub fn buat_dengan(g: &Gambar, tampil: impl Fn(usize) -> bool, opsi: &Opsi) -> Vec<u8> {
    let kertas = opsi.kertas;
    let kotak: Vec<(Titik, Titik)> = g.objek.iter().map(|o| o.bentuk.kotak()).collect();
    let ((a, z), (w, h), bawah, k_pas) = tata(g, &tampil, opsi);
    let (lebar, tinggi) = ((z[0] - a[0]).max(1e-9), (z[1] - a[1]).max(1e-9));
    let tepi = 28.35;
    let tetap = opsi.skala.and_then(|n| Some((n, pt_tetap(g, n)?)));
    // Skala tetap: gambar tetap di tengah kertas; yang lebih besar dari kertas terpotong
    let k = tetap.map_or(k_pas, |(_, k)| k);
    let ox = tepi as f64 + ((w - 2.0 * tepi) as f64 - lebar * k) / 2.0;
    let oy = bawah as f64 + ((h - tepi - bawah) as f64 - tinggi * k) / 2.0;
    let kp = |p: Titik| (((p[0] - a[0]) * k + ox) as f32, ((p[1] - a[1]) * k + oy) as f32);

    let mut c = Content::new();
    c.set_line_width(0.25);
    // Potong di batas cetak
    let (x0, y0) = kp(a);
    let (x1, y1) = kp(z);
    let (x0, y0, x1, y1) = (x0.max(tepi), y0.max(bawah), x1.min(w - tepi), y1.min(h - tepi));
    c.save_state();
    c.rect(x0, y0, x1 - x0, y1 - y0);
    c.clip_nonzero();
    c.end_path();
    let mut warna_kini = None;
    for (i, o) in g.objek.iter().enumerate() {
        let (p, q) = kotak[i];
        if !tampil(i) || q[0] < a[0] || p[0] > z[0] || q[1] < a[1] || p[1] > z[1] {
            continue;
        }
        // Warna putih (ACI 7) dicetak hitam di kertas putih
        let w = opsi.warna.ubah(o.warna);
        if warna_kini != Some(w) {
            let (r, g, b) = (w[0] as f32 / 255.0, w[1] as f32 / 255.0, w[2] as f32 / 255.0);
            c.set_stroke_rgb(r, g, b);
            c.set_fill_rgb(r, g, b);
            warna_kini = Some(w);
        }
        let garis = |t: &[Titik], tutup: bool, c: &mut Content| {
            if t.len() < 2 {
                return;
            }
            let (x, y) = kp(t[0]);
            c.move_to(x, y);
            for p in &t[1..] {
                let (x, y) = kp(*p);
                c.line_to(x, y);
            }
            if tutup {
                c.close_path();
            }
            c.stroke();
        };
        match &o.bentuk {
            Bentuk::Garis(p, q) => garis(&[*p, *q], false, &mut c),
            Bentuk::Lintasan { titik, tutup } => garis(titik, *tutup, &mut c),
            Bentuk::Busur { pusat, r, awal, akhir } => {
                let n = ((r * k).sqrt() * (akhir - awal).abs() * 2.0).clamp(8.0, 720.0) as usize;
                let t: Vec<Titik> = (0..=n).map(|j| titik_busur(*pusat, *r, awal + (akhir - awal) * j as f64 / n as f64)).collect();
                garis(&t, false, &mut c);
            }
            Bentuk::Isian(t) if t.len() >= 3 => {
                let (x, y) = kp(t[0]);
                c.move_to(x, y);
                for p in &t[1..] {
                    let (x, y) = kp(*p);
                    c.line_to(x, y);
                }
                c.close_path();
                c.fill_nonzero();
            }
            Bentuk::Isian(_) => {}
            Bentuk::Titik(p) => {
                let (x, y) = kp(*p);
                c.rect(x - 0.3, y - 0.3, 0.6, 0.6);
                c.fill_nonzero();
            }
            Bentuk::Teks { pos, tinggi, sudut, isi } => {
                // Tinggi teks DXF = tinggi huruf kapital (±0,72 em Helvetica)
                let ukuran = (tinggi * k / 0.72) as f32;
                if ukuran < 0.5 {
                    continue;
                }
                let (s, co) = (*sudut as f32).sin_cos();
                for (b, baris) in isi.lines().enumerate() {
                    let (x, y) = kp([pos[0] + sudut.sin() * tinggi * 1.6 * b as f64, pos[1] - sudut.cos() * tinggi * 1.6 * b as f64]);
                    c.begin_text();
                    c.set_font(Name(b"F1"), 1.0);
                    c.set_text_matrix([co * ukuran, s * ukuran, -s * ukuran, co * ukuran, x, y]);
                    c.show(Str(&win_ansi(baris)));
                    c.end_text();
                }
            }
        }
    }

    c.restore_state();
    if let Some(e) = &opsi.etiket {
        let skala = match tetap {
            Some((n, _)) => format!("1:{n}"),
            None => teks_skala(k / g.skala(), g.satuan),
        };
        etiket(&mut c, e, w, kertas, skala);
    }

    let (katalog, pohon, halaman, huruf, isi) = (Ref::new(1), Ref::new(2), Ref::new(3), Ref::new(4), Ref::new(5));
    let mut pdf = Pdf::new();
    pdf.catalog(katalog).pages(pohon);
    pdf.pages(pohon).kids([halaman]).count(1);
    let mut p = pdf.page(halaman);
    p.media_box(Rect::new(0.0, 0.0, w, h));
    p.parent(pohon);
    p.contents(isi);
    p.resources().fonts().pair(Name(b"F1"), huruf);
    drop(p);
    pdf.type1_font(huruf).base_font(Name(b"Helvetica")).encoding_predefined(Name(b"WinAnsiEncoding"));
    let aliran = c.finish();
    pdf.stream(isi, aliran.as_slice());
    pdf.finish()
}

/// Gambar kotak etiket di pojok kanan bawah (tanpa kop instansi).
fn etiket(c: &mut Content, e: &Etiket, w: f32, kertas: Kertas, skala: String) {
    let tepi = 28.35;
    let (lb, tg) = (260.0_f32.min(w - 2.0 * tepi), TINGGI_ETIKET);
    let (x, y) = (w - tepi - lb, tepi);
    c.set_stroke_rgb(0.0, 0.0, 0.0);
    c.set_fill_rgb(0.0, 0.0, 0.0);
    c.set_line_width(0.6);
    c.rect(x, y, lb, tg);
    c.stroke();
    c.set_line_width(0.3);
    let garis_y = y + tg - 18.0;
    c.move_to(x, garis_y);
    c.line_to(x + lb, garis_y);
    c.stroke();
    let tanggal = if e.tanggal.trim().is_empty() { tanggal_hari_ini() } else { e.tanggal.clone() };
    let tulis = |c: &mut Content, tx: f32, ty: f32, ukuran: f32, isi: &str| {
        c.begin_text();
        c.set_font(Name(b"F1"), ukuran);
        c.next_line(tx, ty);
        c.show(Str(&win_ansi(isi)));
        c.end_text();
    };
    let judul: String = if e.judul.trim().is_empty() { "TANPA JUDUL".into() } else { e.judul.to_uppercase() };
    let judul: String = judul.chars().take(48).collect();
    tulis(c, x + 5.0, garis_y + 5.5, 9.0, &judul);
    tulis(c, x + 5.0, y + 18.0, 7.0, &format!("Skala: {skala}"));
    tulis(c, x + 5.0, y + 7.0, 7.0, &format!("Kertas: {}    Tanggal: {tanggal}", kertas.nama()));
}

#[cfg(test)]
mod uji {
    use super::*;

    #[test]
    fn mode_warna() {
        assert_eq!(ModeWarna::Asli.ubah([255, 0, 0]), [255, 0, 0]);
        assert_eq!(ModeWarna::Asli.ubah([255, 255, 255]), [0, 0, 0]);
        assert_eq!(ModeWarna::HitamPutih.ubah([0, 200, 0]), [0, 0, 0]);
        let [a, b, c] = ModeWarna::Abu.ubah([255, 0, 0]);
        assert!(a == b && b == c && a > 0 && a < 160);
    }

    #[test]
    fn tanggal() {
        assert_eq!(tanggal_dari_hari(0), (1970, 1, 1));
        assert_eq!(tanggal_dari_hari(20_798), (2026, 12, 11));
        assert_eq!(tanggal_dari_hari(19_782), (2024, 2, 29));
    }

    #[test]
    fn skala() {
        // 1 m di kertas A4 dengan k = 72/25,4 pt per satuan mm → 1:1
        assert!(teks_skala(72.0 / 25.4, 4).starts_with("± 1:1 "));
        assert!(teks_skala(1.0, 0).starts_with("Tidak berskala"));
    }

    #[test]
    fn skala_tetap() {
        let mut g = Gambar { satuan: 6, ..Default::default() };
        g.objek.push(crate::Objek { bentuk: Bentuk::Garis([0.0, 0.0], [10.0, 0.0]), lapisan: 0, warna: [0, 0, 0], entitas: 0, pola: 0 });
        let mut opsi = Opsi { kertas: Kertas::A3, skala: Some(100), etiket: Some(Etiket::default()), ..Default::default() };
        // A3 mendatar: 400 mm bersih, 10 m muat sampai ±1:25
        assert!((skala_pas(&g, |_| true, &opsi).unwrap() - 25.0).abs() < 0.1);
        let teks = String::from_utf8_lossy(&buat_dengan(&g, |_| true, &opsi)).to_string();
        assert!(teks.contains("Skala: 1:100"));
        // 10 m pada 1:100 = 100 mm = 283,46 pt, dimulai di tengah kertas A3 (1190,55 pt)
        assert!(teks.contains("453.54 ") || teks.contains("453.5"), "{teks}");
        g.satuan = 0;
        assert!(skala_pas(&g, |_| true, &opsi).is_none());
        opsi.skala = Some(50);
        assert!(String::from_utf8_lossy(&buat_dengan(&g, |_| true, &opsi)).contains("Tidak berskala"));
    }

    #[test]
    fn etiket_masuk_pdf() {
        let mut g = Gambar::default();
        g.objek.push(crate::Objek { bentuk: Bentuk::Garis([0.0, 0.0], [1000.0, 500.0]), lapisan: 0, warna: [255, 0, 0], entitas: 0, pola: 0 });
        let opsi = Opsi { etiket: Some(Etiket { judul: "Denah Masjid".into(), tanggal: "11-12-2026".into() }), warna: ModeWarna::HitamPutih, ..Default::default() };
        let isi = buat_dengan(&g, |_| true, &opsi);
        let teks = String::from_utf8_lossy(&isi);
        assert!(teks.starts_with("%PDF"));
        assert!(teks.contains("DENAH MASJID") && teks.contains("11-12-2026"));
    }
}
