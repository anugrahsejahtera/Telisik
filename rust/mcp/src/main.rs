//! telisik-mcp (Rust): server MCP TELISIK lewat stdio, port dari versi C++.
//! Hanya membaca gambar; tidak mengubah berkas gambar. Satu-satunya berkas yang ditulis
//! adalah PDF baru dari alat `cetak_pdf` (tidak menimpa tanpa `timpa: true`).
//! Protokol: JSON-RPC 2.0, satu pesan per baris (stdin/stdout).

use std::collections::HashMap;
use std::io::{BufRead, Write};

use ab_glyph::{Font, FontRef, OutlineCurve};
use base64::Engine;
use inti::geometri::{batas_utama, titik_busur};
use inti::{lisensi, Bentuk, Gambar, Titik};
use serde_json::{json, Value};
use tiny_skia::{Color, FillRule, Paint, PathBuilder, Pixmap, Stroke, Transform};

struct Keadaan {
    g: Gambar,
    jalur: String,
    kotak: Vec<(Titik, Titik)>,
    utama: (Titik, Titik),
    semua: (Titik, Titik),
}

fn faktor(g: &Gambar) -> f64 {
    inti::satuan::faktor_meter(g.satuan)
}

fn jarak(g: &Gambar, v: f64) -> String {
    let (f, v) = (faktor(g), v * g.skala());
    let mut s = format!("{v:.3} {}", inti::satuan::nama(g.satuan));
    if f > 0.0 && f != 1.0 {
        s += &format!(" ({:.3} m)", v * f);
    }
    s
}

fn luas(g: &Gambar, v: f64) -> String {
    let (f, v) = (faktor(g), v * g.skala() * g.skala());
    let mut s = format!("{v:.3} {}²", inti::satuan::nama(g.satuan));
    if f > 0.0 && f != 1.0 {
        s += &format!(" ({:.3} m²)", v * f * f);
    }
    s
}

fn teks_kotak(k: &(Titik, Titik)) -> String {
    format!("x {:.1}..{:.1}, y {:.1}..{:.1}", k.0[0], k.1[0], k.0[1], k.1[1])
}

fn hasil(teks: impl Into<String>, galat: bool) -> Value {
    let mut h = json!({"content": [{"type": "text", "text": teks.into()}]});
    if galat {
        h["isError"] = json!(true);
    }
    h
}

fn area(arg: &Value) -> Option<(Titik, Titik)> {
    let a: Vec<f64> = arg.get("area")?.as_array()?.iter().filter_map(Value::as_f64).collect();
    (a.len() == 4).then(|| ([a[0].min(a[2]), a[1].min(a[3])], [a[0].max(a[2]), a[1].max(a[3])]))
}

fn titik(arg: &Value) -> Vec<Titik> {
    arg.get("titik")
        .and_then(Value::as_array)
        .map(|t| t.iter().filter_map(|p| Some([p.get(0)?.as_f64()?, p.get(1)?.as_f64()?])).collect())
        .unwrap_or_default()
}

/// Titik sudut garis/polyline atau pusat dan jari-jari busur, dalam koordinat gambar.
fn teks_titik(b: &Bentuk) -> String {
    const MAKS: usize = 200;
    let daftar = |t: &[Titik]| {
        let isi: Vec<String> = t.iter().take(MAKS).map(|p| format!("[{:.3},{:.3}]", p[0], p[1])).collect();
        let lebih = if t.len() > MAKS { format!(" …(+{} titik)", t.len() - MAKS) } else { String::new() };
        format!("[{}]{lebih}", isi.join(","))
    };
    match b {
        Bentuk::Garis(p, q) => format!(" | titik {}", daftar(&[*p, *q])),
        Bentuk::Lintasan { titik, tutup } => format!(" | titik {}{}", daftar(titik), if *tutup { " tertutup" } else { "" }),
        Bentuk::Busur { pusat, r, awal, akhir } => {
            format!(" | pusat [{:.3},{:.3}] r {:.3} sudut {:.2}..{:.2}°", pusat[0], pusat[1], r, awal.to_degrees(), akhir.to_degrees())
        }
        _ => String::new(),
    }
}

fn singgung(a: &(Titik, Titik), b: &(Titik, Titik)) -> bool {
    a.0[0] <= b.1[0] && b.0[0] <= a.1[0] && a.0[1] <= b.1[1] && b.0[1] <= a.1[1]
}

