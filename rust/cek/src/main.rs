//! telisik-cek (Rust): membaca berkas DXF/DWG dan mencetak ringkasan; kode keluar 1 bila gagal.
//! Pemakaian: telisik-cek <berkas.dwg|dxf> | --lisensi | --uji-simpan|--uji-r3 <masuk> <keluar.dxf> | --pdf <masuk> <keluar.pdf>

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
            if let Some((a, z)) = g.batas() {
                println!("batas tampil: x {:.2}..{:.2}  y {:.2}..{:.2}", a[0], z[0], a[1], z[1]);
            }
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
