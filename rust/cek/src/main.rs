//! telisik-cek (Rust): membaca berkas DXF/DWG dan mencetak ringkasan; kode keluar 1 bila gagal.
//! Pemakaian: telisik-cek <berkas.dwg|dxf> | --lisensi | --uji-simpan|--uji-r3|--uji-r4 <masuk> <keluar.dxf> | --pdf <masuk> <keluar.pdf>

use std::process::ExitCode;
use std::time::Instant;

fn main() -> ExitCode {
    let Some(jalur) = std::env::args_os().nth(1) else {
        eprintln!("pakai: telisik-cek <berkas.dwg|dxf> | --lisensi");
        return ExitCode::from(2);
    };
    if jalur == "--lisensi" {
        println!("nomor mesin: {}", inti::lisensi::nomor_mesin());
        println!("serial tersimpan: {}", if inti::lisensi::serial_tersimpan().is_some() { "ada" } else { "tidak ada" });
        println!("aktif: {}", if inti::lisensi::aktif() { "ya" } else { "tidak" });
        return ExitCode::SUCCESS;
    }
    if jalur == "--pdf" {
        let a: Vec<_> = std::env::args_os().skip(2).collect();
        let [masuk, keluar] = &a[..] else { return ExitCode::from(2) };
        return match inti::baca(masuk.as_ref()) {
            Ok(g) => {
                let isi = inti::pdf::buat(&g, |i| g.info[g.objek[i].entitas as usize].tampil() && g.lapisan[g.objek[i].lapisan].tampil, inti::pdf::Kertas::A3, None);
                println!("pdf {} bita", isi.len());
                if std::fs::write(keluar, isi).is_ok() { ExitCode::SUCCESS } else { ExitCode::FAILURE }
            }
            Err(e) => {
                println!("baca gagal: {e}");
                ExitCode::FAILURE
            }
        };
    }
    if jalur == "--uji-simpan" {
        return uji_simpan();
    }
    if jalur == "--uji-r3" {
        return uji_r3();
    }
    if jalur == "--uji-r4" {
        return uji_r4();
    }
    let mulai = Instant::now();
    match inti::baca(jalur.as_ref()) {
        Ok(g) => {
            println!("berhasil: ya");
            println!(
                "jenis: {} | entitas: {} | objek tampil: {} | lapisan: {} | dilewati: {} | ruang kertas: {}",
                g.jenis,
                g.entitas,
                g.objek.len(),
                g.lapisan.len(),
                g.jumlah_dilewati(),
                g.ruang_kertas
            );
            println!("satuan: {}", g.keterangan_satuan());
            if let Some((a, z)) = g.batas() {
                println!("batas tampil: x {:.2}..{:.2}  y {:.2}..{:.2}", a[0], z[0], a[1], z[1]);
            }
            let mut per_jenis: std::collections::BTreeMap<&str, usize> = Default::default();
            for i in g.info.iter().filter(|i| !i.ruang_kertas) {
                *per_jenis.entry(if i.jenis.is_empty() { "?" } else { i.jenis.as_str() }).or_default() += 1;
            }
            println!("per jenis: {}", per_jenis.iter().map(|(j, n)| format!("{j} {n}")).collect::<Vec<_>>().join(", "));
            let mut d: Vec<_> = g.dilewati.iter().collect();
            d.sort_by(|a, b| b.1.cmp(a.1));
            for (jenis, n) in d {
                println!("  dilewati {jenis}: {n}");
            }
            println!("waktu: {} ms", mulai.elapsed().as_millis());
            ExitCode::SUCCESS
        }
        Err(e) => {
            println!("berhasil: tidak");
            println!("pesan: {e}");
            ExitCode::FAILURE
        }
    }
}