impl Keadaan {
    fn nama_lapisan(&self, i: usize) -> &str {
        &self.g.lapisan[self.g.objek[i].lapisan].nama
    }
    fn jenis(&self, i: usize) -> &str {
        &self.g.info[self.g.objek[i].entitas as usize].jenis
    }
    /// Objek ruang model yang terbaca (lapisan mati tetap dihitung, seperti versi C++).
    fn model(&self) -> impl Iterator<Item = usize> + '_ {
        (0..self.g.objek.len()).filter(|&i| self.g.info[self.g.objek[i].entitas as usize].tampil())
    }

    fn ringkasan(&self) -> String {
        let g = &self.g;
        let mut jenis: HashMap<&str, usize> = HashMap::new();
        for i in g.info.iter().filter(|i| !i.ruang_kertas) {
            *jenis.entry(i.jenis.as_str()).or_default() += 1;
        }
        let mut jenis: Vec<_> = jenis.into_iter().map(|(k, v)| format!("{}={v}", if k.is_empty() { "LAIN" } else { k })).collect();
        jenis.sort();
        format!(
            "Berkas: {}\nJenis: {} | Satuan: {}{}\nEntitas terbaca: {} (belum ditampilkan: {})\nObjek ruang model setelah blok diuraikan: {}\nLapisan: {} | Blok terpakai: {} | Objek ruang kertas: {}\nBatas utama (tanpa pencilan): {}\nBatas seluruh geometri: {}\nJenis entitas: {}",
            self.jalur,
            g.jenis,
            g.keterangan_satuan(),
            if g.koreksi.is_some() {
                "\nHasil ukur memakai satuan dan skala di atas; koordinat tetap dalam satuan gambar. Bila keliru, buka ulang dengan parameter satuan/skala."
            } else if matches!(g.satuan, 0..=3) {
                "\nSatuan berkas tidak metrik dan tidak bisa ditebak dari dimensi. Bila gambar sebenarnya mm/cm/m, buka ulang dengan parameter satuan."
            } else {
                ""
            },
            g.entitas,
            g.jumlah_dilewati(),
            g.objek.len(),
            g.lapisan.len(),
            g.sisipan.len(),
            g.ruang_kertas,
            teks_kotak(&self.utama),
            teks_kotak(&self.semua),
            jenis.join(", ")
        )
    }
}

fn buka(arg: &Value) -> Result<Keadaan, String> {
    let jalur = arg.get("jalur").and_then(Value::as_str).unwrap_or("").trim().to_string();
    if jalur.is_empty() {
        return Err("Parameter 'jalur' wajib diisi.".into());
    }
    let mut g = inti::baca(jalur.as_ref())?;
    let satuan = arg.get("satuan").and_then(Value::as_str).filter(|s| !s.trim().is_empty());
    let skala = arg.get("skala").and_then(Value::as_f64);
    if satuan.is_some() || skala.is_some() {
        let kode = match satuan {
            Some(s) => inti::satuan::kode(s).ok_or_else(|| format!("Satuan '{s}' tidak dikenal; pilih mm, cm, m, inci, atau kaki."))?,
            None => g.satuan,
        };
        // Sama dengan pilihan satuan di aplikasi: tanpa skala, skala tebakan tetap dipakai
        let skala = skala.unwrap_or(g.skala());
        if !(skala.is_finite() && skala > 0.0) {
            return Err("Parameter 'skala' harus angka positif.".into());
        }
        g.atur_satuan(kode, skala);
    }
    let kotak: Vec<_> = g.objek.iter().map(|o| o.bentuk.kotak()).collect();
    let semua = kotak
        .iter()
        .copied()
        .filter(|k| k.0[0].is_finite() && k.1[0].is_finite())
        .reduce(|a, b| ([a.0[0].min(b.0[0]), a.0[1].min(b.0[1])], [a.1[0].max(b.1[0]), a.1[1].max(b.1[1])]))
        .unwrap_or(([0.0; 2], [0.0; 2]));
    let utama = batas_utama(&kotak, |_| true).unwrap_or(semua);
    Ok(Keadaan { g, jalur, kotak, utama, semua })
}

