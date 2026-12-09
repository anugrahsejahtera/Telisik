//! Arsir (HATCH): pola bawaan, garis pola yang dipotong batas, isian padat, dan pembacaan
//! HATCH dari teks DXF (crate `dxf` tidak mengenal HATCH).

use crate::gambar::{Bentuk, Titik};
use crate::geometri::{ruas, titik_busur};
use std::f64::consts::TAU;

/// Satu keluarga garis pola: sudut (derajat), titik dasar, geseran antar garis, putus-putus.
#[derive(Clone, Debug, PartialEq)]
pub struct GarisPola {
    pub sudut: f64,
    pub dasar: Titik,
    /// Geseran ke garis berikutnya, dalam koordinat dunia (sudah diputar seperti di DXF).
    pub geser: Titik,
    pub putus: Vec<f64>,
}

/// Nama pola bawaan yang bisa dipilih.
pub const POLA: [&str; 5] = ["SOLID", "ANSI31", "ANSI32", "ANSI37", "NET"];

/// Definisi pola (acad.pat) pada skala 1 dan sudut 0, dengan geseran sudah diputar.
pub fn pola_bawaan(nama: &str) -> Option<Vec<GarisPola>> {
    // (sudut, dasar x, dasar y, geser lokal x, geser lokal y)
    let def: &[(f64, f64, f64, f64, f64)] = match nama.to_uppercase().as_str() {
        "SOLID" => &[],
        "ANSI31" => &[(45.0, 0.0, 0.0, 0.0, 3.175)],
        "ANSI32" => &[(45.0, 0.0, 0.0, 0.0, 9.525), (45.0, 4.49013, 0.0, 0.0, 9.525)],
        "ANSI37" => &[(45.0, 0.0, 0.0, 0.0, 3.175), (135.0, 0.0, 0.0, 0.0, 3.175)],
        "NET" => &[(0.0, 0.0, 0.0, 0.0, 3.175), (90.0, 0.0, 0.0, 0.0, 3.175)],
        _ => return None,
    };
    Some(
        def.iter()
            .map(|&(a, bx, by, gx, gy)| {
                let (s, c) = a.to_radians().sin_cos();
                GarisPola { sudut: a, dasar: [bx, by], geser: [gx * c - gy * s, gx * s + gy * c], putus: Vec::new() }
            })
            .collect(),
    )
}

/// Pola diskala dan diputar (seperti HATCH dengan kode 41 dan 52).
pub fn pola_diatur(pola: &[GarisPola], skala: f64, sudut: f64) -> Vec<GarisPola> {
    let (s, c) = sudut.sin_cos();
    let putar = |v: Titik| [(v[0] * c - v[1] * s) * skala, (v[0] * s + v[1] * c) * skala];
    pola.iter()
        .map(|g| GarisPola {
            sudut: g.sudut + sudut.to_degrees(),
            dasar: putar(g.dasar),
            geser: putar(g.geser),
            putus: g.putus.iter().map(|d| d * skala).collect(),
        })
        .collect()
}

const BATAS_GARIS: usize = 20_000;