/// Uji tambal: semua entitas digeser (+10, +20), salinan pertama digeser lagi, satu dihapus, satu garis baru;
/// hasilnya dibaca ulang dan batasnya dibandingkan.
fn uji_simpan() -> ExitCode {
    use inti::geometri::Ubah;
    use inti::sunting::{EntitasBaru, Riwayat};
    let a: Vec<_> = std::env::args_os().skip(2).collect();
    let [masuk, keluar] = &a[..] else {
        eprintln!("pakai: telisik-cek --uji-simpan <masuk> <keluar.dxf>");
        return ExitCode::from(2);
    };
    let mut g = match inti::baca(masuk.as_ref()) {
        Ok(g) => g,
        Err(e) => {
            println!("baca gagal: {e}");
            return ExitCode::FAILURE;
        }
    };
    let (a0, z0) = g.batas().unwrap_or_default();
    let n0 = g.entitas;
    let mut r = Riwayat::default();
    let semua: Vec<usize> = (0..g.info.len()).filter(|&i| g.info[i].tampil()).collect();
    r.ubah(&mut g, "Pindah", &semua, &Ubah::geser(10.0, 20.0));
    r.salin(&mut g, "Salin", &semua[..1], &Ubah::geser(0.0, 0.0));
    r.hapus(&mut g, &semua[semua.len() - 1..]);
    r.tambah(&mut g, "Garis", EntitasBaru::Garis([a0[0] + 10.0, a0[1] + 20.0], [a0[0] + 11.0, a0[1] + 21.0]), 0);
    let h = match inti::tambal::tambal(&g) {
        Ok(h) => h,
        Err(e) => {
            println!("tambal gagal: {e}");
            return ExitCode::FAILURE;
        }
    };
    if let Err(e) = std::fs::write(keluar, &h.isi) {
        println!("tulis gagal: {e}");
        return ExitCode::FAILURE;
    }
    println!("diterapkan {} | ditambah {} | gagal {}", h.diterapkan, h.ditambah, h.gagal.len());
    match inti::baca(keluar.as_ref()) {
        Ok(g2) => {
            let (a1, z1) = g2.batas().unwrap_or_default();
            println!("entitas {} -> {} (harus sama: +1 salinan +1 garis -1 hapus)", n0, g2.entitas);
            println!("batas geser x {:.4} {:.4} | y {:.4} {:.4} (harus 10 dan 20 kecuali objek terhapus di tepi)", a1[0] - a0[0], z1[0] - z0[0], a1[1] - a0[1], z1[1] - z0[1]);
            if g2.entitas == n0 + 1 && h.gagal.is_empty() { ExitCode::SUCCESS } else { ExitCode::FAILURE }
        }
        Err(e) => {
            println!("baca ulang gagal: {e}");
            ExitCode::FAILURE
        }
    }
}

