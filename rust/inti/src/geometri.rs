//! Geometri 2D: transformasi afin dan perhitungan untuk ukur, pilih, dan tangkap titik.

use crate::gambar::{Bentuk, Titik};
use std::f64::consts::TAU;

/// Transformasi afin 2D: x' = a·x + b·y + c, y' = d·x + e·y + f.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Ubah {
    pub a: f64,
    pub b: f64,
    pub c: f64,
    pub d: f64,
    pub e: f64,
    pub f: f64,
}

impl Default for Ubah {
    fn default() -> Self {
        Ubah::SATUAN
    }
}

impl Ubah {
    pub const SATUAN: Ubah = Ubah { a: 1.0, b: 0.0, c: 0.0, d: 0.0, e: 1.0, f: 0.0 };

    pub fn geser(dx: f64, dy: f64) -> Ubah {
        Ubah { c: dx, f: dy, ..Ubah::SATUAN }
    }
    /// Putar `sudut` radian (berlawanan jarum jam) terhadap `pusat`.
    pub fn putar(pusat: Titik, sudut: f64) -> Ubah {
        let (s, c) = sudut.sin_cos();
        Ubah { a: c, b: -s, c: pusat[0] - c * pusat[0] + s * pusat[1], d: s, e: c, f: pusat[1] - s * pusat[0] - c * pusat[1] }
    }
    pub fn skala(pusat: Titik, k: f64) -> Ubah {
        Ubah { a: k, b: 0.0, c: pusat[0] * (1.0 - k), d: 0.0, e: k, f: pusat[1] * (1.0 - k) }
    }
    /// Cermin terhadap garis yang melalui p dan q.
    pub fn cermin(p: Titik, q: Titik) -> Ubah {
        let (dx, dy) = (q[0] - p[0], q[1] - p[1]);
        let l2 = dx * dx + dy * dy;
        if l2 < 1e-24 {
            return Ubah::SATUAN;
        }
        let (a, b, e) = ((dx * dx - dy * dy) / l2, 2.0 * dx * dy / l2, (dy * dy - dx * dx) / l2);
        let linier = Ubah { a, b, c: 0.0, d: b, e, f: 0.0 };
        let t = linier.titik(p);
        Ubah { c: p[0] - t[0], f: p[1] - t[1], ..linier }
    }

    pub fn titik(&self, p: Titik) -> Titik {
        [self.a * p[0] + self.b * p[1] + self.c, self.d * p[0] + self.e * p[1] + self.f]
    }
    /// Hanya bagian linier (untuk vektor arah).
    pub fn vektor(&self, v: Titik) -> Titik {
        [self.a * v[0] + self.b * v[1], self.d * v[0] + self.e * v[1]]
    }
    /// self ∘ l (l diterapkan lebih dulu).
    pub fn gabung(&self, l: &Ubah) -> Ubah {
        Ubah {
            a: self.a * l.a + self.b * l.d,
            b: self.a * l.b + self.b * l.e,
            c: self.a * l.c + self.b * l.f + self.c,
            d: self.d * l.a + self.e * l.d,
            e: self.d * l.b + self.e * l.e,
            f: self.d * l.c + self.e * l.f + self.f,
        }
    }
    pub fn det(&self) -> f64 {
        self.a * self.e - self.b * self.d
    }
    pub fn cermin_kah(&self) -> bool {
        self.det() < 0.0
    }
    /// Faktor skala rata-rata (akar determinan).
    pub fn faktor(&self) -> f64 {
        self.det().abs().sqrt()
    }
    /// Skala seragam bila bentuk tetap sebangun (lingkaran tetap lingkaran).
    pub fn skala_seragam(&self) -> Option<f64> {
        let sx = self.a.hypot(self.d);
        let sy = self.b.hypot(self.e);
        let tegak = (self.a * self.b + self.d * self.e).abs() <= 1e-9 * sx * sy;
        ((sx - sy).abs() <= 1e-9 * sx.max(sy) && tegak).then_some(sx)
    }
    /// Sudut sumbu X setelah diubah (radian).
    pub fn sudut(&self) -> f64 {
        self.d.atan2(self.a)
    }
    /// Arah sudut `a` (radian) setelah bagian linier diterapkan.
    pub fn arah(&self, a: f64) -> f64 {
        let v = self.vektor([a.cos(), a.sin()]);
        v[1].atan2(v[0])
    }
    pub fn satuan_kah(&self) -> bool {
        *self == Ubah::SATUAN
    }
}

