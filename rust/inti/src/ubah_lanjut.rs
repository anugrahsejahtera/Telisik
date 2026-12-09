//! Perintah ubah lanjutan (R3): offset, trim, extend, fillet, chamfer, break, join, explode.
//! Semua fungsi murni: menerima geometri, mengembalikan geometri baru. Pencatatan ke
//! riwayat dilakukan pemanggil lewat `Riwayat::terapkan`.

use crate::gambar::{Bentuk, Geo, Titik};
use crate::geometri::{kaki_tegak_lurus, panjang, potong_lingkaran, potong_ruas, potong_ruas_lingkaran, proyeksi_ruas, sudut_dalam, titik_busur};
use crate::sunting::EntitasBaru;
use std::f64::consts::{PI, TAU};

const EPS: f64 = 1e-7;

/// Bagian lintasan: ruas, atau busur berlawanan jarum jam dari sudut `a` ke `z` (`z > a`).
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Bag {
    Ruas(Titik, Titik),
    Busur { c: Titik, r: f64, a: f64, z: f64 },
}

impl Bag {
    fn titik(&self, t: f64) -> Titik {
        match *self {
            Bag::Ruas(p, q) => [p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t],
            Bag::Busur { c, r, a, z } => titik_busur(c, r, a + (z - a) * t),
        }
    }
    /// Parameter 0..1 titik terdekat pada bagian ini.
    fn param(&self, p: Titik) -> f64 {
        match *self {
            Bag::Ruas(a, b) => {
                let (dx, dy) = (b[0] - a[0], b[1] - a[1]);
                let l2 = dx * dx + dy * dy;
                if l2 < 1e-24 {
                    0.0
                } else {
                    (((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / l2).clamp(0.0, 1.0)
                }
            }
            Bag::Busur { c, a, z, .. } => {
                let rentang = z - a;
                let d = ((p[1] - c[1]).atan2(p[0] - c[0]) - a).rem_euclid(TAU);
                if d <= rentang {
                    d / rentang
                } else if d - rentang < TAU - d {
                    1.0
                } else {
                    0.0
                }
            }
        }
    }
    fn sub(&self, t0: f64, t1: f64) -> Bag {
        match *self {
            Bag::Ruas(..) => Bag::Ruas(self.titik(t0), self.titik(t1)),
            Bag::Busur { c, r, a, z } => Bag::Busur { c, r, a: a + (z - a) * t0, z: a + (z - a) * t1 },
        }
    }
    fn memuat_sudut(&self, p: Titik) -> bool {
        match *self {
            Bag::Ruas(..) => true,
            Bag::Busur { c, a, z, .. } => z - a >= TAU - 1e-9 || sudut_dalam((p[1] - c[1]).atan2(p[0] - c[0]), a, z),
        }
    }
    /// Titik potong dengan bagian lain.
    pub fn potong(&self, lain: &Bag) -> Vec<Titik> {
        let hasil = match (*self, *lain) {
            (Bag::Ruas(a, b), Bag::Ruas(c, d)) => potong_ruas(a, b, c, d).into_iter().collect(),
            (Bag::Ruas(a, b), Bag::Busur { c, r, .. }) | (Bag::Busur { c, r, .. }, Bag::Ruas(a, b)) => potong_ruas_lingkaran(a, b, c, r),
            (Bag::Busur { c, r, .. }, Bag::Busur { c: c2, r: r2, .. }) => potong_lingkaran(c, r, c2, r2),
        };
        hasil.into_iter().filter(|p| self.memuat_sudut(*p) && lain.memuat_sudut(*p)).collect()
    }
}

/// Bagian pemotong/batas dari bentuk tampil.
pub fn bag_bentuk(b: &Bentuk, keluar: &mut Vec<Bag>) {
    match b {
        Bentuk::Garis(p, q) => keluar.push(Bag::Ruas(*p, *q)),
        Bentuk::Lintasan { titik, tutup } => keluar.extend(crate::geometri::ruas(titik, *tutup).map(|(p, q)| Bag::Ruas(p, q))),
        Bentuk::Isian(t) => keluar.extend(crate::geometri::ruas(t, true).map(|(p, q)| Bag::Ruas(p, q))),
        Bentuk::Busur { pusat, r, awal, akhir } => keluar.push(Bag::Busur { c: *pusat, r: *r, a: *awal, z: *akhir }),
        Bentuk::Teks { .. } | Bentuk::Titik(_) => {}
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Jenis {
    Garis,
    Polyline,
    Busur,
    Lingkaran,
}

/// Lintasan satu entitas yang bisa dipotong: LINE, LWPOLYLINE lurus, ARC, CIRCLE.
#[derive(Clone, Debug)]
pub struct Jalur {
    pub bag: Vec<Bag>,
    pub tutup: bool,
    pub jenis: Jenis,
}

impl Jalur {
    /// shortcut: polyline bertonjolan (berisi busur) belum bisa dipotong/diperpanjang
    pub fn dari(jenis: &str, geo: &Geo) -> Option<Jalur> {
        match geo {
            Geo::Simpul { v, tutup } if v.len() >= 2 && v.iter().all(|(_, b)| b.abs() < 1e-12) => {
                let t: Vec<Titik> = v.iter().map(|p| p.0).collect();
                let bag = crate::geometri::ruas(&t, *tutup).map(|(p, q)| Bag::Ruas(p, q)).collect();
                Some(Jalur { bag, tutup: *tutup && v.len() > 2, jenis: if jenis == "LINE" { Jenis::Garis } else { Jenis::Polyline } })
            }
            Geo::Lingkaran { pusat, r, awal, akhir } => {
                let penuh = akhir - awal >= TAU - 1e-9;
                Some(Jalur {
                    bag: vec![Bag::Busur { c: *pusat, r: *r, a: *awal, z: if penuh { awal + TAU } else { *akhir } }],
                    tutup: penuh,
                    jenis: if penuh { Jenis::Lingkaran } else { Jenis::Busur },
                })
            }
            _ => None,
        }
    }

    fn n(&self) -> f64 {
        self.bag.len() as f64
    }

    /// Parameter global (indeks bagian + 0..1) titik terdekat.
    pub fn param(&self, p: Titik) -> f64 {
        let mut terbaik = (f64::INFINITY, 0.0);
        for (i, b) in self.bag.iter().enumerate() {
            let t = b.param(p);
            let j = panjang(p, b.titik(t));
            if j < terbaik.0 {
                terbaik = (j, i as f64 + t);
            }
        }
        terbaik.1
    }

    /// Parameter titik potong dengan pemotong, terurut.
    pub fn potong_dengan(&self, pemotong: &[Bag]) -> Vec<f64> {
        let mut s: Vec<f64> = Vec::new();
        for (i, b) in self.bag.iter().enumerate() {
            for p in pemotong {
                for q in b.potong(p) {
                    s.push(i as f64 + b.param(q));
                }
            }
        }
        s.sort_by(f64::total_cmp);
        s.dedup_by(|a, b| (*a - *b).abs() < EPS);
        s
    }

    /// Bagian lintasan dari s0 ke s1 (s1 < s0 pada lintasan tertutup = melewati ujung).
    fn potongan(&self, s0: f64, s1: f64) -> Vec<Bag> {
        if s1 < s0 {
            let mut v = self.potongan(s0, self.n());
            v.extend(self.potongan(0.0, s1));
            return v;
        }
        let mut v = Vec::new();
        for (i, b) in self.bag.iter().enumerate() {
            let (lo, hi) = ((s0 - i as f64).max(0.0), (s1 - i as f64).min(1.0));
            if hi - lo > EPS {
                v.push(b.sub(lo, hi));
            }
        }
        v
    }

    /// Entitas dari sederet bagian jalur ini.
    fn ke_entitas(&self, v: &[Bag]) -> Option<EntitasBaru> {
        match (self.jenis, v.first()?) {
            (Jenis::Garis, Bag::Ruas(p, _)) => match v.last()? {
                Bag::Ruas(_, q) => Some(EntitasBaru::Garis(*p, *q)),
                _ => None,
            },
            (Jenis::Busur | Jenis::Lingkaran, Bag::Busur { c, r, a, .. }) => {
                let rentang: f64 = v.iter().map(|b| if let Bag::Busur { a, z, .. } = b { z - a } else { 0.0 }).sum();
                Some(EntitasBaru::Busur { pusat: *c, r: *r, awal: *a, akhir: a + rentang })
            }
            (Jenis::Polyline, _) => {
                let mut simpul = vec![v[0].titik(0.0)];
                simpul.extend(v.iter().map(|b| b.titik(1.0)));
                Some(EntitasBaru::Polyline { simpul, tutup: false })
            }
            _ => None,
        }
    }

    /// Buang bagian di antara dua titik potong yang mengapit `s_klik`.
    pub fn trim(&self, s_klik: f64, potong: &[f64]) -> Result<Vec<EntitasBaru>, &'static str> {
        let sebelum = potong.iter().copied().rfind(|s| *s < s_klik - EPS);
        let sesudah = potong.iter().copied().find(|s| *s > s_klik + EPS);
        if self.tutup {
            if potong.len() < 2 {
                return Err("Perlu dua titik potong pada bentuk tertutup.");
            }
            let lo = sebelum.unwrap_or(*potong.last().unwrap());
            let hi = sesudah.unwrap_or(potong[0]);
            return Ok(self.ke_entitas(&self.potongan(hi, lo)).into_iter().collect());
        }
        if sebelum.is_none() && sesudah.is_none() {
            return Err("Tidak ada objek pemotong yang memotong bagian ini.");
        }
        let mut hasil = Vec::new();
        if let Some(lo) = sebelum.filter(|s| *s > EPS) {
            hasil.extend(self.ke_entitas(&self.potongan(0.0, lo)));
        }
        if let Some(hi) = sesudah.filter(|s| *s < self.n() - EPS) {
            hasil.extend(self.ke_entitas(&self.potongan(hi, self.n())));
        }
        Ok(hasil)
    }

    /// Buang bagian dari s0 ke s1 (searah lintasan pada bentuk tertutup).
    pub fn putus(&self, s0: f64, s1: f64) -> Vec<EntitasBaru> {
        if self.tutup {
            return self.ke_entitas(&self.potongan(s1, s0)).into_iter().collect();
        }
        let (lo, hi) = (s0.min(s1), s0.max(s1));
        let mut hasil = Vec::new();
        if lo > EPS {
            hasil.extend(self.ke_entitas(&self.potongan(0.0, lo)));
        }
        if hi < self.n() - EPS {
            hasil.extend(self.ke_entitas(&self.potongan(hi, self.n())));
        }
        hasil
    }

    /// Perpanjang ujung terdekat `s_klik` sampai batas terdekat. `jauh` = panjang sinar maksimum.
    pub fn extend(&self, s_klik: f64, batas: &[Bag], jauh: f64) -> Result<Perpanjang, &'static str> {
        if self.tutup {
            return Err("Bentuk tertutup tidak bisa diperpanjang.");
        }
        let awal = s_klik < self.n() / 2.0;
        match self.bag[if awal { 0 } else { self.bag.len() - 1 }] {
            Bag::Ruas(a, b) => {
                let (ujung, pangkal) = if awal { (a, b) } else { (b, a) };
                let l = panjang(ujung, pangkal);
                if l < 1e-12 {
                    return Err("Ruas terlalu pendek.");
                }
                let arah = [(ujung[0] - pangkal[0]) / l, (ujung[1] - pangkal[1]) / l];
                let sinar = Bag::Ruas(ujung, [ujung[0] + arah[0] * jauh, ujung[1] + arah[1] * jauh]);
                let baru = batas
                    .iter()
                    .flat_map(|b| sinar.potong(b))
                    .map(|q| (panjang(ujung, q), q))
                    .filter(|(d, _)| *d > 1e-9 * l.max(1.0))
                    .min_by(|x, y| x.0.total_cmp(&y.0))
                    .ok_or("Tidak ada batas di arah ujung ini.")?
                    .1;
                let mut simpul: Vec<Titik> = vec![self.bag[0].titik(0.0)];
                simpul.extend(self.bag.iter().map(|b| b.titik(1.0)));
                let k = if awal { 0 } else { simpul.len() - 1 };
                simpul[k] = baru;
                Ok(Perpanjang::Simpul(simpul))
            }
            Bag::Busur { c, r, a, z } => {
                let penuh = Bag::Busur { c, r, a: 0.0, z: TAU };
                let mut terbaik: Option<f64> = None;
                for q in batas.iter().flat_map(|b| penuh.potong(b)) {
                    let f = (q[1] - c[1]).atan2(q[0] - c[0]);
                    let d = if awal { (a - f).rem_euclid(TAU) } else { (f - z).rem_euclid(TAU) };
                    if d > 1e-9 && z - a + d < TAU && terbaik.is_none_or(|t| d < t) {
                        terbaik = Some(d);
                    }
                }
                let d = terbaik.ok_or("Tidak ada batas di arah ujung busur ini.")?;
                let (a, z) = if awal { (a - d, z) } else { (a, z + d) };
                Ok(Perpanjang::Ganti(EntitasBaru::Busur { pusat: c, r, awal: a, akhir: z }))
            }
        }
    }

    /// Offset sejauh `d` ke sisi titik `sisi`.
    pub fn offset(&self, d: f64, sisi: Titik) -> Option<EntitasBaru> {
        match (self.jenis, self.bag[0]) {
            (Jenis::Busur | Jenis::Lingkaran, Bag::Busur { c, r, a, z }) => {
                let r2 = if panjang(sisi, c) > r { r + d } else { r - d };
                (r2 > 1e-12).then(|| if self.jenis == Jenis::Lingkaran { EntitasBaru::Lingkaran { pusat: c, r: r2 } } else { EntitasBaru::Busur { pusat: c, r: r2, awal: a, akhir: z } })
            }
            _ => {
                // Sisi dari ruas terdekat ke titik `sisi`; semua ruas digeser ke sisi yang sama
                let i = (self.param(sisi).floor() as usize).min(self.bag.len() - 1);
                let Bag::Ruas(a, b) = self.bag[i] else { return None };
                let tanda = if silang(a, b, sisi) >= 0.0 { 1.0 } else { -1.0 };
                let geser: Vec<(Titik, Titik)> = self
                    .bag
                    .iter()
                    .filter_map(|b| if let Bag::Ruas(p, q) = b { Some(geser_ruas(*p, *q, d * tanda)) } else { None })
                    .collect();
                let n = geser.len();
                let sudut = |k: usize| -> Titik {
                    let (s0, s1) = (geser[(k + n - 1) % n], geser[k]);
                    potong_garis(s0.0, s0.1, s1.0, s1.1).unwrap_or(s1.0)
                };
                let simpul: Vec<Titik> = if self.tutup {
                    (0..n).map(sudut).collect()
                } else {
                    let mut v = vec![geser[0].0];
                    v.extend((1..n).map(sudut));
                    v.push(geser[n - 1].1);
                    v
                };
                Some(match self.jenis {
                    Jenis::Garis => EntitasBaru::Garis(simpul[0], simpul[1]),
                    _ => EntitasBaru::Polyline { simpul, tutup: self.tutup },
                })
            }
        }
    }
}

/// Hasil extend: simpul baru (entitas tetap) atau entitas pengganti (busur).
#[derive(Debug)]
pub enum Perpanjang {
    Simpul(Vec<Titik>),
    Ganti(EntitasBaru),
}

fn silang(a: Titik, b: Titik, p: Titik) -> f64 {
    (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])
}

/// Ruas digeser sejauh `d` ke kiri (d negatif = kanan).
fn geser_ruas(a: Titik, b: Titik, d: f64) -> (Titik, Titik) {
    let l = panjang(a, b).max(1e-300);
    let n = [-(b[1] - a[1]) / l * d, (b[0] - a[0]) / l * d];
    ([a[0] + n[0], a[1] + n[1]], [b[0] + n[0], b[1] + n[1]])
}

/// Titik potong dua garis lurus tak terbatas.
pub fn potong_garis(a: Titik, b: Titik, c: Titik, d: Titik) -> Option<Titik> {
    let (r, s) = ([b[0] - a[0], b[1] - a[1]], [d[0] - c[0], d[1] - c[1]]);
    let det = r[0] * s[1] - r[1] * s[0];
    if det.abs() < 1e-12 * (r[0].hypot(r[1]) * s[0].hypot(s[1])).max(1e-300) {
        return None;
    }
    let t = ((c[0] - a[0]) * s[1] - (c[1] - a[1]) * s[0]) / det;
    Some([a[0] + t * r[0], a[1] + t * r[1]])
}

/// Hasil fillet/chamfer dua garis: simpul baru kedua garis dan sambungannya.
#[derive(Debug)]
pub struct HasilSudut {
    pub garis1: [Titik; 2],
    pub garis2: [Titik; 2],
    pub sambung: Option<EntitasBaru>,
}

/// Fillet (busur jari-jari `nilai`) atau chamfer (potongan sejauh `nilai`) dua garis.
/// `k1`, `k2` = titik klik; bagian garis di sisi klik yang dipertahankan.
pub fn sudut_dua_garis(g1: [Titik; 2], k1: Titik, g2: [Titik; 2], k2: Titik, nilai: f64, chamfer: bool) -> Result<HasilSudut, &'static str> {
    let p = potong_garis(g1[0], g1[1], g2[0], g2[1]).ok_or("Kedua garis sejajar.")?;
    // Ujung yang dipertahankan: yang searah titik klik dilihat dari titik potong
    let tetap = |g: [Titik; 2], k: Titik| -> Option<Titik> {
        let arah = [k[0] - p[0], k[1] - p[1]];
        let skor = |q: Titik| (q[0] - p[0]) * arah[0] + (q[1] - p[1]) * arah[1];
        let q = if skor(g[0]) >= skor(g[1]) { g[0] } else { g[1] };
        (panjang(q, p) > 1e-12).then_some(q)
    };
    let (q1, q2) = (tetap(g1, k1).ok_or("Garis pertama berujung di titik potong.")?, tetap(g2, k2).ok_or("Garis kedua berujung di titik potong.")?);
    if nilai <= 0.0 {
        return Ok(HasilSudut { garis1: [q1, p], garis2: [q2, p], sambung: None });
    }
    let sat = |q: Titik| {
        let l = panjang(q, p);
        [(q[0] - p[0]) / l, (q[1] - p[1]) / l]
    };
    let (u1, u2) = (sat(q1), sat(q2));
    let teta = (u1[0] * u2[0] + u1[1] * u2[1]).clamp(-1.0, 1.0).acos();
    if teta < 1e-9 || (PI - teta) < 1e-9 {
        return Err("Sudut antara garis tidak sah.");
    }
    let jarak = if chamfer { nilai } else { nilai / (teta / 2.0).tan() };
    if jarak > panjang(q1, p) + 1e-9 || jarak > panjang(q2, p) + 1e-9 {
        return Err("Jari-jari/jarak terlalu besar untuk garis ini.");
    }
    let t1 = [p[0] + u1[0] * jarak, p[1] + u1[1] * jarak];
    let t2 = [p[0] + u2[0] * jarak, p[1] + u2[1] * jarak];
    let sambung = if chamfer {
        EntitasBaru::Garis(t1, t2)
    } else {
        let bagi = [u1[0] + u2[0], u1[1] + u2[1]];
        let lb = bagi[0].hypot(bagi[1]);
        let jc = nilai / (teta / 2.0).sin();
        let c = [p[0] + bagi[0] / lb * jc, p[1] + bagi[1] / lb * jc];
        let (a1, a2) = ((t1[1] - c[1]).atan2(t1[0] - c[0]), (t2[1] - c[1]).atan2(t2[0] - c[0]));
        // Busur pendek (< 180°) dari t1 ke t2 atau sebaliknya
        let (awal, akhir) = if (a2 - a1).rem_euclid(TAU) <= PI { (a1, a1 + (a2 - a1).rem_euclid(TAU)) } else { (a2, a2 + (a1 - a2).rem_euclid(TAU)) };
        EntitasBaru::Busur { pusat: c, r: nilai, awal, akhir }
    };
    Ok(HasilSudut { garis1: [q1, t1], garis2: [q2, t2], sambung: Some(sambung) })
}