fn alat(k: &mut Option<Keadaan>, nama: &str, arg: &Value) -> Value {
    if nama == "buka_gambar" {
        return match buka(arg) {
            Ok(baru) => {
                let s = format!("Gambar terbuka.\n{}", baru.ringkasan());
                *k = Some(baru);
                hasil(s, false)
            }
            Err(e) => hasil(e, true),
        };
    }
    if nama == "ukur_jarak" || nama == "ukur_luas" {
        let t = titik(arg);
        let g0 = Gambar::default();
        let g = k.as_ref().map(|k| &k.g).unwrap_or(&g0);
        return if nama == "ukur_jarak" {
            if t.len() < 2 {
                return hasil("Beri minimal dua titik pada 'titik', misalnya [[0,0],[1000,0]].", true);
            }
            let mut s = String::new();
            let mut total = 0.0;
            for (i, w) in t.windows(2).enumerate() {
                let d = inti::geometri::panjang(w[0], w[1]);
                total += d;
                s += &format!("Segmen {}: {} (dx {:.3}, dy {:.3})\n", i + 1, jarak(g, d), w[1][0] - w[0][0], w[1][1] - w[0][1]);
            }
            hasil(s + &format!("Total: {}", jarak(g, total)), false)
        } else {
            if t.len() < 3 {
                return hasil("Beri minimal tiga titik sudut pada 'titik'.", true);
            }
            hasil(format!("Luas: {}\nKeliling: {}", luas(g, inti::geometri::luas_poligon(&t)), jarak(g, inti::geometri::keliling_poligon(&t))), false)
        };
    }
    let Some(k) = k.as_ref() else {
        return hasil("Belum ada gambar yang dibuka. Panggil buka_gambar dengan jalur berkas DWG/DXF terlebih dahulu.", true);
    };
    let g = &k.g;
    let maks = |bawaan: u64| arg.get("maks").and_then(Value::as_u64).unwrap_or(bawaan) as usize;
    match nama {
        "info_gambar" => hasil(k.ringkasan(), false),
        "daftar_lapisan" => {
            let mut hitung = vec![0usize; g.lapisan.len()];
            for i in k.model() {
                hitung[g.objek[i].lapisan] += 1;
            }
            let mut s = String::from("nama | status | objek tampil\n");
            for (l, n) in g.lapisan.iter().zip(hitung) {
                s += &format!("{} | {} | {n}\n", l.nama, if l.tampil { "aktif" } else { "padam" });
            }
            hasil(s, false)
        }
        "daftar_blok" => {
            let mut urut: Vec<(&String, &usize)> = g.sisipan.iter().filter(|(n, _)| !n.starts_with('*')).collect();
            urut.sort_by(|a, b| b.1.cmp(a.1).then(a.0.cmp(b.0)));
            let mut s = String::from("Blok bernama yang dipakai (nama | jumlah sisipan):\n");
            for (n, j) in urut.iter().take(maks(100)) {
                s += &format!("{n} | {j}\n");
            }
            hasil(s + &format!("Total blok bernama terpakai: {}", urut.len()), false)
        }
        "cari_teks" => {
            let kata = arg.get("kata").and_then(Value::as_str).unwrap_or("").to_lowercase();
            let cocok: Vec<usize> = k
                .model()
                .filter(|&i| matches!(&g.objek[i].bentuk, Bentuk::Teks { isi, .. } if !isi.is_empty() && isi.to_lowercase().contains(&kata)))
                .collect();
            if cocok.is_empty() {
                return hasil(format!("Tidak ada teks yang memuat \"{kata}\"."), false);
            }
            let n = maks(50).min(cocok.len());
            let mut s = format!("Ditemukan {} teks{}:\n", cocok.len(), if cocok.len() > n { format!(" (ditampilkan {n})") } else { String::new() });
            for &i in &cocok[..n] {
                if let Bentuk::Teks { pos, isi, .. } = &g.objek[i].bentuk {
                    let isi: String = isi.chars().take(200).collect();
                    s += &format!("\"{isi}\" | lapisan {} | titik ({:.1}, {:.1})\n", k.nama_lapisan(i), pos[0], pos[1]);
                }
            }
            hasil(s, false)
        }
        "cari_entitas" => {
            let lapisan = arg.get("lapisan").and_then(Value::as_str).unwrap_or("");
            let jenis = arg.get("jenis").and_then(Value::as_str).unwrap_or("");
            let ar = area(arg);
            let cocok: Vec<usize> = k
                .model()
                .filter(|&i| lapisan.is_empty() || k.nama_lapisan(i).eq_ignore_ascii_case(lapisan))
                .filter(|&i| jenis.is_empty() || k.jenis(i).eq_ignore_ascii_case(jenis))
                .filter(|&i| ar.is_none_or(|a| singgung(&a, &k.kotak[i])))
                .collect();
            let n = maks(100).min(cocok.len());
            let dengan_titik = arg.get("titik").and_then(Value::as_bool).unwrap_or(true);
            let mut s = format!("Cocok: {} objek{}\n", cocok.len(), if cocok.len() > n { format!(" (ditampilkan {n})") } else { String::new() });
            for &i in &cocok[..n] {
                let b = &g.objek[i].bentuk;
                s += &format!("{} | {} | kotak {}", k.jenis(i), k.nama_lapisan(i), teks_kotak(&k.kotak[i]));
                if dengan_titik {
                    s += &teks_titik(b);
                }
                let l = b.luas();
                if let Some(l) = l {
                    s += &format!(" | luas {}", luas(g, l));
                }
                if !matches!(b, Bentuk::Teks { .. } | Bentuk::Titik(_)) {
                    s += &format!(" | {} {}", if l.is_some() { "keliling" } else { "panjang" }, jarak(g, b.panjang()));
                }
                if let Bentuk::Teks { isi, .. } = b {
                    s += &format!(" | teks \"{}\"", isi.chars().take(80).collect::<String>());
                }
                s.push('\n');
            }
            // Total per lapisan dari semua yang cocok, bukan hanya yang ditampilkan
            // Jumlah = entitas (blok terhitung satu), panjang/luas dari semua bentuk terurai
            let mut per: Vec<(&str, std::collections::HashSet<u32>, f64, f64)> = Vec::new();
            for &i in &cocok {
                let b = &g.objek[i].bentuk;
                let nama = k.nama_lapisan(i);
                let j = match per.iter().position(|p| p.0 == nama) {
                    Some(j) => j,
                    None => {
                        per.push((nama, Default::default(), 0.0, 0.0));
                        per.len() - 1
                    }
                };
                per[j].1.insert(g.objek[i].entitas);
                if !matches!(b, Bentuk::Teks { .. } | Bentuk::Titik(_)) {
                    per[j].2 += b.panjang();
                }
                per[j].3 += b.luas().unwrap_or(0.0);
            }
            if !per.is_empty() {
                s += "Total per lapisan (lapisan | jumlah entitas | panjang/keliling | luas bentuk tertutup):\n";
                for (nama, n, p, l) in per {
                    s += &format!("{nama} | {} | {} | {}\n", n.len(), jarak(g, p), luas(g, l));
                }
            }
            hasil(s, false)
        }
        "luas_tertutup" => {
            let lapisan = arg.get("lapisan").and_then(Value::as_str).unwrap_or("");
            if lapisan.is_empty() {
                return hasil("Parameter 'lapisan' wajib diisi (lihat daftar_lapisan).", true);
            }
            let ar = area(arg);
            let (mut s, mut n, mut tl, mut tk) = (String::new(), 0, 0.0, 0.0);
            for i in k.model().filter(|&i| k.nama_lapisan(i).eq_ignore_ascii_case(lapisan)) {
                let b = &g.objek[i].bentuk;
                let Some(l) = b.luas() else { continue };
                let kt = &k.kotak[i];
                let c = [(kt.0[0] + kt.1[0]) / 2.0, (kt.0[1] + kt.1[1]) / 2.0];
                if ar.is_some_and(|a| !(c[0] >= a.0[0] && c[0] <= a.1[0] && c[1] >= a.0[1] && c[1] <= a.1[1])) {
                    continue;
                }
                n += 1;
                tl += l;
                tk += b.panjang();
                if n <= maks(200) {
                    s += &format!("{n}. {} | luas {} | keliling {} | pusat ({:.1}, {:.1})\n", k.jenis(i), luas(g, l), jarak(g, b.panjang()), c[0], c[1]);
                }
            }
            if n == 0 {
                return hasil(format!("Tidak ada bentuk tertutup pada lapisan \"{lapisan}\"."), false);
            }
            hasil(s + &format!("Jumlah: {n} bentuk | total luas {} | total keliling {}", luas(g, tl), jarak(g, tk)), false)
        }
        "tangkap_gambar" => tangkap(k, arg),
        "cetak_pdf" => cetak_pdf(k, arg),
        _ => hasil(format!("Alat tidak dikenal: {nama}"), true),
    }
}