/// Busur yang diubah: tetap busur bila skala seragam; arah terbalik bila dicermin.
pub fn ubah_busur(u: &Ubah, pusat: Titik, r: f64, awal: f64, akhir: f64) -> Bentuk {
    if let Some(s) = u.skala_seragam() {
        let penuh = akhir - awal >= TAU - 1e-12;
        let (awal, akhir) = if penuh {
            let a = u.arah(awal);
            (a, a + TAU)
        } else if u.cermin_kah() {
            let (a, mut z) = (u.arah(akhir), u.arah(awal));
            while z <= a {
                z += TAU;
            }
            (a, z)
        } else {
            let (a, mut z) = (u.arah(awal), u.arah(akhir));
            while z <= a {
                z += TAU;
            }
            (a, z)
        };
        return Bentuk::Busur { pusat: u.titik(pusat), r: r * s, awal, akhir };
    }
    // Skala tak seragam: lingkaran menjadi elips, dipecah menjadi ruas
    let n = (((akhir - awal) / TAU) * 72.0).ceil().max(8.0) as usize;
    let titik = (0..=n)
        .map(|i| {
            let t = awal + (akhir - awal) * i as f64 / n as f64;
            u.titik([pusat[0] + r * t.cos(), pusat[1] + r * t.sin()])
        })
        .collect();
    Bentuk::Lintasan { titik, tutup: false }
}

impl Bentuk {
    /// Bentuk setelah diubah. Teks yang dicermin tetap terbaca (seperti MIRRTEXT 0 AutoCAD).
    pub fn diubah(&self, u: &Ubah) -> Bentuk {
        match self {
            Bentuk::Garis(p, q) => Bentuk::Garis(u.titik(*p), u.titik(*q)),
            Bentuk::Lintasan { titik, tutup } => Bentuk::Lintasan { titik: titik.iter().map(|p| u.titik(*p)).collect(), tutup: *tutup },
            Bentuk::Isian(t) => Bentuk::Isian(t.iter().map(|p| u.titik(*p)).collect()),
            Bentuk::Titik(p) => Bentuk::Titik(u.titik(*p)),
            Bentuk::Busur { pusat, r, awal, akhir } => ubah_busur(u, *pusat, *r, *awal, *akhir),
            Bentuk::Teks { pos, tinggi, sudut, isi } => Bentuk::Teks {
                pos: u.titik(*pos),
                tinggi: tinggi * u.faktor(),
                sudut: if u.cermin_kah() { *sudut } else { u.arah(*sudut) },
                isi: isi.clone(),
            },
        }
    }

    /// Kotak batas (min, maks).
    pub fn kotak(&self) -> (Titik, Titik) {
        let mut a = [f64::INFINITY; 2];
        let mut z = [f64::NEG_INFINITY; 2];
        let mut tambah = |p: Titik| {
            a = [a[0].min(p[0]), a[1].min(p[1])];
            z = [z[0].max(p[0]), z[1].max(p[1])];
        };
        match self {
            Bentuk::Garis(p, q) => {
                tambah(*p);
                tambah(*q)
            }
            Bentuk::Lintasan { titik, .. } | Bentuk::Isian(titik) => titik.iter().for_each(|p| tambah(*p)),
            Bentuk::Busur { pusat, r, .. } => {
                tambah([pusat[0] - r, pusat[1] - r]);
                tambah([pusat[0] + r, pusat[1] + r])
            }
            Bentuk::Titik(p) => tambah(*p),
            Bentuk::Teks { pos, tinggi, sudut, isi } => {
                // Perkiraan: lebar huruf ~0,8 tinggi, baris dipisah \n
                let baris = isi.lines().count().max(1) as f64;
                let lebar = isi.lines().map(|l| l.chars().count()).max().unwrap_or(0) as f64 * tinggi * 0.8;
                let (s, c) = sudut.sin_cos();
                let tinggi_total = tinggi * (1.0 + (baris - 1.0) * 1.6);
                for (x, y) in [(0.0, 0.0), (lebar, 0.0), (0.0, -tinggi_total + tinggi), (lebar, -tinggi_total + tinggi), (0.0, *tinggi), (lebar, *tinggi)] {
                    tambah([pos[0] + x * c - y * s, pos[1] + x * s + y * c]);
                }
            }
        }
        (a, z)
    }