/// Uji perintah R3 lewat simpan DXF: fillet, trim lingkaran, offset, explode, extend
/// pada objek uji di luar gambar; hasilnya dibaca ulang dan dihitung.
fn uji_r3() -> ExitCode {
    use inti::gambar::Geo;
    use inti::sunting::{geo_kini, EntitasBaru, Perubahan, Riwayat};
    use inti::ubah_lanjut::{explode_simpul, sudut_dua_garis, Bag, Jalur, Perpanjang};
    let a: Vec<_> = std::env::args_os().skip(2).collect();
    let [masuk, keluar] = &a[..] else {
        eprintln!("pakai: telisik-cek --uji-r3 <masuk> <keluar.dxf>");
        return ExitCode::from(2);
    };
    let mut g = match inti::baca(masuk.as_ref()) {
        Ok(g) => g,
        Err(e) => {
            println!("baca gagal: {e}");
            return ExitCode::FAILURE;
        }
    };
    let n0 = g.entitas;
    let (a0, _) = g.batas().unwrap_or_default();
    let b = [a0[0] - 1000.0, a0[1] - 1000.0];
    let t = |x: f64, y: f64| [b[0] + x, b[1] + y];
    let mut r = Riwayat::default();
    let mut tambah = |g: &mut inti::Gambar, e: EntitasBaru| r.tambah(g, "uji", e, 0);
    let l1 = tambah(&mut g, EntitasBaru::Garis(t(0.0, 0.0), t(100.0, 0.0)));
    let l2 = tambah(&mut g, EntitasBaru::Garis(t(120.0, 10.0), t(120.0, 100.0)));
    let c = tambah(&mut g, EntitasBaru::Lingkaran { pusat: t(50.0, 300.0), r: 20.0 });
    tambah(&mut g, EntitasBaru::Garis(t(50.0, 250.0), t(50.0, 350.0)));
    let l3 = tambah(&mut g, EntitasBaru::Garis(t(0.0, 500.0), t(100.0, 500.0)));
    let p = tambah(&mut g, EntitasBaru::Polyline { simpul: vec![t(200.0, 0.0), t(250.0, 0.0), t(250.0, 50.0), t(200.0, 50.0)], tutup: true });
    let l4 = tambah(&mut g, EntitasBaru::Garis(t(300.0, 0.0), t(350.0, 0.0)));
    tambah(&mut g, EntitasBaru::Garis(t(400.0, -10.0), t(400.0, 10.0)));
    let mut ubah = Perubahan::default();
    // Fillet R10
    let h = sudut_dua_garis([t(0.0, 0.0), t(100.0, 0.0)], t(50.0, 0.0), [t(120.0, 10.0), t(120.0, 100.0)], t(120.0, 50.0), 10.0, false).unwrap();
    ubah.simpul.push((l1, h.garis1.to_vec()));
    ubah.simpul.push((l2, h.garis2.to_vec()));
    ubah.baru.extend(h.sambung.map(|e| (e, 0)));
    // Trim lingkaran oleh garis tegak: sisi kanan dibuang
    let jc = Jalur::dari("CIRCLE", &geo_kini(&g.info[c])).unwrap();
    let s = jc.potong_dengan(&[Bag::Ruas(t(50.0, 250.0), t(50.0, 350.0))]);
    ubah.ganti.push((c, jc.trim(jc.param(t(70.0, 300.0)), &s).unwrap()));
    // Offset 5 ke atas
    let j3 = Jalur::dari("LINE", &geo_kini(&g.info[l3])).unwrap();
    ubah.baru.push((j3.offset(5.0, t(50.0, 600.0)).unwrap(), 0));
    // Explode persegi
    let Geo::Simpul { v, tutup } = geo_kini(&g.info[p]) else { return ExitCode::FAILURE };
    ubah.ganti.push((p, explode_simpul(&v, tutup)));
    // Extend ke garis x = 400
    let j4 = Jalur::dari("LINE", &geo_kini(&g.info[l4])).unwrap();
    let Ok(Perpanjang::Simpul(v4)) = j4.extend(j4.param(t(349.0, 0.0)), &[Bag::Ruas(t(400.0, -10.0), t(400.0, 10.0))], 1e6) else { return ExitCode::FAILURE };
    ubah.simpul.push((l4, v4));
    r.terapkan(&mut g, "uji R3", ubah);
    let h = match inti::tambal::tambal(&g) {
        Ok(h) => h,
        Err(e) => {
            println!("tambal gagal: {e}");
            return ExitCode::FAILURE;
        }
    };
    if let Err(e) = std::fs::write(keluar, &h.isi) {
        println!("tulis gagal: {e}");
        return ExitCode::FAILURE;
    }
    println!("ditambah {} | gagal {}", h.ditambah, h.gagal.len());
    let g2 = match inti::baca(keluar.as_ref()) {
        Ok(g2) => g2,
        Err(e) => {
            println!("baca ulang gagal: {e}");
            return ExitCode::FAILURE;
        }
    };
    let dekat = |p: [f64; 2], q: [f64; 2]| (p[0] - q[0]).abs() < 1e-6 && (p[1] - q[1]).abs() < 1e-6;
    let garis: Vec<_> = g2.info.iter().filter_map(|i| if let Geo::Simpul { v, .. } = &i.geo { (i.jenis == "LINE").then(|| (v[0].0, v[1].0)) } else { None }).collect();
    let busur: Vec<_> = g2.info.iter().filter_map(|i| if let Geo::Lingkaran { pusat, r, awal, akhir } = i.geo { (i.jenis == "ARC").then_some((pusat, r, akhir - awal)) } else { None }).collect();
    let cek = [
        ("entitas +13", g2.entitas == n0 + 13),
        ("fillet: garis 1 berakhir di (110, 0)", garis.iter().any(|(p, q)| dekat(*p, t(0.0, 0.0)) && dekat(*q, t(110.0, 0.0)))),
        ("fillet: busur R10 seperempat", busur.iter().any(|(c, r, s)| dekat(*c, t(110.0, 10.0)) && (*r - 10.0).abs() < 1e-9 && (*s - std::f64::consts::FRAC_PI_2).abs() < 1e-9)),
        ("trim: lingkaran jadi setengah busur", busur.iter().any(|(c, r, s)| dekat(*c, t(50.0, 300.0)) && (*r - 20.0).abs() < 1e-9 && (*s - std::f64::consts::PI).abs() < 1e-9)),
        ("offset: garis y = 505", garis.iter().any(|(p, q)| dekat(*p, t(0.0, 505.0)) && dekat(*q, t(100.0, 505.0)))),
        ("explode: 4 garis persegi", garis.iter().filter(|(p, _)| p[0] >= b[0] + 199.0 && p[0] <= b[0] + 251.0).count() == 4),
        ("extend: garis sampai x = 400", garis.iter().any(|(p, q)| dekat(*p, t(300.0, 0.0)) && dekat(*q, t(400.0, 0.0)))),
    ];
    let mut lolos = h.gagal.is_empty();
    for (nama, ok) in cek {
        println!("{} {nama}", if ok { "LOLOS" } else { "GAGAL" });
        lolos &= ok;
    }
    if lolos { ExitCode::SUCCESS } else { ExitCode::FAILURE }
}