/// Bentuk tampil arsir: isian padat bila `pola` kosong, atau garis pola dalam batas (genap-ganjil).
pub fn bentuk(batas: &[Vec<Titik>], pola: &[GarisPola], padat: bool) -> Vec<Bentuk> {
    let tepi: Vec<(Titik, Titik)> = batas.iter().filter(|l| l.len() >= 3).flat_map(|l| ruas(l, true)).collect();
    if tepi.is_empty() {
        return Vec::new();
    }
    if padat {
        return isian(&tepi).into_iter().map(Bentuk::Isian).collect();
    }
    let (mut a, mut z) = ([f64::MAX; 2], [f64::MIN; 2]);
    for (p, _) in &tepi {
        a = [a[0].min(p[0]), a[1].min(p[1])];
        z = [z[0].max(p[0]), z[1].max(p[1])];
    }
    let pojok = [a, [z[0], a[1]], z, [a[0], z[1]]];
    let mut keluar = Vec::new();
    for g in pola {
        let (s, c) = g.sudut.to_radians().sin_cos();
        let (u, n) = ([c, s], [-s, c]);
        let jarak = g.geser[0] * n[0] + g.geser[1] * n[1];
        if jarak.abs() < 1e-12 {
            continue;
        }
        // Rentang indeks garis yang menyentuh kotak batas
        let proj: Vec<f64> = pojok.iter().map(|p| ((p[0] - g.dasar[0]) * n[0] + (p[1] - g.dasar[1]) * n[1]) / jarak).collect();
        let k0 = proj.iter().cloned().fold(f64::MAX, f64::min).floor() as i64;
        let k1 = proj.iter().cloned().fold(f64::MIN, f64::max).ceil() as i64;
        if (k1 - k0) as usize > BATAS_GARIS {
            // shortcut: pola terlalu rapat untuk ukuran batasnya; hanya batas yang tampil
            continue;
        }
        for k in k0..=k1 {
            let o = [g.dasar[0] + g.geser[0] * k as f64, g.dasar[1] + g.geser[1] * k as f64];
            let mut t: Vec<f64> = Vec::new();
            for &(p, q) in &tepi {
                let (dp, dq) = ((p[0] - o[0]) * n[0] + (p[1] - o[1]) * n[1], (q[0] - o[0]) * n[0] + (q[1] - o[1]) * n[1]);
                if (dp > 0.0) == (dq > 0.0) {
                    continue;
                }
                let x = [p[0] + (q[0] - p[0]) * dp / (dp - dq), p[1] + (q[1] - p[1]) * dp / (dp - dq)];
                t.push((x[0] - o[0]) * u[0] + (x[1] - o[1]) * u[1]);
            }
            t.sort_by(f64::total_cmp);
            for p in t.as_chunks::<2>().0 {
                let titik = |s: f64| [o[0] + u[0] * s, o[1] + u[1] * s];
                // shortcut: garis pola putus-putus digambar utuh
                keluar.push(Bentuk::Garis(titik(p[0]), titik(p[1])));
            }
        }
    }
    keluar
}

/// Isian genap-ganjil sebagai trapesium (cembung) per lapis y.
fn isian(tepi: &[(Titik, Titik)]) -> Vec<Vec<Titik>> {
    let mut ys: Vec<f64> = tepi.iter().flat_map(|(p, q)| [p[1], q[1]]).collect();
    ys.sort_by(f64::total_cmp);
    ys.dedup_by(|a, b| (*a - *b).abs() < 1e-12);
    let mut keluar = Vec::new();
    for w in ys.windows(2) {
        let (y0, y1) = (w[0], w[1]);
        let ym = (y0 + y1) / 2.0;
        let x_di = |p: Titik, q: Titik, y: f64| p[0] + (q[0] - p[0]) * (y - p[1]) / (q[1] - p[1]);
        let mut potong: Vec<(f64, f64, f64)> = tepi
            .iter()
            .filter(|(p, q)| (p[1].min(q[1]) <= y0 + 1e-12) && (p[1].max(q[1]) >= y1 - 1e-12) && (p[1] - q[1]).abs() > 1e-12)
            .map(|&(p, q)| (x_di(p, q, ym), x_di(p, q, y0), x_di(p, q, y1)))
            .collect();
        potong.sort_by(|a, b| a.0.total_cmp(&b.0));
        for pas in potong.as_chunks::<2>().0 {
            let (a, b) = (pas[0], pas[1]);
            keluar.push(vec![[a.1, y0], [b.1, y0], [b.2, y1], [a.2, y1]]);
        }
    }
    keluar
}