    /// Jarak terdekat titik ke bentuk.
    pub fn jarak(&self, p: Titik) -> f64 {
        match self {
            Bentuk::Garis(a, b) => jarak_ruas(p, *a, *b),
            Bentuk::Lintasan { titik, tutup } => ruas(titik, *tutup).map(|(a, b)| jarak_ruas(p, a, b)).fold(f64::INFINITY, f64::min),
            Bentuk::Isian(t) => {
                if di_dalam(p, t) {
                    0.0
                } else {
                    ruas(t, true).map(|(a, b)| jarak_ruas(p, a, b)).fold(f64::INFINITY, f64::min)
                }
            }
            Bentuk::Titik(q) => panjang(p, *q),
            Bentuk::Busur { pusat, r, awal, akhir } => {
                let a = (p[1] - pusat[1]).atan2(p[0] - pusat[0]);
                if sudut_dalam(a, *awal, *akhir) {
                    (panjang(p, *pusat) - r).abs()
                } else {
                    panjang(p, titik_busur(*pusat, *r, *awal)).min(panjang(p, titik_busur(*pusat, *r, *akhir)))
                }
            }
            Bentuk::Teks { .. } => {
                let (a, z) = self.kotak();
                let dx = (a[0] - p[0]).max(0.0).max(p[0] - z[0]);
                let dy = (a[1] - p[1]).max(0.0).max(p[1] - z[1]);
                dx.hypot(dy)
            }
        }
    }

    /// Titik terdekat pada bentuk (untuk tangkap "pada garis").
    pub fn titik_terdekat(&self, p: Titik) -> Option<Titik> {
        match self {
            Bentuk::Garis(a, b) => Some(proyeksi_ruas(p, *a, *b)),
            Bentuk::Lintasan { titik, tutup } => ruas(titik, *tutup)
                .map(|(a, b)| proyeksi_ruas(p, a, b))
                .min_by(|x, y| panjang(p, *x).total_cmp(&panjang(p, *y))),
            Bentuk::Busur { pusat, r, awal, akhir } => {
                let a = (p[1] - pusat[1]).atan2(p[0] - pusat[0]);
                if sudut_dalam(a, *awal, *akhir) {
                    Some(titik_busur(*pusat, *r, a))
                } else {
                    let (x, y) = (titik_busur(*pusat, *r, *awal), titik_busur(*pusat, *r, *akhir));
                    Some(if panjang(p, x) < panjang(p, y) { x } else { y })
                }
            }
            _ => None,
        }
    }

    /// Panjang lintasan (keliling busur/lingkaran, jumlah ruas).
    pub fn panjang(&self) -> f64 {
        match self {
            Bentuk::Garis(a, b) => panjang(*a, *b),
            Bentuk::Lintasan { titik, tutup } => ruas(titik, *tutup).map(|(a, b)| panjang(a, b)).sum(),
            Bentuk::Busur { r, awal, akhir, .. } => r * (akhir - awal).min(TAU),
            _ => 0.0,
        }
    }

    /// Luas bila bentuk tertutup.
    pub fn luas(&self) -> Option<f64> {
        match self {
            Bentuk::Lintasan { titik, tutup: true } | Bentuk::Isian(titik) => Some(luas_poligon(titik)),
            Bentuk::Lintasan { titik, tutup: false } if titik.len() > 2 && panjang(titik[0], *titik.last().unwrap()) < 1e-9 => {
                Some(luas_poligon(titik))
            }
            Bentuk::Busur { r, awal, akhir, .. } if akhir - awal >= TAU - 1e-9 => Some(std::f64::consts::PI * r * r),
            _ => None,
        }
    }

    /// true bila titik ada di dalam bentuk tertutup.
    pub fn memuat(&self, p: Titik) -> bool {
        match self {
            Bentuk::Lintasan { titik, .. } | Bentuk::Isian(titik) if self.luas().is_some() => di_dalam(p, titik),
            Bentuk::Busur { pusat, r, .. } if self.luas().is_some() => panjang(p, *pusat) <= *r,
            _ => false,
        }
    }
}

pub fn panjang(a: Titik, b: Titik) -> f64 {
    (b[0] - a[0]).hypot(b[1] - a[1])
}

pub fn titik_busur(pusat: Titik, r: f64, a: f64) -> Titik {
    [pusat[0] + r * a.cos(), pusat[1] + r * a.sin()]
}