/// Ekspor PDF vektor (sama dengan "PDF tampilan/semua" di aplikasi) ke berkas.
fn cetak_pdf(k: &Keadaan, arg: &Value) -> Value {
    use inti::pdf::{Etiket, Kertas, ModeWarna, Opsi};
    let teks = |n: &str| arg.get(n).and_then(Value::as_str).map(str::trim).unwrap_or("");
    let kertas = match teks("kertas").to_uppercase().as_str() {
        "" | "A3" => Kertas::A3,
        "A4" => Kertas::A4,
        "A2" => Kertas::A2,
        x => return hasil(format!("Kertas '{x}' tidak dikenal; pilih A4, A3, atau A2."), true),
    };
    let warna = match teks("warna").to_lowercase().replace(['-', ' '], "_").as_str() {
        "" | "asli" => ModeWarna::Asli,
        "hitam_putih" | "hitam" => ModeWarna::HitamPutih,
        "abu" | "abu_abu" => ModeWarna::Abu,
        x => return hasil(format!("Warna '{x}' tidak dikenal; pilih asli, hitam_putih, atau abu."), true),
    };
    let skala = match arg.get("skala") {
        None | Some(Value::Null) => None,
        Some(v) => match v.as_u64().filter(|n| (1..=100_000).contains(n)) {
            Some(n) if inti::satuan::faktor_meter(k.g.satuan) > 0.0 => Some(n as u32),
            Some(_) => return hasil("Satuan gambar tidak diketahui, jadi skala tetap tidak bisa dipakai. Buka ulang dengan parameter satuan.", true),
            None => return hasil("skala harus bilangan bulat positif, mis. 50, 100 atau 200 untuk 1:50, 1:100, 1:200.", true),
        },
    };
    let sumber = std::path::Path::new(&k.jalur);
    let batang = sumber.file_stem().map(|s| s.to_string_lossy().into_owned()).unwrap_or_else(|| "gambar".into());
    let tujuan = match teks("jalur_keluar") {
        "" => sumber.with_extension("pdf"),
        j => std::path::PathBuf::from(j),
    };
    if !tujuan.extension().is_some_and(|e| e.eq_ignore_ascii_case("pdf")) {
        return hasil("jalur_keluar harus berakhiran .pdf", true);
    }
    let timpa = arg.get("timpa").and_then(Value::as_bool).unwrap_or(false);
    if tujuan.exists() && !timpa {
        return hasil(format!("{} sudah ada. Beri jalur_keluar lain atau timpa: true.", tujuan.display()), true);
    }
    let etiket = arg.get("etiket").and_then(Value::as_bool).unwrap_or(true).then(|| Etiket {
        judul: if teks("judul").is_empty() { batang.clone() } else { teks("judul").to_string() },
        tanggal: teks("tanggal").to_string(),
    });
    let hanya: Vec<String> = arg.get("lapisan").and_then(Value::as_array).map(|v| v.iter().filter_map(|x| x.as_str().map(str::to_uppercase)).collect()).unwrap_or_default();
    let model: std::collections::HashSet<usize> = k.model().collect();
    let tampil = |i: usize| {
        if !model.contains(&i) {
            return false;
        }
        let l = &k.g.lapisan[k.g.objek[i].lapisan];
        if hanya.is_empty() { l.tampil } else { hanya.contains(&l.nama.to_uppercase()) }
    };
    let opsi = Opsi { kertas, batas: area(arg), warna, etiket, skala };
    let pas = inti::pdf::skala_pas(&k.g, &tampil, &opsi).unwrap_or(0.0);
    let isi = inti::pdf::buat_dengan(&k.g, &tampil, &opsi);
    if let Err(e) = std::fs::write(&tujuan, &isi) {
        return hasil(format!("Tidak dapat menulis {}: {e}", tujuan.display()), true);
    }
    let mut t = format!("PDF tersimpan: {} ({} KB, kertas {}, {}{}).", tujuan.display(), isi.len().div_ceil(1024), kertas.nama(), warna.nama().to_lowercase(), if opsi.etiket.is_some() { ", dengan etiket" } else { "" });
    match skala {
        Some(n) if (n as f64) < pas * 0.999 => t += &format!("\nPeringatan: pada 1:{n} gambar lebih besar dari kertas (muat utuh di ±1:{}); bagian tepinya terpotong. Pakai kertas lebih besar, skala lebih kecil, atau area.", inti::satuan::angka(pas.ceil(), 0)),
        Some(n) => t += &format!("\nSkala 1:{n}."),
        None => {}
    }
    hasil(t, false)
}