/// Gabungkan rangkaian garis/polyline lurus yang ujungnya bersambung.
pub fn join(daftar: &[Vec<Titik>], semua_garis: bool) -> Result<EntitasBaru, &'static str> {
    let mut sisa: Vec<Vec<Titik>> = daftar.iter().filter(|v| v.len() >= 2).cloned().collect();
    if sisa.len() < 2 {
        return Err("Pilih minimal dua garis atau polyline.");
    }
    let skala = sisa.iter().flatten().map(|p| p[0].abs().max(p[1].abs())).fold(1.0, f64::max);
    let tol = 1e-6 * skala;
    let mut rantai = sisa.remove(0);
    while !sisa.is_empty() {
        let (awal, akhir) = (rantai[0], *rantai.last().unwrap());
        let Some((i, balik, depan)) = sisa.iter().enumerate().find_map(|(i, v)| {
            let (a, z) = (v[0], *v.last().unwrap());
            if panjang(akhir, a) <= tol {
                Some((i, false, false))
            } else if panjang(akhir, z) <= tol {
                Some((i, true, false))
            } else if panjang(awal, z) <= tol {
                Some((i, false, true))
            } else if panjang(awal, a) <= tol {
                Some((i, true, true))
            } else {
                None
            }
        }) else {
            return Err("Objek yang dipilih tidak bersambung ujung ke ujung.");
        };
        let mut v = sisa.remove(i);
        if balik {
            v.reverse();
        }
        if depan {
            v.pop();
            v.extend(rantai);
            rantai = v;
        } else {
            rantai.extend(v.into_iter().skip(1));
        }
    }
    let tutup = rantai.len() > 3 && panjang(rantai[0], *rantai.last().unwrap()) <= tol;
    if tutup {
        rantai.pop();
    }
    // Garis-garis segaris menjadi satu LINE
    let (a, z) = (rantai[0], *rantai.last().unwrap());
    if semua_garis && !tutup && rantai.iter().all(|p| crate::geometri::jarak_ruas(*p, a, z) <= tol) {
        return Ok(EntitasBaru::Garis(a, z));
    }
    Ok(EntitasBaru::Polyline { simpul: rantai, tutup })
}

