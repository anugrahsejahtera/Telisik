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

/// Teks ke WinAnsi (huruf di luar Latin-1 diganti '?').
fn win_ansi(t: &str) -> Vec<u8> {
    t.chars().map(|c| if (c as u32) < 0x100 && !c.is_control() { c as u8 } else { b'?' }).collect()
}

/// `batas`: bagian gambar yang dicetak (mis. tampilan layar); None = semua objek yang tampil.
pub fn buat(g: &Gambar, tampil: impl Fn(usize) -> bool, kertas: Kertas, batas: Option<(Titik, Titik)>) -> Vec<u8> {
    let kotak: Vec<(Titik, Titik)> = g.objek.iter().map(|o| o.bentuk.kotak()).collect();
    // Batas objek yang tampil
    let (mut a, mut z) = ([f64::INFINITY; 2], [f64::NEG_INFINITY; 2]);
    for (i, (p, q)) in kotak.iter().enumerate() {
        if tampil(i) && p[0].is_finite() && q[0].is_finite() {
            a = [a[0].min(p[0]), a[1].min(p[1])];
            z = [z[0].max(q[0]), z[1].max(q[1])];
        }
    }
    if let Some(b) = batas {
        (a, z) = b;
    }
    if !a[0].is_finite() {
        (a, z) = ([0.0, 0.0], [1.0, 1.0]);
    }
    let (lebar, tinggi) = ((z[0] - a[0]).max(1e-9), (z[1] - a[1]).max(1e-9));
    let (panjang, pendek) = kertas.ukuran();
    // Orientasi mengikuti bentuk gambar
    let (w, h) = if lebar >= tinggi { (panjang, pendek) } else { (pendek, panjang) };
    let tepi = 28.35; // 10 mm
    let k = ((w - 2.0 * tepi) as f64 / lebar).min((h - 2.0 * tepi) as f64 / tinggi);
    let ox = tepi as f64 + ((w - 2.0 * tepi) as f64 - lebar * k) / 2.0;
    let oy = tepi as f64 + ((h - 2.0 * tepi) as f64 - tinggi * k) / 2.0;
    let kp = |p: Titik| (((p[0] - a[0]) * k + ox) as f32, ((p[1] - a[1]) * k + oy) as f32);

    let mut c = Content::new();
    c.set_line_width(0.25);
    // Potong di batas cetak
    let (x0, y0) = kp(a);
    let (x1, y1) = kp(z);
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
        let w = if o.warna.iter().map(|&x| x as u32).sum::<u32>() > 600 { [0, 0, 0] } else { o.warna };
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