/// Render PNG (tiny-skia) seluruh gambar atau satu area.
fn tangkap(k: &Keadaan, arg: &Value) -> Value {
    let a = area(arg).unwrap_or(k.utama);
    let (lb, tg) = ((a.1[0] - a.0[0]).max(1e-9), (a.1[1] - a.0[1]).max(1e-9));
    let r = ([a.0[0] - lb * 0.01, a.0[1] - tg * 0.01], [a.1[0] + lb * 0.01, a.1[1] + tg * 0.01]);
    let lebar = arg.get("lebar").and_then(Value::as_u64).unwrap_or(1600).clamp(200, 4000) as u32;
    let tinggi = arg.get("tinggi").and_then(Value::as_u64).unwrap_or(1100).clamp(200, 4000) as u32;
    let gelap = arg.get("latar_gelap").and_then(Value::as_bool).unwrap_or(false);
    let hanya: Vec<String> = arg.get("lapisan").and_then(Value::as_array).map(|v| v.iter().filter_map(|x| x.as_str().map(str::to_uppercase)).collect()).unwrap_or_default();

    let Some(mut pm) = Pixmap::new(lebar, tinggi) else { return hasil("Ukuran gambar tidak sah.", true) };
    pm.fill(if gelap { Color::from_rgba8(0x10, 0x12, 0x14, 255) } else { Color::from_rgba8(0xff, 0xfd, 0xf7, 255) });
    let sk = (lebar as f64 / (r.1[0] - r.0[0])).min(tinggi as f64 / (r.1[1] - r.0[1]));
    let c = [(r.0[0] + r.1[0]) / 2.0, (r.0[1] + r.1[1]) / 2.0];
    let px = |p: Titik| ((lebar as f64 / 2.0 + (p[0] - c[0]) * sk) as f32, (tinggi as f64 / 2.0 - (p[1] - c[1]) * sk) as f32);
    let huruf = FontRef::try_from_slice(epaint_default_fonts::UBUNTU_LIGHT).ok();
    let garis = Stroke { width: 1.0, ..Default::default() };
    let tampak = (c, [c[0] + lebar as f64 / 2.0 / sk, c[1] + tinggi as f64 / 2.0 / sk]);
    let tampak = ([2.0 * c[0] - tampak.1[0], 2.0 * c[1] - tampak.1[1]], tampak.1);
    // Isian dulu, lalu garis dan teks di atasnya
    for lintas in 0..2 {
        for i in k.model() {
            let o = &k.g.objek[i];
            let l = &k.g.lapisan[o.lapisan];
            if (hanya.is_empty() && !l.tampil) || (!hanya.is_empty() && !hanya.contains(&l.nama.to_uppercase())) {
                continue;
            }
            if (lintas == 0) != matches!(o.bentuk, Bentuk::Isian(_)) || !singgung(&k.kotak[i], &tampak) {
                continue;
            }
            let w = o.warna;
            let terang = w.iter().map(|&x| x as u32).sum::<u32>() > 600;
            let w = match (gelap, terang) {
                (false, true) => [0, 0, 0],
                (true, false) if w.iter().map(|&x| x as u32).sum::<u32>() < 120 => [230, 230, 230],
                _ => w,
            };
            let mut cat = Paint::default();
            cat.set_color_rgba8(w[0], w[1], w[2], 255);
            cat.anti_alias = true;
            let mut pb = PathBuilder::new();
            let jalur = |t: &[Titik], tutup: bool, pb: &mut PathBuilder| {
                if let Some(p0) = t.first() {
                    let (x, y) = px(*p0);
                    pb.move_to(x, y);
                    for p in &t[1..] {
                        let (x, y) = px(*p);
                        pb.line_to(x, y);
                    }
                    if tutup {
                        pb.close();
                    }
                }
            };
            match &o.bentuk {
                Bentuk::Garis(p, q) => jalur(&[*p, *q], false, &mut pb),
                Bentuk::Lintasan { titik, tutup } => jalur(titik, *tutup, &mut pb),
                Bentuk::Isian(t) => jalur(t, true, &mut pb),
                Bentuk::Busur { pusat, r, awal, akhir } => {
                    let n = ((r * sk).sqrt() * (akhir - awal).abs() * 1.5).clamp(8.0, 720.0) as usize;
                    let t: Vec<Titik> = (0..=n).map(|j| titik_busur(*pusat, *r, awal + (akhir - awal) * j as f64 / n as f64)).collect();
                    jalur(&t, false, &mut pb);
                }
                Bentuk::Titik(p) => {
                    let (x, y) = px(*p);
                    if let Some(rr) = tiny_skia::Rect::from_xywh(x - 1.0, y - 1.0, 2.0, 2.0) {
                        pb.push_rect(rr);
                    }
                }
                Bentuk::Teks { pos, tinggi: t, sudut, isi } => {
                    let ukuran = (t * sk / 0.7) as f32; // tinggi DXF ≈ tinggi huruf kapital
                    let Some(f) = huruf.as_ref().filter(|_| ukuran >= 4.0) else { continue };
                    let skala = ukuran / f.units_per_em().unwrap_or(1000.0);
                    let (s, co) = (*sudut as f32).sin_cos();
                    let (x0, y0) = px(*pos);
                    for (b, baris) in isi.lines().enumerate() {
                        let mut maju = 0.0f32;
                        let turun = b as f32 * ukuran * 1.15;
                        for ch in baris.chars() {
                            let id = f.glyph_id(ch);
                            if let Some(ol) = f.outline(id) {
                                // Titik glif (y naik) → layar (y turun), diputar dan digeser
                                let ke = |p: ab_glyph::Point| {
                                    let (gx, gy) = (maju + p.x * skala, p.y * skala - turun);
                                    (x0 + gx * co - gy * s, y0 - (gx * s + gy * co))
                                };
                                let mut akhir = None;
                                for cv in &ol.curves {
                                    let (a, z) = match cv {
                                        OutlineCurve::Line(a, z) | OutlineCurve::Quad(a, _, z) | OutlineCurve::Cubic(a, _, _, z) => (*a, *z),
                                    };
                                    if akhir != Some((a.x, a.y)) {
                                        let (x, y) = ke(a);
                                        pb.move_to(x, y);
                                    }
                                    match cv {
                                        OutlineCurve::Line(_, z) => {
                                            let (x, y) = ke(*z);
                                            pb.line_to(x, y);
                                        }
                                        OutlineCurve::Quad(_, k1, z) => {
                                            let ((x1, y1), (x, y)) = (ke(*k1), ke(*z));
                                            pb.quad_to(x1, y1, x, y);
                                        }
                                        OutlineCurve::Cubic(_, k1, k2, z) => {
                                            let ((x1, y1), (x2, y2), (x, y)) = (ke(*k1), ke(*k2), ke(*z));
                                            pb.cubic_to(x1, y1, x2, y2, x, y);
                                        }
                                    }
                                    akhir = Some((z.x, z.y));
                                }
                            }
                            maju += f.h_advance_unscaled(id) * skala;
                        }
                    }
                    if let Some(p) = pb.finish() {
                        pm.fill_path(&p, &cat, FillRule::Winding, Transform::identity(), None);
                    }
                    continue;
                }
            }
            if let Some(p) = pb.finish() {
                if matches!(o.bentuk, Bentuk::Isian(_)) {
                    pm.fill_path(&p, &cat, FillRule::Winding, Transform::identity(), None);
                } else {
                    pm.stroke_path(&p, &cat, &garis, Transform::identity(), None);
                }
            }
        }
    }
    let png = match pm.encode_png() {
        Ok(p) => p,
        Err(e) => return hasil(format!("PNG gagal dibuat: {e}"), true),
    };
    let (kiri, kanan) = (c[0] - lebar as f64 / (2.0 * sk), c[0] + lebar as f64 / (2.0 * sk));
    let (bawah, atas) = (c[1] - tinggi as f64 / (2.0 * sk), c[1] + tinggi as f64 / (2.0 * sk));
    let ket = format!(
        "Render {lebar}×{tinggi} px. Tepi gambar = x {kiri:.1}..{kanan:.1} (kiri→kanan), y {bawah:.1}..{atas:.1} (bawah→atas). 1 px = {:.4} satuan gambar. Koordinat titik di gambar: x = {kiri:.1} + px_x·{:.4}, y = {atas:.1} − px_y·{:.4}.",
        1.0 / sk,
        1.0 / sk,
        1.0 / sk
    );
    json!({"content": [
        {"type": "text", "text": ket},
        {"type": "image", "data": base64::engine::general_purpose::STANDARD.encode(png), "mimeType": "image/png"}
    ]})
}