/// Busur dari ruas polyline bertonjolan `b` (p → q).
pub fn busur_tonjolan(p: Titik, q: Titik, b: f64) -> EntitasBaru {
    let c = panjang(p, q);
    let m = [(p[0] + q[0]) / 2.0, (p[1] + q[1]) / 2.0];
    let kiri = [-(q[1] - p[1]) / c, (q[0] - p[0]) / c];
    let d = c * (1.0 - b * b) / (4.0 * b);
    let pusat = [m[0] + kiri[0] * d, m[1] + kiri[1] * d];
    let r = c * (1.0 + b * b) / (4.0 * b.abs());
    let sudut = |t: Titik| (t[1] - pusat[1]).atan2(t[0] - pusat[0]);
    let (dari, ke) = if b > 0.0 { (p, q) } else { (q, p) };
    let awal = sudut(dari);
    EntitasBaru::Busur { pusat, r, awal, akhir: awal + (sudut(ke) - awal).rem_euclid(TAU) }
}

/// Uraikan polyline menjadi garis dan busur.
pub fn explode_simpul(v: &[(Titik, f64)], tutup: bool) -> Vec<EntitasBaru> {
    let n = v.len();
    let m = if tutup && n > 2 { n } else { n.saturating_sub(1) };
    (0..m)
        .filter_map(|i| {
            let ((p, b), q) = (v[i], v[(i + 1) % n].0);
            if panjang(p, q) < 1e-12 {
                None
            } else if b.abs() < 1e-12 {
                Some(EntitasBaru::Garis(p, q))
            } else {
                Some(busur_tonjolan(p, q, b))
            }
        })
        .collect()
}

