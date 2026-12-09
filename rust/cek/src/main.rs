//! telisik-cek (Rust): membaca berkas DXF/DWG dan mencetak ringkasan; kode keluar 1 bila gagal.
//! Pemakaian: telisik-cek <berkas.dwg|dxf>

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