fn daftar_alat() -> Value {
    let area = json!({"type": "array", "items": {"type": "number"}, "description": "Area [x1, y1, x2, y2] dalam koordinat gambar"});
    let titik = json!({"type": "array", "items": {"type": "array", "items": {"type": "number"}}, "description": "Daftar titik [[x, y], ...] dalam koordinat gambar"});
    let p = |t: &str, k: &str| json!({"type": t, "description": k});
    let alat = |n: &str, k: &str, prop: Value, wajib: &[&str]| {
        let mut s = json!({"type": "object", "properties": prop});
        if !wajib.is_empty() {
            s["required"] = json!(wajib);
        }
        json!({"name": n, "description": k, "inputSchema": s})
    };
    json!([
        alat("buka_gambar", "Membuka berkas gambar DWG (2000–2018) atau DXF di komputer pengguna dan menampilkan ringkasannya. Wajib dipanggil sebelum alat lain. Satuan berlabel inci/kaki/tanpa satuan dikoreksi otomatis dari angka dimensi bila memungkinkan; isi satuan/skala untuk mengaturnya sendiri.", json!({"jalur": p("string", "Jalur lengkap berkas, mis. E:\\\\Proyek\\\\denah.dwg"), "satuan": {"type": "string", "enum": ["mm", "cm", "m", "inci", "kaki"], "description": "Satuan sebenarnya gambar (opsional; menimpa satuan berkas dan tebakan otomatis)"}, "skala": p("number", "Pengali panjang gambar ke ukuran sebenarnya dalam satuan itu (opsional; bawaan skala tebakan dari dimensi, atau 1)")}), &["jalur"]),
        alat("info_gambar", "Ringkasan gambar yang sedang terbuka: satuan, batas koordinat, jumlah entitas per jenis.", json!({}), &[]),
        alat("daftar_lapisan", "Daftar lapisan (layer) beserta status padam dan jumlah objek tampil.", json!({}), &[]),
        alat("daftar_blok", "Daftar blok bernama yang dipakai di ruang model beserta jumlah sisipannya (mis. pintu, jendela, kloset).", json!({"maks": p("integer", "Jumlah baris maksimum (bawaan 100)")}), &[]),
        alat("cari_teks", "Mencari teks di gambar (tanpa membedakan huruf besar/kecil) dan mengembalikan isi, lapisan, serta koordinatnya. Kata kosong = semua teks.", json!({"kata": p("string", "Kata yang dicari"), "maks": p("integer", "Jumlah hasil maksimum (bawaan 50)")}), &[]),
        alat("cari_entitas", "Menyaring objek ruang model menurut lapisan, jenis entitas (LINE, LWPOLYLINE, CIRCLE, TEXT, ...), dan/atau area. Menampilkan kotak batas, titik sudut garis/polyline (atau pusat dan jari-jari busur), luas/keliling/panjang, lalu total jumlah, panjang, dan luas per lapisan dari semua yang cocok.", json!({"lapisan": p("string", "Nama lapisan"), "jenis": p("string", "Jenis entitas"), "area": area, "maks": p("integer", "Jumlah hasil maksimum (bawaan 100)"), "titik": p("boolean", "Sertakan titik sudut (bawaan true; false untuk hasil lebih ringkas)")}), &[]),
        alat("ukur_jarak", "Mengukur jarak berantai antar titik koordinat gambar; menampilkan juga nilai dalam meter bila satuan gambar diketahui.", json!({"titik": titik}), &["titik"]),
        alat("ukur_luas", "Mengukur luas dan keliling poligon dari titik-titik sudut koordinat gambar.", json!({"titik": titik}), &["titik"]),
        alat("luas_tertutup", "Menghitung luas dan keliling semua bentuk tertutup (polyline tertutup, lingkaran, elips) pada satu lapisan, dengan total. Berguna untuk volume RAB.", json!({"lapisan": p("string", "Nama lapisan"), "area": area, "maks": p("integer", "Jumlah baris maksimum (bawaan 200)")}), &["lapisan"]),
        alat("tangkap_gambar", "Merender seluruh gambar atau satu area menjadi PNG agar bisa dilihat, beserta rumus konversi piksel ke koordinat gambar.", json!({"area": area, "lebar": p("integer", "Lebar piksel (bawaan 1600)"), "tinggi": p("integer", "Tinggi piksel (bawaan 1100)"), "latar_gelap": p("boolean", "Latar hitam seperti AutoCAD"), "lapisan": {"type": "array", "items": {"type": "string"}, "description": "Hanya tampilkan lapisan ini (opsional)"}}), &[]),
        alat("cetak_pdf", "Mengekspor gambar (seluruhnya atau satu area) ke PDF vektor satu halaman, dipaskan ke kertas atau pada skala tetap (1:50, 1:100, 1:200), siap dicetak dari pembaca PDF. Bisa hitam-putih/abu-abu dan diberi etiket standar (judul, skala, kertas, tanggal) tanpa kop. Tidak menimpa berkas yang ada kecuali timpa: true.", json!({"jalur_keluar": p("string", "Jalur PDF hasil; bawaan: di samping berkas gambar dengan nama sama"), "kertas": {"type": "string", "enum": ["A4", "A3", "A2"], "description": "Ukuran kertas (bawaan A3)"}, "area": area, "warna": {"type": "string", "enum": ["asli", "hitam_putih", "abu"], "description": "Mode warna (bawaan asli; putih tetap dicetak hitam)"}, "etiket": p("boolean", "Beri kotak etiket di kanan bawah (bawaan true)"), "judul": p("string", "Judul etiket; bawaan nama berkas"), "tanggal": p("string", "Tanggal etiket; bawaan hari ini"), "lapisan": {"type": "array", "items": {"type": "string"}, "description": "Hanya cetak lapisan ini (opsional)"}, "skala": p("integer", "Skala tetap 1:n, mis. 50, 100 atau 200; bawaan dipaskan ke kertas. Bila tidak muat, tepi terpotong dan hasil memberi peringatan."), "timpa": p("boolean", "Timpa PDF yang sudah ada")}), &[]),
    ])
}