/// HATCH yang dibaca dari teks DXF.
#[derive(Clone, Debug)]
pub struct HatchBerkas {
    pub handle: u64,
    pub lapisan: String,
    pub warna: Option<i32>,
    pub kertas: bool,
    pub padat: bool,
    pub batas: Vec<Vec<Titik>>,
    pub pola: Vec<GarisPola>,
    /// Urutan blok entitas di bagian ENTITIES (sama dengan hitungan `tambal`).
    pub urutan: usize,
}

/// Membaca semua HATCH tingkat atas di bagian ENTITIES dari pasangan kode/nilai.
pub fn baca_hatch(pasangan: &[(i32, &str)]) -> Vec<HatchBerkas> {
    let mut keluar = Vec::new();
    let Some(mulai) = (0..pasangan.len().saturating_sub(1)).find(|&i| pasangan[i] == (0, "SECTION") && pasangan[i + 1].0 == 2 && pasangan[i + 1].1.eq_ignore_ascii_case("ENTITIES")) else {
        return keluar;
    };
    let mut urutan = 0usize;
    let mut i = mulai + 2;
    while i < pasangan.len() {
        let (k, v) = pasangan[i];
        if k != 0 {
            i += 1;
            continue;
        }
        if v.eq_ignore_ascii_case("ENDSEC") {
            break;
        }
        let mut j = i + 1;
        while j < pasangan.len() && pasangan[j].0 != 0 {
            j += 1;
        }
        if matches!(v.to_uppercase().as_str(), "VERTEX" | "SEQEND" | "ATTRIB") {
            i = j;
            continue;
        }
        if v.eq_ignore_ascii_case("HATCH") {
            if let Some(h) = urai_hatch(&pasangan[i + 1..j], urutan) {
                keluar.push(h);
            }
        }
        urutan += 1;
        i = j;
    }
    keluar
}

