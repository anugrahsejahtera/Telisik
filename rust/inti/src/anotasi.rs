//! Dimensi (linear, aligned, sudut, jari-jari, diameter) dan leader: geometri bloknya
//! dihitung di sini, sesuai nilai gaya dimensi di kepala berkas ($DIMTXT, $DIMASZ, ...).

use crate::gambar::Titik;
use crate::sunting::EntitasBaru;
use std::f64::consts::{PI, TAU};

/// Ukuran gaya dimensi, sudah dikali $DIMSCALE.
#[derive(Clone, Debug)]
pub struct GayaDimensi {
    pub nama: String,
    pub teks: f64,
    pub panah: f64,
    pub ofset: f64,
    pub lebih: f64,
    pub celah: f64,
    pub desimal: usize,
}

impl Default for GayaDimensi {
    fn default() -> Self {
        GayaDimensi { nama: "STANDARD".into(), teks: 0.18, panah: 0.18, ofset: 0.0625, lebih: 0.18, celah: 0.09, desimal: 4 }
    }
}

impl GayaDimensi {
    pub fn angka(&self, v: f64) -> String {
        format!("{:.*}", self.desimal, v)
    }
}

/// Jenis DIMENSION (kode 70 tanpa bit tambahan).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum JenisDimensi {
    Linear = 0,
    Aligned = 1,
    Diameter = 3,
    JariJari = 4,
    Sudut = 5,
}

/// Objek dimensi: titik definisi DXF dan isi blok tampilnya.
#[derive(Clone, Debug)]
pub struct Dimensi {
    pub jenis: JenisDimensi,
    /// Kode 10 (titik definisi), 11 (tengah teks), 13, 14, 15.
    pub p10: Titik,
    pub p11: Titik,
    pub p13: Titik,
    pub p14: Titik,
    pub p15: Titik,
    /// Sudut garis ukur (radian), hanya untuk Linear.
    pub sudut: f64,
    pub gaya: String,
    /// Isi blok anonim *D (koordinat dunia).
    pub isi: Vec<EntitasBaru>,
}

fn tambah(a: Titik, b: Titik) -> Titik {
    [a[0] + b[0], a[1] + b[1]]
}
fn kurang(a: Titik, b: Titik) -> Titik {
    [a[0] - b[0], a[1] - b[1]]
}
fn kali(a: Titik, k: f64) -> Titik {
    [a[0] * k, a[1] * k]
}
fn titik_kali(a: Titik, b: Titik) -> f64 {
    a[0] * b[0] + a[1] * b[1]
}
fn satuan(a: Titik) -> Titik {
    let l = a[0].hypot(a[1]);
    if l < 1e-300 {
        [1.0, 0.0]
    } else {
        [a[0] / l, a[1] / l]
    }
}

/// Panah tertutup terisi dengan ujung di `ujung`, menunjuk ke arah `arah`.
pub fn panah(ujung: Titik, arah: Titik, ukuran: f64) -> EntitasBaru {
    let u = satuan(arah);
    let n = [-u[1], u[0]];
    let pangkal = kurang(ujung, kali(u, ukuran));
    let lebar = ukuran / 6.0;
    // Urutan SOLID 1-2-3-4 dengan sudut 3 = 4 (segitiga)
    EntitasBaru::Isian(vec![ujung, tambah(pangkal, kali(n, lebar)), kurang(pangkal, kali(n, lebar))])
}

/// Sudut teks agar tetap terbaca (tidak terbalik).
fn sudut_baca(a: f64) -> f64 {
    let a = a.rem_euclid(TAU);
    if a > PI / 2.0 + 1e-9 && a <= 3.0 * PI / 2.0 + 1e-9 {
        a - PI
    } else {
        a
    }
}

/// Teks di atas garis ukur p→q, rata tengah.
fn teks_atas(p: Titik, q: Titik, isi: String, g: &GayaDimensi) -> (EntitasBaru, Titik) {
    let a = sudut_baca((q[1] - p[1]).atan2(q[0] - p[0]));
    let n = [-a.sin(), a.cos()];
    let tengah = tambah(kali(tambah(p, q), 0.5), kali(n, g.celah + g.teks / 2.0));
    (EntitasBaru::TeksTengah { tengah, tinggi: g.teks, sudut: a, isi }, tengah)
}