fn main() {
    let mut keadaan: Option<Keadaan> = None;
    let stdin = std::io::stdin();
    let mut keluar = std::io::stdout().lock();
    let mut kirim = |v: Value| {
        let _ = writeln!(keluar, "{v}");
        let _ = keluar.flush();
    };
    for baris in stdin.lock().lines() {
        let Ok(baris) = baris else { break };
        let baris = baris.trim();
        if baris.is_empty() {
            continue;
        }
        let Ok(m) = serde_json::from_str::<Value>(baris) else {
            kirim(json!({"jsonrpc": "2.0", "id": null, "error": {"code": -32700, "message": "JSON tidak sah"}}));
            continue;
        };
        let metode = m.get("method").and_then(Value::as_str).unwrap_or("");
        let id = m.get("id").cloned();
        let param = m.get("params").cloned().unwrap_or(json!({}));
        let balas = |hasil: Value| json!({"jsonrpc": "2.0", "id": id.clone().unwrap_or(Value::Null), "result": hasil});
        match metode {
            "initialize" => {
                let mut versi = param.get("protocolVersion").and_then(Value::as_str).unwrap_or("").to_string();
                if !["2024-11-05", "2025-03-26", "2025-06-18"].contains(&versi.as_str()) {
                    versi = "2025-06-18".into();
                }
                kirim(balas(json!({
                    "protocolVersion": versi,
                    "capabilities": {"tools": {}},
                    "serverInfo": {"name": "telisik", "version": env!("CARGO_PKG_VERSION")},
                    "instructions": "TELISIK membaca gambar DWG/DXF di komputer pengguna. Mulai dengan buka_gambar, lalu gunakan tangkap_gambar untuk melihat, cari_teks/cari_entitas untuk menemukan objek, ukur_jarak/ukur_luas/luas_tertutup untuk mengukur, dan cetak_pdf untuk membuat PDF siap cetak. Semua koordinat dalam satuan gambar; hasil ukur juga dikonversi ke meter bila satuan diketahui. Cek baris Satuan di buka_gambar: DWG berlabel inci sering sebenarnya mm/cm/m. Untuk menyusun model di MCP RANCANG (satuan meter): ambil as, dinding dan bukaan dengan cari_entitas per lapisan, lalu baca panduan_data di RANCANG; panduan lengkap di docs/PANDUAN-TELISIK-RANCANG.md."
                })));
            }
            _ if id.is_none() => {} // notifikasi tidak dibalas
            "ping" => kirim(balas(json!({}))),
            "tools/list" => kirim(balas(json!({"tools": daftar_alat()}))),
            "tools/call" => {
                let nama = param.get("name").and_then(Value::as_str).unwrap_or("");
                let arg = param.get("arguments").cloned().unwrap_or(json!({}));
                let h = if lisensi::aktif() { alat(&mut keadaan, nama, &arg) } else { hasil(lisensi::pesan_terkunci("MCP TELISIK untuk Claude"), true) };
                kirim(balas(h));
            }
            _ => kirim(json!({"jsonrpc": "2.0", "id": id, "error": {"code": -32601, "message": format!("Metode tidak dikenal: {metode}")}})),
        }
    }
}