/// Bentuk tampil (isi blok, dimensi) menjadi entitas lepas.
/// shortcut: lengkung di dalam blok sudah berupa titik-titik, jadi menjadi polyline bersegi
pub fn entitas_dari_bentuk(b: &Bentuk) -> Option<EntitasBaru> {
    Some(match b {
        Bentuk::Garis(p, q) => EntitasBaru::Garis(*p, *q),
        Bentuk::Lintasan { titik, tutup } if titik.len() >= 2 => EntitasBaru::Polyline { simpul: titik.clone(), tutup: *tutup },
        Bentuk::Isian(t) if t.len() >= 3 => EntitasBaru::Polyline { simpul: t.clone(), tutup: true },
        Bentuk::Busur { pusat, r, awal, akhir } if akhir - awal >= TAU - 1e-9 => EntitasBaru::Lingkaran { pusat: *pusat, r: *r },
        Bentuk::Busur { pusat, r, awal, akhir } => EntitasBaru::Busur { pusat: *pusat, r: *r, awal: *awal, akhir: *akhir },
        Bentuk::Teks { pos, tinggi, sudut, isi } => EntitasBaru::Teks { pos: *pos, tinggi: *tinggi, sudut: *sudut, isi: isi.clone() },
        _ => return None,
    })
}