/// Garis ukur dari d1 ke d2 dengan panah di kedua ujung (di luar bila terlalu sempit).
fn garis_ukur(d1: Titik, d2: Titik, g: &GayaDimensi, isi: &mut Vec<EntitasBaru>) {
    let u = satuan(kurang(d2, d1));
    let l = titik_kali(kurang(d2, d1), u);
    if l > 2.5 * g.panah {
        isi.push(EntitasBaru::Garis(d1, d2));
        isi.push(panah(d1, kali(u, -1.0), g.panah));
        isi.push(panah(d2, u, g.panah));
    } else {
        isi.push(EntitasBaru::Garis(kurang(d1, kali(u, 2.0 * g.panah)), tambah(d2, kali(u, 2.0 * g.panah))));
        isi.push(panah(d1, u, g.panah));
        isi.push(panah(d2, kali(u, -1.0), g.panah));
    }
}

/// Garis bantu dari titik asal ke garis ukur.
fn garis_bantu(asal: Titik, di_garis: Titik, g: &GayaDimensi, isi: &mut Vec<EntitasBaru>) {
    let v = kurang(di_garis, asal);
    if v[0].hypot(v[1]) < g.ofset + 1e-9 {
        return;
    }
    let u = satuan(v);
    isi.push(EntitasBaru::Garis(tambah(asal, kali(u, g.ofset)), tambah(di_garis, kali(u, g.lebih))));
}

/// Dimensi linear (sudut tetap) atau aligned (sudut = arah p1→p2) dengan garis ukur melalui `letak`.
pub fn linear(p1: Titik, p2: Titik, letak: Titik, sudut: Option<f64>, g: &GayaDimensi) -> Option<Dimensi> {
    let a = sudut.unwrap_or_else(|| (p2[1] - p1[1]).atan2(p2[0] - p1[0]));
    let u = [a.cos(), a.sin()];
    let n = [-u[1], u[0]];
    let d1 = tambah(p1, kali(n, titik_kali(kurang(letak, p1), n)));
    let d2 = tambah(p2, kali(n, titik_kali(kurang(letak, p2), n)));
    let nilai = titik_kali(kurang(p2, p1), u).abs();
    if nilai < 1e-12 {
        return None;
    }
    let mut isi = Vec::new();
    garis_bantu(p1, d1, g, &mut isi);
    garis_bantu(p2, d2, g, &mut isi);
    garis_ukur(d1, d2, g, &mut isi);
    let (teks, tengah) = teks_atas(d1, d2, g.angka(nilai), g);
    isi.push(teks);
    Some(Dimensi {
        jenis: if sudut.is_some() { JenisDimensi::Linear } else { JenisDimensi::Aligned },
        p10: d2,
        p11: tengah,
        p13: p1,
        p14: p2,
        p15: [0.0, 0.0],
        sudut: a,
        gaya: g.nama.clone(),
        isi,
    })
}

/// Dimensi jari-jari: garis dari pusat ke titik di lingkaran ke arah `arah`.
pub fn jari_jari(pusat: Titik, r: f64, arah: Titik, g: &GayaDimensi) -> Option<Dimensi> {
    if r <= 0.0 {
        return None;
    }
    let u = satuan(kurang(arah, pusat));
    let q = tambah(pusat, kali(u, r));
    let isi_teks = format!("R{}", g.angka(r));
    let mut isi = vec![EntitasBaru::Garis(pusat, q), panah(q, u, g.panah)];
    let (teks, tengah) = teks_atas(pusat, q, isi_teks, g);
    isi.push(teks);
    Some(Dimensi { jenis: JenisDimensi::JariJari, p10: pusat, p11: tengah, p13: [0.0; 2], p14: [0.0; 2], p15: q, sudut: 0.0, gaya: g.nama.clone(), isi })
}

/// Dimensi diameter: tali busur melalui pusat ke arah `arah`.
pub fn diameter(pusat: Titik, r: f64, arah: Titik, g: &GayaDimensi) -> Option<Dimensi> {
    if r <= 0.0 {
        return None;
    }
    let u = satuan(kurang(arah, pusat));
    let (q1, q2) = (tambah(pusat, kali(u, r)), kurang(pusat, kali(u, r)));
    let mut isi = vec![EntitasBaru::Garis(q2, q1), panah(q1, u, g.panah), panah(q2, kali(u, -1.0), g.panah)];
    let (teks, tengah) = teks_atas(q2, q1, format!("%%c{}", g.angka(2.0 * r)), g);
    isi.push(teks);
    Some(Dimensi { jenis: JenisDimensi::Diameter, p10: q2, p11: tengah, p13: [0.0; 2], p14: [0.0; 2], p15: q1, sudut: 0.0, gaya: g.nama.clone(), isi })
}

