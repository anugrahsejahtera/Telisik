//! telisik-cek (Rust): membaca berkas DXF/DWG dan mencetak ringkasan; kode keluar 1 bila gagal.
//! Pemakaian: telisik-cek <berkas.dwg|dxf> | --lisensi | --uji-simpan <masuk> <keluar.dxf>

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