/// Stretch: simpul di dalam jendela digeser `g`. `None` bila tidak ada simpul yang kena.
pub fn stretch_simpul(v: &[Titik], lo: Titik, hi: Titik, g: Titik) -> Option<Vec<Titik>> {
    let di = |p: &Titik| p[0] >= lo[0] && p[0] <= hi[0] && p[1] >= lo[1] && p[1] <= hi[1];
    v.iter().any(di).then(|| v.iter().map(|p| if di(p) { [p[0] + g[0], p[1] + g[1]] } else { *p }).collect())
}

/// Titik terdekat pada garis lurus (dipakai untuk memeriksa klik fillet).
pub fn dekat_garis(p: Titik, g: [Titik; 2]) -> Titik {
    kaki_tegak_lurus(p, g[0], g[1]).map(|k| k.0).unwrap_or(proyeksi_ruas(p, g[0], g[1]))
}

#[cfg(test)]
mod uji {
    use super::*;

    fn garis(a: Titik, b: Titik) -> Jalur {
        Jalur::dari("LINE", &Geo::Simpul { v: vec![(a, 0.0), (b, 0.0)], tutup: false }).unwrap()
    }

    #[test]
    fn trim_garis_di_antara_dua_pemotong() {
        let j = garis([0.0, 0.0], [10.0, 0.0]);
        let pemotong = [Bag::Ruas([3.0, -1.0], [3.0, 1.0]), Bag::Ruas([7.0, -1.0], [7.0, 1.0])];
        let s = j.potong_dengan(&pemotong);
        let hasil = j.trim(j.param([5.0, 0.0]), &s).unwrap();
        assert_eq!(hasil.len(), 2);
        let EntitasBaru::Garis(a, b) = hasil[0] else { panic!() };
        assert_eq!((a, b), ([0.0, 0.0], [3.0, 0.0]));
        // Ujung luar: tinggal satu potong
        assert_eq!(j.trim(j.param([9.0, 0.0]), &s).unwrap().len(), 1);
    }

