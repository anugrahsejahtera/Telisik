//! Ikon vektor TELISIK, digambar ulang dari src/ikon.cpp versi C++ (kotak 32×32, y ke bawah).

use eframe::egui::{Color32, Painter, Pos2, Rect, Shape, Stroke};
use std::f32::consts::PI;

pub const UTAMA: Color32 = Color32::from_rgb(0x0F, 0x76, 0x6E);
pub const AKSEN: Color32 = Color32::from_rgb(0xD9, 0x77, 0x06);
const ABU: Color32 = Color32::from_rgb(0x5B, 0x6B, 0x70);

struct Kuas<'a> {
    p: &'a Painter,
    r: Rect,
    k: f32,
    redup: bool,
}

impl Kuas<'_> {
    fn t(&self, x: f32, y: f32) -> Pos2 {
        Pos2::new(self.r.min.x + x * self.k, self.r.min.y + y * self.k)
    }
    fn w(&self, c: Color32) -> Color32 {
        if self.redup { c.gamma_multiply(0.35) } else { c }
    }
    fn s(&self, c: Color32, tebal: f32) -> Stroke {
        Stroke::new(tebal * self.k, self.w(c))
    }
    fn garis(&self, c: Color32, t: &[(f32, f32)]) {
        let t: Vec<Pos2> = t.iter().map(|&(x, y)| self.t(x, y)).collect();
        self.p.add(Shape::line(t, self.s(c, 2.2)));
    }
    fn tutup(&self, c: Color32, t: &[(f32, f32)]) {
        let t: Vec<Pos2> = t.iter().map(|&(x, y)| self.t(x, y)).collect();
        self.p.add(Shape::closed_line(t, self.s(c, 2.2)));
    }
    fn isi(&self, c: Color32, t: &[(f32, f32)]) {
        let t: Vec<Pos2> = t.iter().map(|&(x, y)| self.t(x, y)).collect();
        self.p.add(Shape::convex_polygon(t, self.w(c), Stroke::NONE));
    }
    fn kotak(&self, c: Color32, x: f32, y: f32, l: f32, h: f32) {
        self.tutup(c, &[(x, y), (x + l, y), (x + l, y + h), (x, y + h)]);
    }
    fn putus(&self, a: (f32, f32), b: (f32, f32)) {
        self.p.extend(Shape::dashed_line(&[self.t(a.0, a.1), self.t(b.0, b.1)], self.s(ABU, 1.4), 3.0 * self.k, 2.0 * self.k));
    }
    /// Busur gaya Qt: sudut derajat berlawanan jarum jam dari arah jam 3.
    #[allow(clippy::too_many_arguments)]
    fn busur(&self, c: Color32, cx: f32, cy: f32, rx: f32, ry: f32, awal: f32, sapuan: f32) {
        let n = (sapuan.abs() / 8.0).ceil().max(4.0) as usize;
        let t: Vec<(f32, f32)> = (0..=n)
            .map(|i| {
                let a = (awal + sapuan * i as f32 / n as f32) * PI / 180.0;
                (cx + rx * a.cos(), cy - ry * a.sin())
            })
            .collect();
        self.garis(c, &t);
    }
    fn titik(&self, x: f32, y: f32) {
        self.p.circle_filled(self.t(x, y), 2.6 * self.k, self.w(AKSEN));
    }
    fn panah_dimensi(&self, c: Color32, a: (f32, f32), b: (f32, f32)) {
        self.garis(c, &[a, b]);
        let l = ((b.0 - a.0).powi(2) + (b.1 - a.1).powi(2)).sqrt();
        let (dx, dy) = ((b.0 - a.0) / l, (b.1 - a.1) / l);
        let (nx, ny) = (-dy, dx);
        self.garis(c, &[(a.0 + dx * 4.0 + nx * 2.5, a.1 + dy * 4.0 + ny * 2.5), a, (a.0 + dx * 4.0 - nx * 2.5, a.1 + dy * 4.0 - ny * 2.5)]);
        self.garis(c, &[(b.0 - dx * 4.0 + nx * 2.5, b.1 - dy * 4.0 + ny * 2.5), b, (b.0 - dx * 4.0 - nx * 2.5, b.1 - dy * 4.0 - ny * 2.5)]);
    }
    fn huruf(&self, c: Color32, x: f32, y: f32, ukuran: f32, s: &str) {
        self.p.text(self.t(x, y), eframe::egui::Align2::CENTER_CENTER, s, eframe::egui::FontId::proportional(ukuran * self.k), self.w(c));
    }
}