/// Dimensi sudut tiga titik: puncak `v`, titik di kaki pertama `p1` dan kedua `p2`;
/// busur ukur melalui `letak`, di sisi tempat `letak` berada.
pub fn sudut(v: Titik, p1: Titik, p2: Titik, letak: Titik, g: &GayaDimensi) -> Option<Dimensi> {
    let r = (letak[0] - v[0]).hypot(letak[1] - v[1]);
    let (a1, a2) = ((p1[1] - v[1]).atan2(p1[0] - v[0]), (p2[1] - v[1]).atan2(p2[0] - v[0]));
    let al = (letak[1] - v[1]).atan2(letak[0] - v[0]);
    if r < 1e-12 {
        return None;
    }
    let sapu = |a: f64, b: f64| (b - a).rem_euclid(TAU);
    let (awal, akhir) = if sapu(a1, al) <= sapu(a1, a2) { (a1, a1 + sapu(a1, a2)) } else { (a2, a2 + sapu(a2, a1)) };
    let besar = akhir - awal;
    if besar < 1e-9 {
        return None;
    }
    let titik = |a: f64| [v[0] + r * a.cos(), v[1] + r * a.sin()];
    let (e1, e2) = (titik(awal), titik(akhir));
    let mut isi = Vec::new();
    let pasangan = if awal == a1 { [(p1, e1), (p2, e2)] } else { [(p1, e2), (p2, e1)] };
    for (p, e) in pasangan {
        // Garis bantu hanya bila busur di luar panjang kaki
        if (p[0] - v[0]).hypot(p[1] - v[1]) + g.ofset < r {
            garis_bantu(p, e, g, &mut isi);
        }
    }
    isi.push(EntitasBaru::Busur { pusat: v, r, awal, akhir });
    isi.push(panah(e1, [awal.sin(), -awal.cos()], g.panah));
    isi.push(panah(e2, [-akhir.sin(), akhir.cos()], g.panah));
    let tengah_a = (awal + akhir) / 2.0;
    let tengah = [v[0] + (r + g.celah + g.teks / 2.0) * tengah_a.cos(), v[1] + (r + g.celah + g.teks / 2.0) * tengah_a.sin()];
    let derajat = besar.to_degrees();
    let isi_teks = format!("{}%%d", if (derajat - derajat.round()).abs() < 1e-9 { format!("{}", derajat.round()) } else { format!("{:.2}", derajat) });
    isi.push(EntitasBaru::TeksTengah { tengah, tinggi: g.teks, sudut: sudut_baca(tengah_a - PI / 2.0), isi: isi_teks });
    Some(Dimensi { jenis: JenisDimensi::Sudut, p10: letak, p11: tengah, p13: p1, p14: p2, p15: v, sudut: 0.0, gaya: g.nama.clone(), isi })
}

#[cfg(test)]
mod uji {
    use super::*;

    #[test]
    fn dimensi_dasar() {
        let g = GayaDimensi { desimal: 0, ..Default::default() };
        let d = linear([0.0, 0.0], [100.0, 20.0], [50.0, -30.0], Some(0.0), &g).unwrap();
        assert_eq!(d.jenis, JenisDimensi::Linear);
        assert_eq!(d.p10, [100.0, -30.0]);
        assert!(d.isi.iter().any(|e| matches!(e, EntitasBaru::TeksTengah { isi, .. } if isi == "100")));
        let a = linear([0.0, 0.0], [30.0, 40.0], [0.0, 10.0], None, &g).unwrap();
        assert!(a.isi.iter().any(|e| matches!(e, EntitasBaru::TeksTengah { isi, .. } if isi == "50")));
        let s = sudut([0.0, 0.0], [10.0, 0.0], [0.0, 10.0], [5.0, 5.0], &g).unwrap();
        assert!(s.isi.iter().any(|e| matches!(e, EntitasBaru::TeksTengah { isi, .. } if isi == "90%%d")));
        // Letak di sisi lain: sudut pelurus 270°
        let s2 = sudut([0.0, 0.0], [10.0, 0.0], [0.0, 10.0], [-5.0, -5.0], &g).unwrap();
        assert!(s2.isi.iter().any(|e| matches!(e, EntitasBaru::TeksTengah { isi, .. } if isi == "270%%d")));
        let dd = diameter([0.0, 0.0], 5.0, [1.0, 0.0], &g).unwrap();
        assert!(dd.isi.iter().any(|e| matches!(e, EntitasBaru::TeksTengah { isi, .. } if isi == "%%c10")));
    }
}