#[cfg(test)]
mod uji {
    use super::*;

    #[test]
    fn cari_entitas_titik_dan_total_lapisan() {
        let dxf = "0\nSECTION\n2\nENTITIES\n0\nLINE\n8\nAS\n10\n0\n20\n0\n11\n3\n21\n4\n0\nLWPOLYLINE\n8\nDINDING\n90\n4\n70\n1\n10\n0\n20\n0\n10\n2\n20\n0\n10\n2\n20\n1\n10\n0\n20\n1\n0\nENDSEC\n0\nEOF\n";
        let jalur = std::env::temp_dir().join(format!("telisik-uji-mcp-{}.dxf", std::process::id()));
        std::fs::write(&jalur, dxf).unwrap();
        let mut k = Some(buka(&json!({"jalur": jalur.to_string_lossy(), "satuan": "m", "skala": 2.0})).unwrap());
        let _ = std::fs::remove_file(&jalur);
        let h = alat(&mut k, "cari_entitas", &json!({}));
        let t = h["content"][0]["text"].as_str().unwrap();
        assert!(t.contains("titik [[0.000,0.000],[3.000,4.000]]"), "{t}");
        assert!(t.contains("[0.000,1.000]] tertutup"), "{t}");
        // Skala 2: garis 5 → 10 m, persegi 2×1 → luas 8 m², keliling 12 m
        assert!(t.contains("AS | 1 | 10.000 m | 0.000 m²"), "{t}");
        assert!(t.contains("DINDING | 1 | 12.000 m | 8.000 m²"), "{t}");
        let h = alat(&mut k, "cari_entitas", &json!({"titik": false}));
        assert!(!h["content"][0]["text"].as_str().unwrap().contains("titik ["));
        assert!(buka(&json!({"jalur": "x.dxf", "satuan": "yard"})).is_err());

        // Cetak skala tetap: gambar 6×8 m muat di A4 pada 1:100, tidak pada 1:20
        let pdf = std::env::temp_dir().join(format!("telisik-uji-mcp-{}.pdf", std::process::id()));
        let jp = pdf.to_string_lossy();
        let h = alat(&mut k, "cetak_pdf", &json!({"jalur_keluar": jp, "kertas": "A4", "skala": 100}));
        assert!(h["content"][0]["text"].as_str().unwrap().contains("Skala 1:100."), "{h}");
        let h = alat(&mut k, "cetak_pdf", &json!({"jalur_keluar": jp, "kertas": "A4", "skala": 20, "timpa": true}));
        assert!(h["content"][0]["text"].as_str().unwrap().contains("Peringatan: pada 1:20"), "{h}");
        let h = alat(&mut k, "cetak_pdf", &json!({"jalur_keluar": jp, "skala": 0, "timpa": true}));
        assert_eq!(h["isError"], true);
        let _ = std::fs::remove_file(&pdf);
    }
}