/// Uji gambar lanjutan R4 lewat simpan DXF: elips, spline, mtext, arsir, dimensi, leader,
/// blok buat + sisip, jenis garis; hasilnya dibaca ulang dan dihitung per jenis.
fn uji_r4() -> ExitCode {
    use inti::anotasi;
    use inti::sunting::{EntitasBaru, Riwayat};
    let a: Vec<_> = std::env::args_os().skip(2).collect();
    let [masuk, keluar] = &a[..] else {
        eprintln!("pakai: telisik-cek --uji-r4 <masuk> <keluar.dxf>");
        return ExitCode::from(2);
    };
    let mut g = match inti::baca(masuk.as_ref()) {
        Ok(g) => g,
        Err(e) => {
            println!("baca gagal: {e}");
            return ExitCode::FAILURE;
        }
    };
    let n0 = g.entitas;
    let (a0, _) = g.batas().unwrap_or_default();
    let b = [a0[0] - 2000.0, a0[1] - 2000.0];
    let t = |x: f64, y: f64| [b[0] + x, b[1] + y];
    let gaya = anotasi::GayaDimensi { teks: 2.5, panah: 2.5, ofset: 1.0, lebih: 1.25, celah: 0.6, desimal: 0, ..g.gaya_dim.clone() };
    let mut r = Riwayat::default();
    let daftar = vec![
        EntitasBaru::Elips { pusat: t(0.0, 0.0), mayor: [40.0, 0.0], rasio: 0.5, awal: 0.0, akhir: std::f64::consts::TAU },
        EntitasBaru::Spline { kendali: vec![t(0.0, 50.0), t(20.0, 80.0), t(40.0, 50.0), t(60.0, 80.0)] },
        EntitasBaru::MTeks { pos: t(0.0, 120.0), tinggi: 5.0, lebar: 100.0, sudut: 0.0, isi: "Baris satu\nBaris dua".into() },
        EntitasBaru::Arsir { batas: vec![vec![t(100.0, 0.0), t(150.0, 0.0), t(150.0, 50.0), t(100.0, 50.0)]], pola: "ANSI31".into(), skala: 1.0, sudut: 0.0 },
        EntitasBaru::Arsir { batas: vec![vec![t(200.0, 0.0), t(250.0, 0.0), t(225.0, 40.0)]], pola: "SOLID".into(), skala: 1.0, sudut: 0.0 },
        EntitasBaru::Dimensi(Box::new(anotasi::linear(t(0.0, 200.0), t(100.0, 200.0), t(50.0, 190.0), Some(0.0), &gaya).unwrap())),
        EntitasBaru::Dimensi(Box::new(anotasi::linear(t(0.0, 250.0), t(30.0, 290.0), t(0.0, 300.0), None, &gaya).unwrap())),
        EntitasBaru::Dimensi(Box::new(anotasi::jari_jari(t(200.0, 200.0), 20.0, t(220.0, 220.0), &gaya).unwrap())),
        EntitasBaru::Dimensi(Box::new(anotasi::diameter(t(300.0, 200.0), 20.0, t(320.0, 200.0), &gaya).unwrap())),
        EntitasBaru::Dimensi(Box::new(anotasi::sudut(t(400.0, 200.0), t(450.0, 200.0), t(400.0, 250.0), t(430.0, 230.0), &gaya).unwrap())),
        EntitasBaru::Leader { simpul: vec![t(500.0, 200.0), t(520.0, 230.0), t(540.0, 230.0)], panah: 2.5, gaya: gaya.nama.clone() },
    ];
    let jml = daftar.len();
    r.tambah_banyak(&mut g, "uji R4", daftar.into_iter().map(|e| (e, 0)).collect());
    // Blok buat dari dua garis baru, lalu disalin (sisipan kedua blok yang sama)
    let l1 = r.tambah(&mut g, "garis", EntitasBaru::Garis(t(600.0, 0.0), t(650.0, 0.0)), 0);
    let l2 = r.tambah(&mut g, "garis", EntitasBaru::Garis(t(600.0, 0.0), t(600.0, 50.0)), 0);
    let ins = r.buat_blok(&mut g, "TELISIK_UJI", &[l1, l2], t(600.0, 0.0), 0);
    r.salin(&mut g, "salin", &[ins], &inti::geometri::Ubah::geser(100.0, 0.0));
    // Sisip blok berkas bila ada
    let blok_berkas = g.blok_tersedia().into_iter().find(|n| n != "TELISIK_UJI");
    if let Some(nama) = &blok_berkas {
        r.tambah(&mut g, "sisip", EntitasBaru::Sisip { nama: nama.clone(), pos: t(800.0, 0.0), skala: [1.0, 1.0], sudut: 0.3, anggota: vec![] }, 0);
    }
    // Jenis garis pada garis baru (bila berkas punya jenis garis selain utuh)
    let garis_putus = g.jenis_garis.iter().find(|(_, d)| d.len() >= 2).map(|(n, _)| n.clone());
    if let Some(nama) = &garis_putus {
        let l3 = r.tambah(&mut g, "garis", EntitasBaru::Garis(t(0.0, 400.0), t(200.0, 400.0)), 0);
        r.atur_jenis_garis(&mut g, &[l3], nama);
    }
    let h = match inti::tambal::tambal(&g) {
        Ok(h) => h,
        Err(e) => {
            println!("tambal gagal: {e}");
            return ExitCode::FAILURE;
        }
    };
    if let Err(e) = std::fs::write(keluar, &h.isi) {
        println!("tulis gagal: {e}");
        return ExitCode::FAILURE;
    }
    println!("ditambah {} | gagal {:?}", h.ditambah, h.gagal);
    let g2 = match inti::baca(keluar.as_ref()) {
        Ok(g2) => g2,
        Err(e) => {
            println!("baca ulang gagal: {e}");
            return ExitCode::FAILURE;
        }
    };
    let r12 = String::from_utf8_lossy(&g.sumber).contains("AC1009") || !String::from_utf8_lossy(&g.sumber).contains("$ACADVER");
    let hitung = |j: &str| g2.info.iter().filter(|i| i.jenis == j).count() - g.info.iter().filter(|i| i.jenis == j && matches!(i.asal, inti::sunting::Asal::Berkas)).count();
    let dim_objek = g2.info.iter().filter(|i| i.jenis == "DIMENSION").rev().take(5).all(|i| !i.objek.is_empty());
    let sisip_uji = g2.info.iter().filter(|i| i.jenis == "INSERT" && !i.objek.is_empty()).count();
    let mut cek: Vec<(String, bool)> = vec![
        ("tanpa gagal".into(), h.gagal.is_empty()),
        // DXF R12: dimensi ditulis sebagai bentuk dasarnya (crate `dxf` tidak membaca DIMENSION R12)
        ("5 dimensi baru, masing-masing ada isinya".into(), r12 || (hitung("DIMENSION") == 5 && dim_objek)),
        ("blok TELISIK_UJI terbaca".into(), g2.blok.contains_key("TELISIK_UJI") && g2.blok["TELISIK_UJI"].objek.len() == 2),
        (format!("sisipan tampil ({sisip_uji})"), sisip_uji >= 2),
    ];
    if r12 {
        cek.push(("R12: jumlah entitas bertambah".into(), g2.entitas > n0 + jml));
    } else {
        for (j, n) in [("ELLIPSE", 1), ("SPLINE", 1), ("MTEXT", 1), ("HATCH", 2), ("LEADER", 1)] {
            cek.push((format!("{j} +{n}"), hitung(j) == n));
        }
    }
    if let Some(nama) = &garis_putus {
        let ada = g2.info.iter().any(|i| i.jenis == "LINE" && g2.objek[i.objek.clone()].iter().any(|o| o.pola != 0) && i.geo_kini_y().is_some_and(|y| (y - b[1] - 400.0).abs() < 1e-6));
        cek.push((format!("jenis garis {nama} tersimpan"), ada));
    }
    let mut lolos = true;
    for (nama, ok) in cek {
        println!("{} {nama}", if ok { "LOLOS" } else { "GAGAL" });
        lolos &= ok;
    }
    if lolos { ExitCode::SUCCESS } else { ExitCode::FAILURE }
}

trait YAwal {
    fn geo_kini_y(&self) -> Option<f64>;
}
impl YAwal for inti::gambar::InfoEntitas {
    fn geo_kini_y(&self) -> Option<f64> {
        match &self.geo {
            inti::gambar::Geo::Simpul { v, .. } => v.first().map(|p| p.0[1]),
            _ => None,
        }
    }
}