fn urai_hatch(p: &[(i32, &str)], urutan: usize) -> Option<HatchBerkas> {
    let f = |s: &str| s.trim().parse::<f64>().unwrap_or(0.0);
    let n = |s: &str| s.trim().parse::<i64>().unwrap_or(0);
    let mut h = HatchBerkas { handle: 0, lapisan: "0".into(), warna: None, kertas: false, padat: false, batas: Vec::new(), pola: Vec::new(), urutan };
    let mut i = 0;
    // Kepala sampai kode 91 (jumlah jalur batas)
    while i < p.len() && p[i].0 != 91 {
        match p[i].0 {
            5 => h.handle = u64::from_str_radix(p[i].1.trim(), 16).unwrap_or(0),
            8 => h.lapisan = p[i].1.trim().to_string(),
            62 => h.warna = Some(n(p[i].1) as i32),
            67 => h.kertas = n(p[i].1) == 1,
            70 => h.padat = n(p[i].1) == 1,
            _ => {}
        }
        i += 1;
    }
    let jalur = n(p.get(i)?.1);
    i += 1;
    let ambil = |i: &mut usize, kode: i32| -> Option<f64> {
        while *i < p.len() && p[*i].0 != kode {
            *i += 1;
        }
        let v = f(p.get(*i)?.1);
        *i += 1;
        Some(v)
    };
    for _ in 0..jalur {
        let jenis = n(p[ambil_indeks(p, &mut i, 92)?].1);
        let mut l: Vec<Titik> = Vec::new();
        if jenis & 2 != 0 {
            let bulge = ambil(&mut i, 72)? != 0.0;
            let _tutup = ambil(&mut i, 73)?;
            let jml = ambil(&mut i, 93)? as usize;
            let mut v: Vec<(Titik, f64)> = Vec::with_capacity(jml);
            for _ in 0..jml {
                let x = ambil(&mut i, 10)?;
                let y = ambil(&mut i, 20)?;
                let b = if bulge && p.get(i).is_some_and(|q| q.0 == 42) { ambil(&mut i, 42)? } else { 0.0 };
                v.push(([x, y], b));
            }
            if let Bentuk::Lintasan { titik, .. } = crate::gambar::lintasan_bulge(&crate::geometri::Ubah::SATUAN, &v, true) {
                l = titik;
            }
        } else {
            let tepi = ambil(&mut i, 93)? as usize;
            for _ in 0..tepi {
                match ambil(&mut i, 72)? as i64 {
                    1 => {
                        let a = [ambil(&mut i, 10)?, ambil(&mut i, 20)?];
                        let b = [ambil(&mut i, 11)?, ambil(&mut i, 21)?];
                        l.push(a);
                        l.push(b);
                    }
                    2 => {
                        let c = [ambil(&mut i, 10)?, ambil(&mut i, 20)?];
                        let r = ambil(&mut i, 40)?;
                        let (a0, a1) = (ambil(&mut i, 50)?.to_radians(), ambil(&mut i, 51)?.to_radians());
                        let ccw = ambil(&mut i, 73)? != 0.0;
                        let (a0, a1) = if ccw { (a0, a1) } else { (-a0, -a1) };
                        let mut sapu = a1 - a0;
                        if ccw && sapu <= 0.0 {
                            sapu += TAU;
                        } else if !ccw && sapu >= 0.0 {
                            sapu -= TAU;
                        }
                        let m = ((sapu.abs() / TAU) * 72.0).ceil().max(2.0) as usize;
                        l.extend((0..=m).map(|k| titik_busur(c, r, a0 + sapu * k as f64 / m as f64)));
                    }
                    3 => {
                        let c = [ambil(&mut i, 10)?, ambil(&mut i, 20)?];
                        let mayor = [ambil(&mut i, 11)?, ambil(&mut i, 21)?];
                        let rasio = ambil(&mut i, 40)?;
                        let (a0, a1) = (ambil(&mut i, 50)?.to_radians(), ambil(&mut i, 51)?.to_radians());
                        let ccw = ambil(&mut i, 73)? != 0.0;
                        let mut sapu = a1 - a0;
                        if sapu <= 0.0 {
                            sapu += TAU;
                        }
                        let minor = [-mayor[1] * rasio, mayor[0] * rasio];
                        let m = 72;
                        let titik = (0..=m).map(|k| {
                            let t = a0 + sapu * k as f64 / m as f64;
                            [c[0] + mayor[0] * t.cos() + minor[0] * t.sin(), c[1] + mayor[1] * t.cos() + minor[1] * t.sin()]
                        });
                        if ccw {
                            l.extend(titik);
                        } else {
                            let mut t: Vec<Titik> = titik.collect();
                            t.reverse();
                            l.extend(t);
                        }
                    }
                    _ => {
                        // shortcut: tepi spline dihampiri titik kendalinya
                        let derajat = ambil(&mut i, 94)?;
                        let _ = derajat;
                        let simpul = ambil(&mut i, 95)? as usize;
                        let kendali = ambil(&mut i, 96)? as usize;
                        for _ in 0..simpul {
                            ambil(&mut i, 40)?;
                        }
                        for _ in 0..kendali {
                            l.push([ambil(&mut i, 10)?, ambil(&mut i, 20)?]);
                        }
                    }
                }
            }
        }
        l.dedup_by(|a, b| (a[0] - b[0]).abs() < 1e-12 && (a[1] - b[1]).abs() < 1e-12);
        h.batas.push(l);
        // Lewati rujukan objek sumber batas
        if let Some(sumber) = p.get(i).filter(|q| q.0 == 97).map(|q| n(q.1)) {
            i += 1 + sumber.max(0) as usize;
        }
    }
    // Garis pola
    if !h.padat {
        while i < p.len() && p[i].0 != 78 {
            i += 1;
        }
        let jml = p.get(i).map(|q| n(q.1)).unwrap_or(0);
        i += 1;
        for _ in 0..jml {
            let sudut = ambil(&mut i, 53)?;
            let dasar = [ambil(&mut i, 43)?, ambil(&mut i, 44)?];
            let geser = [ambil(&mut i, 45)?, ambil(&mut i, 46)?];
            let putus_n = ambil(&mut i, 79)? as usize;
            let mut putus = Vec::with_capacity(putus_n);
            for _ in 0..putus_n {
                putus.push(ambil(&mut i, 49)?);
            }
            h.pola.push(GarisPola { sudut, dasar, geser, putus });
        }
    }
    Some(h)
}