    #[test]
    fn trim_lingkaran_jadi_busur() {
        let j = Jalur::dari("CIRCLE", &Geo::Lingkaran { pusat: [0.0, 0.0], r: 5.0, awal: 0.0, akhir: TAU }).unwrap();
        let s = j.potong_dengan(&[Bag::Ruas([0.0, -10.0], [0.0, 10.0])]);
        assert_eq!(s.len(), 2);
        let hasil = j.trim(j.param([5.0, 0.0]), &s).unwrap();
        let EntitasBaru::Busur { awal, akhir, .. } = hasil[0] else { panic!() };
        assert!((akhir - awal - PI).abs() < 1e-9);
        // Sisa busur di sisi kiri (melewati 180°)
        assert!(sudut_dalam(PI, awal, akhir));
    }

    #[test]
    fn extend_garis_ke_batas() {
        let j = garis([0.0, 0.0], [5.0, 0.0]);
        let Perpanjang::Simpul(v) = j.extend(j.param([4.0, 0.0]), &[Bag::Ruas([8.0, -1.0], [8.0, 1.0])], 1000.0).unwrap() else { panic!() };
        assert_eq!(v, vec![[0.0, 0.0], [8.0, 0.0]]);
    }

    #[test]
    fn offset_persegi_keluar() {
        let v: Vec<(Titik, f64)> = [[0.0, 0.0], [10.0, 0.0], [10.0, 10.0], [0.0, 10.0]].iter().map(|p| (*p, 0.0)).collect();
        let j = Jalur::dari("LWPOLYLINE", &Geo::Simpul { v, tutup: true }).unwrap();
        let Some(EntitasBaru::Polyline { simpul, tutup: true }) = j.offset(1.0, [5.0, -3.0]) else { panic!() };
        assert_eq!(simpul[0], [-1.0, -1.0]);
        assert_eq!(simpul[2], [11.0, 11.0]);
    }