/// true bila sudut a berada di busur awal..akhir (berlawanan jarum jam).
pub fn sudut_dalam(a: f64, awal: f64, akhir: f64) -> bool {
    if akhir - awal >= TAU - 1e-12 {
        return true;
    }
    let mut x = a - awal;
    while x < 0.0 {
        x += TAU;
    }
    while x >= TAU {
        x -= TAU;
    }
    x <= akhir - awal + 1e-12
}

pub fn ruas(t: &[Titik], tutup: bool) -> impl Iterator<Item = (Titik, Titik)> + '_ {
    let n = t.len();
    let m = if tutup && n > 2 { n } else { n.saturating_sub(1) };
    (0..m).map(move |i| (t[i], t[(i + 1) % n]))
}

pub fn proyeksi_ruas(p: Titik, a: Titik, b: Titik) -> Titik {
    let (dx, dy) = (b[0] - a[0], b[1] - a[1]);
    let l2 = dx * dx + dy * dy;
    if l2 < 1e-24 {
        return a;
    }
    let t = (((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / l2).clamp(0.0, 1.0);
    [a[0] + t * dx, a[1] + t * dy]
}

pub fn jarak_ruas(p: Titik, a: Titik, b: Titik) -> f64 {
    panjang(p, proyeksi_ruas(p, a, b))
}

/// Titik potong dua ruas garis (termasuk ujungnya), bila ada.
pub fn potong_ruas(a: Titik, b: Titik, c: Titik, d: Titik) -> Option<Titik> {
    let (r, s) = ([b[0] - a[0], b[1] - a[1]], [d[0] - c[0], d[1] - c[1]]);
    let det = r[0] * s[1] - r[1] * s[0];
    if det.abs() < 1e-18 {
        return None; // sejajar
    }
    let (ex, ey) = (c[0] - a[0], c[1] - a[1]);
    let t = (ex * s[1] - ey * s[0]) / det;
    let u = (ex * r[1] - ey * r[0]) / det;
    let e = 1e-9;
    ((-e..=1.0 + e).contains(&t) && (-e..=1.0 + e).contains(&u)).then(|| [a[0] + t * r[0], a[1] + t * r[1]])
}

/// Titik potong ruas a–b dengan lingkaran (pusat c, jari-jari r).
pub fn potong_ruas_lingkaran(a: Titik, b: Titik, c: Titik, r: f64) -> Vec<Titik> {
    let (dx, dy) = (b[0] - a[0], b[1] - a[1]);
    let (fx, fy) = (a[0] - c[0], a[1] - c[1]);
    let (k2, k1, k0) = (dx * dx + dy * dy, 2.0 * (fx * dx + fy * dy), fx * fx + fy * fy - r * r);
    let disk = k1 * k1 - 4.0 * k2 * k0;
    if k2 < 1e-24 || disk < 0.0 {
        return Vec::new();
    }
    let akar = disk.sqrt();
    [(-k1 - akar) / (2.0 * k2), (-k1 + akar) / (2.0 * k2)]
        .into_iter()
        .filter(|t| (-1e-9..=1.0 + 1e-9).contains(t))
        .map(|t| [a[0] + t * dx, a[1] + t * dy])
        .collect()
}

/// Titik potong dua lingkaran.
pub fn potong_lingkaran(c1: Titik, r1: f64, c2: Titik, r2: f64) -> Vec<Titik> {
    let d = panjang(c1, c2);
    if d < 1e-12 || d > r1 + r2 || d < (r1 - r2).abs() {
        return Vec::new();
    }
    let a = (r1 * r1 - r2 * r2 + d * d) / (2.0 * d);
    let h = (r1 * r1 - a * a).max(0.0).sqrt();
    let (ux, uy) = ((c2[0] - c1[0]) / d, (c2[1] - c1[1]) / d);
    let m = [c1[0] + a * ux, c1[1] + a * uy];
    vec![[m[0] - h * uy, m[1] + h * ux], [m[0] + h * uy, m[1] - h * ux]]
}

/// Titik singgung pada lingkaran (pusat c, jari-jari r) dari titik luar p.
pub fn titik_singgung(p: Titik, c: Titik, r: f64) -> Vec<Titik> {
    let d = panjang(p, c);
    if d <= r + 1e-12 {
        return Vec::new();
    }
    let dasar = (p[1] - c[1]).atan2(p[0] - c[0]);
    let beta = (r / d).acos();
    vec![titik_busur(c, r, dasar + beta), titik_busur(c, r, dasar - beta)]
}

/// Kaki tegak lurus dari p ke garis lurus melalui a–b (tidak dibatasi ruas).
pub fn kaki_tegak_lurus(p: Titik, a: Titik, b: Titik) -> Option<(Titik, f64)> {
    let (dx, dy) = (b[0] - a[0], b[1] - a[1]);
    let l2 = dx * dx + dy * dy;
    (l2 > 1e-24).then(|| {
        let t = ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / l2;
        ([a[0] + t * dx, a[1] + t * dy], t)
    })
}

pub fn luas_poligon(t: &[Titik]) -> f64 {
    let n = t.len();
    (0..n).map(|i| t[i][0] * t[(i + 1) % n][1] - t[(i + 1) % n][0] * t[i][1]).sum::<f64>().abs() / 2.0
}

pub fn keliling_poligon(t: &[Titik]) -> f64 {
    ruas(t, true).map(|(a, b)| panjang(a, b)).sum()
}

pub fn di_dalam(p: Titik, t: &[Titik]) -> bool {
    let mut dalam = false;
    let n = t.len();
    for i in 0..n {
        let (a, b) = (t[i], t[(i + n - 1) % n]);
        if (a[1] > p[1]) != (b[1] > p[1]) && p[0] < (b[0] - a[0]) * (p[1] - a[1]) / (b[1] - a[1]) + a[0] {
            dalam = !dalam;
        }
    }
    dalam
}

/// Lingkaran melalui tiga titik: (pusat, jari-jari), atau None bila segaris.
pub fn lingkaran_tiga_titik(a: Titik, b: Titik, c: Titik) -> Option<(Titik, f64)> {
    let d = 2.0 * (a[0] * (b[1] - c[1]) + b[0] * (c[1] - a[1]) + c[0] * (a[1] - b[1]));
    if d.abs() < 1e-12 {
        return None;
    }
    let (a2, b2, c2) = (a[0] * a[0] + a[1] * a[1], b[0] * b[0] + b[1] * b[1], c[0] * c[0] + c[1] * c[1]);
    let x = (a2 * (b[1] - c[1]) + b2 * (c[1] - a[1]) + c2 * (a[1] - b[1])) / d;
    let y = (a2 * (c[0] - b[0]) + b2 * (a[0] - c[0]) + c2 * (b[0] - a[0])) / d;
    Some(([x, y], panjang([x, y], a)))
}

/// Busur tiga titik: (pusat, r, awal, akhir) berlawanan jarum jam dari a ke c melalui b.
pub fn busur_tiga_titik(a: Titik, b: Titik, c: Titik) -> Option<(Titik, f64, f64, f64)> {
    let (p, r) = lingkaran_tiga_titik(a, b, c)?;
    let sudut = |q: Titik| (q[1] - p[1]).atan2(q[0] - p[0]);
    let (sa, sb, sc) = (sudut(a), sudut(b), sudut(c));
    // Bila b tidak di busur a→c berlawanan jarum jam, balik arah (c→a)
    let (awal, akhir) = if sudut_dalam(sb, sa, sa + (sc - sa).rem_euclid(TAU)) { (sa, sc) } else { (sc, sa) };
    let mut akhir = akhir;
    while akhir <= awal {
        akhir += TAU;
    }
    Some((p, r, awal, akhir))
}

/// Batas objek terpilih tanpa pencilan, seperti "Tampilkan Semua" versi C++: pusat kotak di luar
/// persentil 1–99 (dilebarkan 25%) diabaikan. Untuk kurang dari 50 objek, batas biasa.
pub fn batas_utama(kotak: &[(Titik, Titik)], pilih: impl Fn(usize) -> bool) -> Option<(Titik, Titik)> {
    let ok: Vec<&(Titik, Titik)> = kotak.iter().enumerate().filter(|(i, k)| pilih(*i) && k.0[0].is_finite() && k.1[0].is_finite()).map(|(_, k)| k).collect();
    if ok.is_empty() {
        return None;
    }
    let gabung = |it: &mut dyn Iterator<Item = &&(Titik, Titik)>| {
        it.fold(None, |b: Option<(Titik, Titik)>, k| {
            Some(match b {
                None => (k.0, k.1),
                Some((a, z)) => ([a[0].min(k.0[0]), a[1].min(k.0[1])], [z[0].max(k.1[0]), z[1].max(k.1[1])]),
            })
        })
    };
    if ok.len() < 50 {
        return gabung(&mut ok.iter());
    }
    let pusat = |k: &(Titik, Titik)| [(k.0[0] + k.1[0]) / 2.0, (k.0[1] + k.1[1]) / 2.0];
    let persentil = |sumbu: usize, p: f64| {
        let mut v: Vec<f64> = ok.iter().map(|k| pusat(k)[sumbu]).collect();
        let i = (p * (v.len() - 1) as f64) as usize;
        *v.select_nth_unstable_by(i, f64::total_cmp).1
    };
    let (x0, x1, y0, y1) = (persentil(0, 0.01), persentil(0, 0.99), persentil(1, 0.01), persentil(1, 0.99));
    let (mx, my) = ((x1 - x0) * 0.25 + 1e-9, (y1 - y0) * 0.25 + 1e-9);
    gabung(&mut ok.iter().filter(|k| {
        let c = pusat(k);
        c[0] >= x0 - mx && c[0] <= x1 + mx && c[1] >= y0 - my && c[1] <= y1 + my
    }))
}

#[cfg(test)]
mod uji {
    #[test]
    fn potong_dan_singgung() {
        let p = super::potong_ruas([0.0, 0.0], [10.0, 10.0], [0.0, 10.0], [10.0, 0.0]).unwrap();
        assert!((p[0] - 5.0).abs() < 1e-9 && (p[1] - 5.0).abs() < 1e-9);
        assert!(super::potong_ruas([0.0, 0.0], [1.0, 0.0], [0.0, 1.0], [1.0, 1.0]).is_none());
        assert_eq!(super::potong_ruas_lingkaran([-10.0, 0.0], [10.0, 0.0], [0.0, 0.0], 5.0).len(), 2);
        assert_eq!(super::potong_lingkaran([0.0, 0.0], 5.0, [8.0, 0.0], 5.0).len(), 2);
        for t in super::titik_singgung([10.0, 0.0], [0.0, 0.0], 5.0) {
            // jari-jari tegak lurus garis singgung
            let dot = t[0] * (10.0 - t[0]) + t[1] * (0.0 - t[1]);
            assert!(dot.abs() < 1e-9);
        }
        let (k, _) = super::kaki_tegak_lurus([3.0, 4.0], [0.0, 0.0], [10.0, 0.0]).unwrap();
        assert_eq!(k, [3.0, 0.0]);
    }

    use super::*;

    fn dekat(a: Titik, b: Titik) -> bool {
        panjang(a, b) < 1e-9
    }

    #[test]
    fn ubah_dasar() {
        assert!(dekat(Ubah::putar([1.0, 1.0], std::f64::consts::FRAC_PI_2).titik([2.0, 1.0]), [1.0, 2.0]));
        assert!(dekat(Ubah::skala([1.0, 1.0], 2.0).titik([2.0, 1.0]), [3.0, 1.0]));
        let m = Ubah::cermin([0.0, 0.0], [0.0, 1.0]);
        assert!(dekat(m.titik([2.0, 3.0]), [-2.0, 3.0]) && m.cermin_kah());
        let g = Ubah::geser(1.0, 0.0).gabung(&Ubah::skala([0.0, 0.0], 2.0));
        assert!(dekat(g.titik([1.0, 1.0]), [3.0, 2.0]));
    }

    #[test]
    fn busur_dicermin_tetap_di_tempat_yang_benar() {
        // Busur 0..90° dicermin terhadap sumbu Y menjadi 90..180°
        let Bentuk::Busur { awal, akhir, .. } = ubah_busur(&Ubah::cermin([0.0, 0.0], [0.0, 1.0]), [0.0, 0.0], 1.0, 0.0, std::f64::consts::FRAC_PI_2) else { panic!() };
        let t = (awal + akhir) / 2.0;
        assert!((t.cos() + 0.7071).abs() < 1e-3 && (t.sin() - 0.7071).abs() < 1e-3);
    }

    #[test]
    fn luas_dan_dalam() {
        let k = [[0.0, 0.0], [4.0, 0.0], [4.0, 3.0], [0.0, 3.0]];
        assert_eq!(luas_poligon(&k), 12.0);
        assert!(di_dalam([1.0, 1.0], &k) && !di_dalam([5.0, 1.0], &k));
        let (p, r, awal, akhir) = busur_tiga_titik([1.0, 0.0], [0.0, 1.0], [-1.0, 0.0]).unwrap();
        assert!(dekat(p, [0.0, 0.0]) && (r - 1.0).abs() < 1e-9 && (akhir - awal - std::f64::consts::PI).abs() < 1e-9);
    }
}