/// Gambar ikon `kunci` di kotak `r`. `redup` untuk tombol nonaktif.
pub fn gambar(p: &Painter, r: Rect, kunci: &str, redup: bool) {
    let g = Kuas { p, r, k: r.width() / 32.0, redup };
    let (u, a) = (UTAMA, AKSEN);
    match kunci {
        "buka" => {
            g.tutup(u, &[(4.0, 9.0), (12.0, 9.0), (14.0, 12.0), (27.0, 12.0), (27.0, 26.0), (4.0, 26.0)]);
            g.garis(a, &[(9.0, 19.0), (22.0, 19.0)]);
        }
        "simpan" | "simpanSebagai" => {
            g.tutup(u, &[(5.0, 5.0), (23.0, 5.0), (27.0, 9.0), (27.0, 27.0), (5.0, 27.0)]);
            g.kotak(u, 10.0, 5.0, 11.0, 7.0);
            g.kotak(a, 9.0, 17.0, 14.0, 10.0);
            if kunci == "simpanSebagai" {
                g.garis(a, &[(17.0, 29.0), (29.0, 17.0)]);
            }
        }
        "urungkan" | "ulangi" => {
            let c = |x: f32| if kunci == "ulangi" { 32.0 - x } else { x };
            g.garis(u, &[(c(9.0), 13.0), (c(20.0), 13.0)]);
            g.busur(u, c(20.0), 19.5, 6.5, 6.5, 90.0, if kunci == "ulangi" { 180.0 } else { -180.0 });
            g.garis(u, &[(c(20.0), 26.0), (c(13.0), 26.0)]);
            g.garis(a, &[(c(14.0), 8.0), (c(9.0), 13.0), (c(14.0), 18.0)]);
        }
        "keluar" => {
            g.kotak(u, 5.0, 5.0, 14.0, 22.0);
            g.garis(a, &[(14.0, 16.0), (28.0, 16.0)]);
            g.garis(a, &[(24.0, 12.0), (28.0, 16.0), (24.0, 20.0)]);
        }
        "pdf" | "pdfSemua" => {
            g.tutup(u, &[(7.0, 3.0), (20.0, 3.0), (26.0, 9.0), (26.0, 29.0), (7.0, 29.0)]);
            g.huruf(a, 16.5, 19.0, 9.0, "PDF");
            if kunci == "pdfSemua" {
                g.titik(23.0, 26.0);
            }
        }
        "garis" => {
            g.garis(u, &[(6.0, 26.0), (26.0, 6.0)]);
            g.titik(6.0, 26.0);
            g.titik(26.0, 6.0);
        }
        "pline" => {
            g.garis(u, &[(4.0, 24.0), (12.0, 8.0), (20.0, 22.0), (28.0, 8.0)]);
            g.titik(4.0, 24.0);
            g.titik(28.0, 8.0);
        }
        "persegi" => {
            g.kotak(u, 5.0, 8.0, 22.0, 16.0);
            g.titik(5.0, 24.0);
            g.titik(27.0, 8.0);
        }
        "lingkaran" => {
            g.busur(u, 16.0, 16.0, 11.0, 11.0, 0.0, 360.0);
            g.titik(16.0, 16.0);
        }
        "busur" => {
            g.busur(u, 16.0, 18.0, 11.0, 11.0, 20.0, 140.0);
            g.titik(26.0, 14.0);
            g.titik(6.0, 14.0);
        }
        "elips" => g.busur(u, 16.0, 16.0, 12.0, 7.0, 0.0, 360.0),
        "poligon" => {
            let t: Vec<(f32, f32)> = (0..6).map(|i| (16.0 + 12.0 * (i as f32 * PI / 3.0).cos(), 16.0 + 12.0 * (i as f32 * PI / 3.0).sin())).collect();
            g.tutup(u, &t);
            g.titik(16.0, 16.0);
        }
        "spline" => {
            let t: Vec<(f32, f32)> = (0..=24).map(|i| { let x = 4.0 + i as f32; (x, 16.0 - 9.0 * ((x - 4.0) / 24.0 * 2.0 * PI).sin()) }).collect();
            g.garis(u, &t);
            for (x, y) in [(4.0, 16.0), (10.0, 7.0), (22.0, 25.0), (28.0, 16.0)] {
                g.titik(x, y);
            }
        }
        "teks" => g.huruf(u, 16.0, 16.0, 24.0, "A"),
        "mteks" => {
            g.huruf(u, 12.0, 11.0, 15.0, "A");
            for i in 0..3 {
                let y = 21.0 + i as f32 * 3.5;
                g.p.line_segment([g.t(5.0, y), g.t(27.0 - i as f32 * 4.0, y)], g.s(ABU, 1.6));
            }
        }
        "arsir" => {
            g.kotak(u, 5.0, 5.0, 22.0, 22.0);
            for i in 0..4 {
                let o = i as f32 * 7.0;
                g.p.line_segment([g.t(5.0, 12.0 + o), g.t(12.0 + o, 5.0)], g.s(a, 1.6));
            }
            g.p.line_segment([g.t(13.0, 27.0), g.t(27.0, 13.0)], g.s(a, 1.6));
            g.p.line_segment([g.t(20.0, 27.0), g.t(27.0, 20.0)], g.s(a, 1.6));
        }
        "leader" => {
            g.garis(u, &[(5.0, 27.0), (15.0, 12.0), (28.0, 12.0)]);
            g.isi(a, &[(5.0, 27.0), (6.5, 20.5), (10.5, 23.5)]);
            g.p.line_segment([g.t(16.0, 7.0), g.t(28.0, 7.0)], g.s(ABU, 1.6));
        }
        "blok" => {
            g.kotak(u, 5.0, 5.0, 22.0, 22.0);
            g.busur(a, 13.0, 19.0, 5.0, 5.0, 0.0, 360.0);
            g.garis(a, &[(17.0, 9.0), (24.0, 9.0), (24.0, 16.0)]);
            g.titik(5.0, 27.0);
        }
        "sisip" => {
            g.kotak(u, 12.0, 4.0, 16.0, 16.0);
            g.busur(u, 20.0, 12.0, 4.0, 4.0, 0.0, 360.0);
            g.garis(a, &[(4.0, 28.0), (12.0, 20.0)]);
            g.garis(a, &[(6.0, 20.0), (12.0, 20.0), (12.0, 26.0)]);
        }
        "pindah" => {
            g.garis(u, &[(16.0, 4.0), (16.0, 28.0)]);
            g.garis(u, &[(4.0, 16.0), (28.0, 16.0)]);
            for (p1, p2, p3) in [((16.0, 4.0), (12.0, 8.0), (20.0, 8.0)), ((16.0, 28.0), (12.0, 24.0), (20.0, 24.0)), ((4.0, 16.0), (8.0, 12.0), (8.0, 20.0)), ((28.0, 16.0), (24.0, 12.0), (24.0, 20.0))] {
                g.garis(u, &[p2, p1, p3]);
            }
        }
        "putar" => {
            g.busur(u, 16.0, 16.0, 10.0, 10.0, 60.0, 270.0);
            g.garis(a, &[(22.0, 2.0), (21.0, 7.0), (26.0, 8.0)]);
        }
        "salin" => {
            g.kotak(u, 5.0, 5.0, 15.0, 15.0);
            g.kotak(a, 12.0, 12.0, 15.0, 15.0);
        }
        "skala" => {
            g.kotak(u, 4.0, 16.0, 12.0, 12.0);
            g.kotak(a, 4.0, 4.0, 24.0, 24.0);
            g.garis(a, &[(16.0, 16.0), (26.0, 6.0)]);
        }
        "cermin" => {
            g.putus((16.0, 3.0), (16.0, 29.0));
            g.tutup(u, &[(13.0, 8.0), (13.0, 24.0), (4.0, 24.0)]);
            g.tutup(a, &[(19.0, 8.0), (19.0, 24.0), (28.0, 24.0)]);
        }
        "hapus" => {
            g.kotak(u, 8.0, 9.0, 16.0, 19.0);
            g.garis(u, &[(5.0, 9.0), (27.0, 9.0)]);
            g.garis(u, &[(13.0, 5.0), (19.0, 5.0)]);
            g.garis(a, &[(13.0, 14.0), (13.0, 23.0)]);
            g.garis(a, &[(19.0, 14.0), (19.0, 23.0)]);
        }
        "offset" => {
            g.garis(u, &[(5.0, 26.0), (5.0, 12.0), (19.0, 12.0)]);
            g.garis(a, &[(11.0, 26.0), (11.0, 18.0), (19.0, 18.0)]);
            g.busur(u, 19.0, 19.0, 7.0, 7.0, 90.0, -90.0);
        }
        "trim" => {
            g.garis(u, &[(16.0, 3.0), (16.0, 29.0)]);
            g.garis(u, &[(4.0, 16.0), (16.0, 16.0)]);
            g.putus((16.0, 16.0), (28.0, 16.0));
            g.garis(a, &[(21.0, 11.0), (27.0, 21.0)]);
            g.garis(a, &[(27.0, 11.0), (21.0, 21.0)]);
        }
        "extend" => {
            g.garis(u, &[(26.0, 3.0), (26.0, 29.0)]);
            g.garis(u, &[(4.0, 16.0), (14.0, 16.0)]);
            g.putus((14.0, 16.0), (26.0, 16.0));
            g.garis(a, &[(20.0, 12.0), (24.0, 16.0), (20.0, 20.0)]);
        }
        "fillet" => {
            g.garis(u, &[(5.0, 27.0), (5.0, 17.0)]);
            g.garis(u, &[(15.0, 7.0), (27.0, 7.0)]);
            g.busur(a, 15.0, 17.0, 10.0, 10.0, 90.0, 90.0);
            g.putus((5.0, 17.0), (5.0, 7.0));
            g.putus((5.0, 7.0), (15.0, 7.0));
        }
        "chamfer" => {
            g.garis(u, &[(5.0, 27.0), (5.0, 16.0)]);
            g.garis(u, &[(16.0, 5.0), (27.0, 5.0)]);
            g.garis(a, &[(5.0, 16.0), (16.0, 5.0)]);
            g.putus((5.0, 16.0), (5.0, 5.0));
            g.putus((5.0, 5.0), (16.0, 5.0));
        }
        "break" => {
            g.garis(u, &[(4.0, 16.0), (12.0, 16.0)]);
            g.garis(u, &[(20.0, 16.0), (28.0, 16.0)]);
            g.titik(12.0, 16.0);
            g.titik(20.0, 16.0);
        }
        "array" => {
            for i in 0..3 {
                for j in 0..3 {
                    g.kotak(if i + j == 0 { a } else { u }, 4.0 + i as f32 * 9.0, 4.0 + j as f32 * 9.0, 6.0, 6.0);
                }
            }
        }
        "stretch" => {
            g.garis(u, &[(4.0, 24.0), (4.0, 10.0), (14.0, 10.0)]);
            g.garis(u, &[(4.0, 24.0), (14.0, 24.0)]);
            g.garis(a, &[(14.0, 10.0), (26.0, 10.0), (26.0, 24.0), (14.0, 24.0)]);
            g.putus((13.0, 6.0), (29.0, 6.0));
            g.putus((13.0, 28.0), (29.0, 28.0));
        }
        "join" => {
            g.garis(u, &[(4.0, 24.0), (16.0, 12.0)]);
            g.garis(a, &[(16.0, 12.0), (28.0, 20.0)]);
            g.titik(16.0, 12.0);
        }
        "explode" => {
            g.garis(u, &[(5.0, 12.0), (12.0, 5.0)]);
            g.garis(u, &[(20.0, 5.0), (27.0, 12.0)]);
            g.garis(u, &[(5.0, 20.0), (12.0, 27.0)]);
            g.garis(u, &[(20.0, 27.0), (27.0, 20.0)]);
            g.titik(16.0, 16.0);
        }
        "pilih" => g.tutup(u, &[(8.0, 4.0), (8.0, 25.0), (13.0, 20.0), (17.0, 28.0), (20.0, 26.0), (16.0, 19.0), (23.0, 19.0)]),
        "pilihSemua" => {
            g.p.extend(Shape::dashed_line(&[g.t(4.0, 4.0), g.t(28.0, 4.0), g.t(28.0, 28.0), g.t(4.0, 28.0), g.t(4.0, 4.0)], g.s(ABU, 1.4), 3.0 * g.k, 2.0 * g.k));
            g.kotak(a, 9.0, 9.0, 14.0, 14.0);
        }
        "linear" => {
            g.putus((6.0, 26.0), (6.0, 10.0));
            g.putus((26.0, 26.0), (26.0, 10.0));
            g.panah_dimensi(a, (6.0, 13.0), (26.0, 13.0));
            g.garis(u, &[(6.0, 26.0), (26.0, 22.0)]);
        }
        "sejajar" => {
            g.garis(u, &[(5.0, 26.0), (24.0, 11.0)]);
            g.panah_dimensi(a, (9.0, 20.0), (26.0, 6.0));
        }
        "meteran" => {
            g.kotak(u, 3.0, 11.0, 26.0, 10.0);
            for i in 0..5 {
                let x = 7.0 + i as f32 * 4.5;
                g.p.line_segment([g.t(x, 11.0), g.t(x, if i % 2 == 0 { 17.0 } else { 15.0 })], g.s(a, 1.6));
            }
        }
        "luas" => {
            let t = [(5.0, 24.0), (9.0, 7.0), (24.0, 5.0), (27.0, 20.0), (16.0, 27.0)];
            g.isi(a.gamma_multiply(0.27), &t);
            g.tutup(u, &t);
            for (x, y) in t {
                g.titik(x, y);
            }
        }
        "koordinat" => {
            g.putus((4.0, 28.0), (4.0, 4.0));
            g.putus((4.0, 28.0), (28.0, 28.0));
            g.putus((4.0, 12.0), (20.0, 12.0));
            g.putus((20.0, 12.0), (20.0, 28.0));
            g.garis(u, &[(1.5, 8.0), (4.0, 4.0), (6.5, 8.0)]);
            g.titik(20.0, 12.0);
        }
        "jari" | "dimJari" => {
            g.busur(u, 16.0, 16.0, 11.0, 11.0, 0.0, 360.0);
            g.garis(a, &[(16.0, 16.0), (24.0, 8.0)]);
            g.garis(a, &[(19.0, 9.0), (24.0, 8.0), (23.0, 13.0)]);
            g.titik(16.0, 16.0);
            if kunci == "dimJari" {
                g.huruf(a, 10.0, 24.0, 9.0, "R");
            }
        }
        "diameter" | "dimDiameter" => {
            g.busur(u, 16.0, 16.0, 11.0, 11.0, 0.0, 360.0);
            g.panah_dimensi(a, (8.5, 23.5), (23.5, 8.5));
        }
        "sudut" | "dimSudut" => {
            g.garis(u, &[(5.0, 26.0), (28.0, 26.0)]);
            g.garis(u, &[(5.0, 26.0), (22.0, 6.0)]);
            g.busur(a, 5.0, 26.0, 12.0, 12.0, 0.0, 50.0);
        }
        "panjangBusur" => {
            g.busur(u, 16.0, 20.0, 12.0, 12.0, 20.0, 140.0);
            g.busur(a, 16.0, 19.0, 16.0, 16.0, 25.0, 130.0);
        }
        "cariTeks" => {
            g.busur(u, 13.0, 13.0, 8.0, 8.0, 0.0, 360.0);
            g.garis(a, &[(19.0, 19.0), (28.0, 28.0)]);
        }
        "salinTeks" => {
            g.kotak(u, 3.0, 4.0, 15.0, 11.0);
            g.huruf(u, 10.5, 9.5, 9.0, "1");
            g.kotak(a, 14.0, 17.0, 15.0, 11.0);
            g.huruf(a, 21.5, 22.5, 9.0, "2");
        }
        "semua" => {
            g.kotak(u, 9.0, 9.0, 14.0, 14.0);
            for (x, y, dx, dy) in [(4.0, 4.0, 1.0, 1.0), (28.0, 4.0, -1.0, 1.0), (4.0, 28.0, 1.0, -1.0), (28.0, 28.0, -1.0, -1.0)] {
                g.garis(a, &[(x + 6.0 * dx, y), (x, y), (x, y + 6.0 * dy)]);
            }
        }
        "perbesar" | "zoomPilihan" => {
            g.busur(u, 13.0, 13.0, 9.0, 9.0, 0.0, 360.0);
            g.garis(u, &[(20.0, 20.0), (28.0, 28.0)]);
            g.garis(a, &[(9.0, 13.0), (17.0, 13.0)]);
            g.garis(a, &[(13.0, 9.0), (13.0, 17.0)]);
        }
        "geser" => {
            g.tutup(u, &[(11.0, 28.0), (6.0, 18.0), (9.0, 16.0), (12.0, 20.0), (12.0, 7.0), (15.0, 7.0), (15.0, 15.0), (18.0, 6.0), (21.0, 6.0), (21.0, 15.0), (24.0, 9.0), (27.0, 10.0), (25.0, 28.0)]);
        }
        "gelap" => {
            g.p.rect_filled(Rect::from_min_max(g.t(3.0, 6.0), g.t(29.0, 26.0)), 3.0 * g.k, g.w(Color32::from_rgb(0x1F, 0x29, 0x33)));
            g.p.line_segment([g.t(7.0, 21.0), g.t(25.0, 11.0)], g.s(Color32::from_rgb(0x5F, 0xD3, 0xC6), 2.0));
            g.p.line_segment([g.t(7.0, 12.0), g.t(16.0, 21.0)], g.s(Color32::from_rgb(0xF5, 0x9E, 0x0B), 2.0));
        }
        "tampilDimensi" => {
            g.panah_dimensi(a, (4.0, 26.0), (28.0, 26.0));
            g.busur(u, 16.0, 16.0, 12.0, 7.0, 20.0, 140.0);
            g.busur(u, 16.0, 8.0, 12.0, 7.0, 200.0, 140.0);
            g.busur(u, 16.0, 12.0, 3.5, 3.5, 0.0, 360.0);
        }
        "lapisan" => {
            for i in (0..3).rev() {
                let y = i as f32 * 6.0;
                let t = [(16.0, 4.0 + y), (28.0, 10.0 + y), (16.0, 16.0 + y), (4.0, 10.0 + y)];
                g.isi(Color32::from_rgb(255, 253, 247), &t);
                g.tutup(if i == 0 { a } else { u }, &t);
            }
        }
        "tangkap" => {
            g.kotak(u, 9.0, 9.0, 14.0, 14.0);
            g.garis(a, &[(16.0, 2.0), (16.0, 30.0)]);
            g.garis(a, &[(2.0, 16.0), (30.0, 16.0)]);
        }
        "ortho" => {
            g.garis(u, &[(6.0, 4.0), (6.0, 26.0), (28.0, 26.0)]);
            g.kotak(a, 6.0, 20.0, 6.0, 6.0);
        }
        "polar" => {
            g.garis(u, &[(5.0, 27.0), (28.0, 27.0)]);
            for s in [30.0f32, 60.0] {
                let r = s * PI / 180.0;
                g.putus((5.0, 27.0), (5.0 + 22.0 * r.cos(), 27.0 - 22.0 * r.sin()));
            }
            g.garis(a, &[(5.0, 27.0), (5.0 + 22.0 * (PI / 4.0).cos(), 27.0 - 22.0 * (PI / 4.0).sin())]);
        }
        "grid" | "snap" => {
            for i in 0..4 {
                for j in 0..4 {
                    g.p.circle_filled(g.t(5.0 + i as f32 * 7.3, 5.0 + j as f32 * 7.3), 1.3 * g.k, g.w(u));
                }
            }
            if kunci == "snap" {
                g.titik(12.3, 19.6);
            }
        }
        "hasilUkur" => {
            g.kotak(u, 4.0, 5.0, 24.0, 22.0);
            g.garis(u, &[(4.0, 11.0), (28.0, 11.0)]);
            g.garis(a, &[(8.0, 16.0), (24.0, 16.0)]);
            g.garis(a, &[(8.0, 21.0), (20.0, 21.0)]);
        }
        "tentang" => {
            g.busur(u, 16.0, 16.0, 12.0, 12.0, 0.0, 360.0);
            g.garis(a, &[(16.0, 14.0), (16.0, 23.0)]);
            g.titik(16.0, 9.5);
        }
        "kunci" => {
            g.kotak(u, 7.0, 14.0, 18.0, 14.0);
            g.busur(u, 16.0, 13.0, 6.0, 8.0, 0.0, 180.0);
            g.garis(a, &[(16.0, 20.0), (16.0, 23.5)]);
            g.titik(16.0, 19.5);
        }
        "pintasan" => {
            g.kotak(u, 3.0, 9.0, 26.0, 15.0);
            for i in 0..5 {
                g.p.circle_filled(g.t(8.0 + i as f32 * 4.0, 14.0), 1.3 * g.k, g.w(a));
            }
            g.garis(a, &[(10.0, 19.5), (22.0, 19.5)]);
        }
        _ => {
            // shortcut: ikon belum ada → tanda titik di kotak
            g.kotak(ABU, 6.0, 6.0, 20.0, 20.0);
            g.titik(16.0, 16.0);
        }
    }
}