fn ambil_indeks(p: &[(i32, &str)], i: &mut usize, kode: i32) -> Option<usize> {
    while *i < p.len() && p[*i].0 != kode {
        *i += 1;
    }
    let k = *i;
    *i += 1;
    (k < p.len()).then_some(k)
}

/// Pasangan kode/nilai dari teks DXF ASCII.
pub fn pasangan_dxf(teks: &str) -> Vec<(i32, &str)> {
    let mut baris = teks.lines();
    let mut keluar = Vec::new();
    while let (Some(k), Some(v)) = (baris.next(), baris.next()) {
        let Ok(k) = k.trim().parse::<i32>() else { break };
        keluar.push((k, v.trim_end_matches('\r')));
    }
    keluar
}

#[cfg(test)]
mod uji {
    use super::*;

    #[test]
    fn arsir_persegi() {
        let kotak = vec![vec![[0.0, 0.0], [10.0, 0.0], [10.0, 10.0], [0.0, 10.0]]];
        let padat = bentuk(&kotak, &[], true);
        let luas: f64 = padat
            .iter()
            .map(|b| if let Bentuk::Isian(t) = b { crate::geometri::luas_poligon(t).abs() } else { 0.0 })
            .sum();
        assert!((luas - 100.0).abs() < 1e-9);
        // Lubang di tengah dikurangi (genap-ganjil)
        let lubang = vec![kotak[0].clone(), vec![[4.0, 4.0], [6.0, 4.0], [6.0, 6.0], [4.0, 6.0]]];
        let luas2: f64 = bentuk(&lubang, &[], true)
            .iter()
            .map(|b| if let Bentuk::Isian(t) = b { crate::geometri::luas_poligon(t).abs() } else { 0.0 })
            .sum();
        assert!((luas2 - 96.0).abs() < 1e-9);
        // ANSI31 skala 1: garis 45° berjarak 3.175 memotong persegi 10×10
        let garis = bentuk(&kotak, &pola_bawaan("ANSI31").unwrap(), false);
        assert!(garis.len() >= 5 && garis.len() <= 7, "{}", garis.len());
        for b in &garis {
            let Bentuk::Garis(p, q) = b else { panic!() };
            assert!((q[1] - p[1] - (q[0] - p[0])).abs() < 1e-9);
        }
    }

    #[test]
    fn baca_hatch_teks() {
        let t = "  0\nSECTION\n  2\nENTITIES\n  0\nLINE\n  8\n0\n  0\nHATCH\n  5\n2F\n  8\nARSIR\n 10\n0\n 20\n0\n 30\n0\n  2\nANSI31\n 70\n0\n 71\n0\n 91\n1\n 92\n2\n 72\n0\n 73\n1\n 93\n4\n 10\n0\n 20\n0\n 10\n10\n 20\n0\n 10\n10\n 20\n10\n 10\n0\n 20\n10\n 97\n0\n 75\n0\n 76\n1\n 52\n0\n 41\n1\n 77\n0\n 78\n1\n 53\n45\n 43\n0\n 44\n0\n 45\n-2.245\n 46\n2.245\n 79\n0\n 98\n0\n  0\nENDSEC\n";
        let p = pasangan_dxf(t);
        let h = baca_hatch(&p);
        assert_eq!(h.len(), 1);
        assert_eq!(h[0].handle, 0x2F);
        assert_eq!(h[0].urutan, 1);
        assert_eq!(h[0].batas[0].len(), 4);
        assert_eq!(h[0].pola.len(), 1);
        assert_eq!(h[0].lapisan, "ARSIR");
    }
}