    #[test]
    fn fillet_dan_chamfer() {
        let h = sudut_dua_garis([[0.0, 0.0], [10.0, 0.0]], [5.0, 0.0], [[12.0, 2.0], [12.0, 10.0]], [12.0, 5.0], 0.0, false).unwrap();
        assert_eq!(h.garis1, [[0.0, 0.0], [12.0, 0.0]]);
        assert_eq!(h.garis2, [[12.0, 10.0], [12.0, 0.0]]);
        let h = sudut_dua_garis([[0.0, 0.0], [10.0, 0.0]], [5.0, 0.0], [[10.0, 0.0], [10.0, 10.0]], [10.0, 5.0], 2.0, false).unwrap();
        let Some(EntitasBaru::Busur { pusat, r, .. }) = h.sambung else { panic!() };
        assert!((pusat[0] - 8.0).abs() < 1e-9 && (pusat[1] - 2.0).abs() < 1e-9 && r == 2.0);
        let h = sudut_dua_garis([[0.0, 0.0], [10.0, 0.0]], [5.0, 0.0], [[10.0, 0.0], [10.0, 10.0]], [10.0, 5.0], 2.0, true).unwrap();
        assert!(matches!(h.sambung, Some(EntitasBaru::Garis(..))));
    }

    #[test]
    fn join_garis_bersambung() {
        let e = join(&[vec![[0.0, 0.0], [5.0, 0.0]], vec![[10.0, 0.0], [5.0, 0.0]]], true).unwrap();
        assert!(matches!(e, EntitasBaru::Garis(a, b) if a == [0.0, 0.0] && b == [10.0, 0.0]));
        let e = join(&[vec![[0.0, 0.0], [5.0, 0.0]], vec![[5.0, 0.0], [5.0, 5.0]], vec![[5.0, 5.0], [0.0, 0.0]]], true).unwrap();
        assert!(matches!(e, EntitasBaru::Polyline { tutup: true, ref simpul } if simpul.len() == 3));
        assert!(join(&[vec![[0.0, 0.0], [1.0, 0.0]], vec![[5.0, 5.0], [6.0, 6.0]]], true).is_err());
    }

    #[test]
    fn tonjolan_setengah_lingkaran() {
        let EntitasBaru::Busur { pusat, r, awal, akhir } = busur_tonjolan([0.0, 0.0], [2.0, 0.0], 1.0) else { panic!() };
        assert!((pusat[0] - 1.0).abs() < 1e-9 && pusat[1].abs() < 1e-9 && (r - 1.0).abs() < 1e-9);
        assert!((akhir - awal - PI).abs() < 1e-9);
    }
}
