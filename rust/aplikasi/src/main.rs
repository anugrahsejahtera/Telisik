//! TELISIK (Rust): buka DWG/DXF, ukur, sunting, simpan DXF, ekspor PDF.
#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]

mod kanvas;

use std::path::{Path, PathBuf};
use std::sync::mpsc::{channel, Receiver};
use std::time::Instant;

use eframe::egui::{self, Color32, Sense, Vec2};
use inti::sunting::{jumlah_berubah, Riwayat};
use inti::{lisensi, pdf, setelan, Bentuk, Gambar, Titik};
use kanvas::{Alat, Kanvas};

fn main() -> eframe::Result {
    let opsi = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default()
            .with_title("TELISIK")
            .with_inner_size([1280.0, 800.0])
            .with_icon(eframe::icon_data::from_png_bytes(include_bytes!("../../../res/telisik-256.png")).unwrap_or_default()),
        ..Default::default()
    };
    let awal = std::env::args_os().nth(1).map(PathBuf::from);
    eframe::run_native(
        "TELISIK",
        opsi,
        Box::new(move |_cc| {
            let mut app = Aplikasi { kanvas: Kanvas::default(), ..Default::default() };
            app.lisensi = lisensi::aktif();
            if let Some(j) = awal {
                app.buka(j);
            }
            Ok(Box::new(app))
        }),
    )
}

/// Gambar yang sudah dimuat beserta kotak batas tiap objek dan riwayat suntingannya.
pub struct Dimuat {
    pub jalur: PathBuf,
    pub gambar: Gambar,
    pub kotak: Vec<(Titik, Titik)>,
    pub waktu_muat_ms: u128,
    pub riwayat: Riwayat,
    /// Ada suntingan sejak kotak terakhir dihitung (untuk judul jendela).
    pub berubah: bool,
}

struct Aktivasi {
    nomor: String,
    serial: String,
    pesan: String,
}

#[derive(Default)]
struct Aplikasi {
    dimuat: Option<Dimuat>,
    memuat: Option<(PathBuf, Receiver<Result<Dimuat, String>>)>,
    pesan: Option<(String, String)>,
    kanvas: Kanvas,
    lisensi: bool,
    aktivasi: Option<Aktivasi>,
    cari: Option<String>,
    pintasan: bool,
    tanya_tutup: bool,
    boleh_tutup: bool,
}

const ALAT: [(&str, &[Alat]); 7] = [
    ("Navigasi", &[Alat::Pilih, Alat::Geser, Alat::Zoom]),
    ("Ukur", &[Alat::Meteran, Alat::Luas, Alat::Koordinat, Alat::JariJari, Alat::Diameter, Alat::Sudut, Alat::PanjangBusur]),
    ("Gambar", &[Alat::Garis, Alat::Polyline, Alat::Persegi, Alat::Lingkaran, Alat::Busur, Alat::Teks]),
    ("Ubah", &[Alat::Pindah, Alat::Salin, Alat::Putar, Alat::Skala, Alat::Cermin]),
    ("Ubah lanjut", &[Alat::Offset, Alat::Trim, Alat::Extend, Alat::Fillet, Alat::Chamfer, Alat::Break, Alat::Array, Alat::Stretch, Alat::Join, Alat::Explode]),
    ("Gambar lanjut", &[Alat::Poligon, Alat::Elips, Alat::Spline, Alat::MTeks, Alat::Arsir, Alat::Leader, Alat::Blok, Alat::Sisip]),
    ("Dimensi", &[Alat::DimLinear, Alat::DimAligned, Alat::DimSudut, Alat::DimJari, Alat::DimDiameter]),
];

impl Aplikasi {
    fn buka(&mut self, jalur: PathBuf) {
        let (kirim, terima) = channel();
        let j = jalur.clone();
        std::thread::spawn(move || {
            let mulai = Instant::now();
            let hasil = inti::baca(&j).map(|gambar| {
                let kotak = gambar.objek.iter().map(|o| o.bentuk.kotak()).collect();
                Dimuat { jalur: j, gambar, kotak, waktu_muat_ms: mulai.elapsed().as_millis(), riwayat: Riwayat::default(), berubah: false }
            });
            let _ = kirim.send(hasil);
        });
        self.memuat = Some((jalur, terima));
    }

    fn pilih_berkas(&mut self) {
        let mut dialog = rfd::FileDialog::new().set_title("Buka gambar").add_filter("Gambar DWG/DXF", &["dwg", "dxf", "DWG", "DXF"]);
        if let Some(f) = setelan::teks("folderTerakhir") {
            dialog = dialog.set_directory(f);
        }
        if let Some(j) = dialog.pick_file() {
            self.buka(j);
        }
    }

    fn ada_perubahan(&self) -> bool {
        self.dimuat.as_ref().is_some_and(|d| d.riwayat.nama_urungkan().is_some() && jumlah_berubah(&d.gambar) > 0)
    }

    /// Simpan suntingan ke DXF (tambal teks), lalu muat ulang berkas hasilnya.
    fn simpan(&mut self, sebagai: bool) {
        let Some(d) = &self.dimuat else { return };
        if !self.lisensi {
            self.kanvas.perlu_lisensi = Some("Simpan DXF".into());
            return;
        }
        let dxf = d.jalur.extension().is_some_and(|e| e.eq_ignore_ascii_case("dxf"));
        let tujuan = if sebagai || !dxf {
            let nama = format!("{}.dxf", d.jalur.file_stem().unwrap_or_default().to_string_lossy());
            let mut dialog = rfd::FileDialog::new().set_title("Simpan sebagai DXF").add_filter("DXF", &["dxf"]).set_file_name(nama);
            if let Some(f) = d.jalur.parent() {
                dialog = dialog.set_directory(f);
            }
            match dialog.save_file() {
                Some(j) => j,
                None => return,
            }
        } else {
            d.jalur.clone()
        };
        let hasil = match inti::tambal::tambal(&d.gambar) {
            Ok(h) => h,
            Err(e) => {
                self.pesan = Some(("Tidak dapat menyimpan".into(), e));
                return;
            }
        };
        // Salinan cadangan berkas asli sekali saja, sebelum ditimpa pertama kali
        let cadangan = tujuan.with_extension("dxf.bak");
        if tujuan == d.jalur && !cadangan.exists() {
            let _ = std::fs::copy(&tujuan, &cadangan);
        }
        if let Err(e) = std::fs::write(&tujuan, &hasil.isi) {
            self.pesan = Some(("Tidak dapat menyimpan".into(), format!("{}: {e}", tujuan.display())));
            return;
        }
        if !hasil.gagal.is_empty() {
            let daftar: Vec<String> = hasil.gagal.iter().take(10).cloned().collect();
            self.pesan = Some((
                "Sebagian tidak tersimpan".into(),
                format!("{} perubahan tidak dapat dicocokkan di berkas dan dilewati:\n{}", hasil.gagal.len(), daftar.join("\n")),
            ));
        }
        // shortcut: muat ulang berkas tersimpan; riwayat urungkan ikut kosong
        self.buka(tujuan);
    }

    fn ekspor_pdf(&mut self, tampilan: bool) {
        let Some(d) = &self.dimuat else { return };
        if !self.lisensi {
            self.kanvas.perlu_lisensi = Some("Ekspor PDF".into());
            return;
        }
        let nama = format!("{}.pdf", d.jalur.file_stem().unwrap_or_default().to_string_lossy());
        let mut dialog = rfd::FileDialog::new().set_title("Ekspor PDF").add_filter("PDF", &["pdf"]).set_file_name(nama);
        if let Some(f) = d.jalur.parent() {
            dialog = dialog.set_directory(f);
        }
        let Some(tujuan) = dialog.save_file() else { return };
        let k = &self.kanvas;
        let batas = tampilan.then(|| k.batas_tampilan());
        let isi = pdf::buat(&d.gambar, |i| k.objek_tampil(d, i), k.pdf_kertas, batas);
        if let Err(e) = std::fs::write(&tujuan, isi) {
            self.pesan = Some(("Tidak dapat mengekspor PDF".into(), format!("{}: {e}", tujuan.display())));
        }
    }

    fn judul(&self) -> String {
        match &self.dimuat {
            Some(d) => {
                let nama = d.jalur.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
                format!("{}{nama} — TELISIK", if self.ada_perubahan() { "● " } else { "" })
            }
            None => "TELISIK".into(),
        }
    }

    fn menu(&mut self, ui: &mut egui::Ui) {
        egui::MenuBar::new().ui(ui, |ui| {
            ui.menu_button("Berkas", |ui| {
                if ui.button("Buka…  (Ctrl+O)").clicked() {
                    self.pilih_berkas();
                }
                let ada = self.dimuat.is_some();
                if ui.add_enabled(ada, egui::Button::new("Simpan  (Ctrl+S)")).clicked() {
                    self.simpan(false);
                }
                if ui.add_enabled(ada, egui::Button::new("Simpan sebagai DXF…")).clicked() {
                    self.simpan(true);
                }
                ui.separator();
                if ui.add_enabled(ada, egui::Button::new("Ekspor PDF: tampilan sekarang…")).clicked() {
                    self.ekspor_pdf(true);
                }
                if ui.add_enabled(ada, egui::Button::new("Ekspor PDF: seluruh gambar…")).clicked() {
                    self.ekspor_pdf(false);
                }
                ui.horizontal(|ui| {
                    ui.label("Kertas PDF:");
                    for k in pdf::Kertas::SEMUA {
                        ui.radio_value(&mut self.kanvas.pdf_kertas, k, k.nama());
                    }
                });
            });
            let Some(d) = &mut self.dimuat else {
                ui.menu_button("Bantuan", |ui| self.menu_bantuan(ui));
                return;
            };
            ui.menu_button("Sunting", |ui| {
                let urung = d.riwayat.nama_urungkan().map(|n| format!("Urungkan {n}  (Ctrl+Z)"));
                if ui.add_enabled(urung.is_some(), egui::Button::new(urung.unwrap_or("Urungkan".into()))).clicked() {
                    self.kanvas.urungkan(d);
                }
                let ulang = d.riwayat.nama_ulangi().map(|n| format!("Ulangi {n}  (Ctrl+Y)"));
                if ui.add_enabled(ulang.is_some(), egui::Button::new(ulang.unwrap_or("Ulangi".into()))).clicked() {
                    self.kanvas.ulangi(d);
                }
                ui.separator();
                if ui.button("Pilih semua  (Ctrl+A)").clicked() {
                    self.kanvas.pilih_semua(d);
                }
                if ui.add_enabled(!self.kanvas.pilihan.is_empty(), egui::Button::new("Hapus  (Del)")).clicked() {
                    self.kanvas.hapus_pilihan(d);
                }
            });
            ui.menu_button("Tampilan", |ui| {
                if ui.button("Zoom semua  (klik ganda roda)").clicked() {
                    self.kanvas.perlu_pas = true;
                }
                if ui.add_enabled(!self.kanvas.pilihan.is_empty(), egui::Button::new("Zoom ke pilihan")).clicked() {
                    let u = self.kanvas.ukuran;
                    self.kanvas.zoom_pilihan(d, u);
                }
                ui.separator();
                if ui.checkbox(&mut self.kanvas.latar_gelap, "Latar gelap").changed() {
                    setelan::atur_bool("latarGelap", self.kanvas.latar_gelap);
                }
                ui.checkbox(&mut self.kanvas.tampil_dimensi, "Tampilkan dimensi");
                ui.separator();
                let t = &mut self.kanvas.tangkap;
                let mut ubah = ui.checkbox(&mut t.aktif, "Tangkap titik  (F3)").changed();
                ui.add_enabled_ui(t.aktif, |ui| {
                    ubah |= ui.checkbox(&mut t.ujung, "Ujung").changed();
                    ubah |= ui.checkbox(&mut t.tengah, "Tengah").changed();
                    ubah |= ui.checkbox(&mut t.pusat, "Pusat").changed();
                    ubah |= ui.checkbox(&mut t.sisip, "Titik teks").changed();
                    ubah |= ui.checkbox(&mut t.pada_garis, "Pada garis (terdekat)").changed();
                    ubah |= ui.checkbox(&mut t.potong, "Titik potong").changed();
                    ubah |= ui.checkbox(&mut t.tegak_lurus, "Tegak lurus").changed();
                    ubah |= ui.checkbox(&mut t.kuadran, "Kuadran").changed();
                    ubah |= ui.checkbox(&mut t.singgung, "Singgung").changed();
                });
                ui.separator();
                ubah |= ui.checkbox(&mut t.ortho, "Ortho  (F8)").changed();
                ubah |= ui.checkbox(&mut t.polar, "Polar 15°  (F10)").changed();
                ubah |= ui.checkbox(&mut t.grid, "Grid  (F7)").changed();
                ubah |= ui.checkbox(&mut t.snap, "Snap ke grid  (F9)").changed();
                if ubah {
                    t.simpan();
                }
            });
            ui.menu_button("Teks", |ui| {
                if ui.button("Cari teks…  (Ctrl+F)").clicked() {
                    self.cari = Some(String::new());
                }
                if ui.button("Salin semua teks ke papan klip").clicked() {
                    let semua: Vec<&str> = d
                        .gambar
                        .objek
                        .iter()
                        .filter(|o| d.gambar.info[o.entitas as usize].tampil())
                        .filter_map(|o| if let Bentuk::Teks { isi, .. } = &o.bentuk { Some(isi.as_str()) } else { None })
                        .collect();
                    ui.ctx().copy_text(semua.join("\n"));
                    self.pesan = Some(("Teks disalin".into(), format!("{} teks disalin ke papan klip.", semua.len())));
                }
            });
            ui.menu_button("Bantuan", |ui| self.menu_bantuan(ui));
        });
    }

    fn menu_bantuan(&mut self, ui: &mut egui::Ui) {
        if ui.button("Pintasan  (F1)").clicked() {
            self.pintasan = true;
        }
        if ui.button(if self.lisensi { "Lisensi (aktif)" } else { "Aktivasi…" }).clicked() {
            self.buka_aktivasi();
        }
        ui.separator();
        ui.label(format!("TELISIK {} — Anugrah Sejahtera", env!("CARGO_PKG_VERSION")));
    }

    fn buka_aktivasi(&mut self) {
        self.aktivasi = Some(Aktivasi { nomor: lisensi::nomor_mesin(), serial: lisensi::serial_tersimpan().unwrap_or_default(), pesan: String::new() });
    }

    fn bilah_alat(&mut self, ui: &mut egui::Ui) {
        ui.horizontal_wrapped(|ui| {
            for (grup, daftar) in ALAT {
                ui.label(egui::RichText::new(grup).weak());
                for a in daftar.iter() {
                    let teks = if a.alias().is_empty() { a.nama().to_string() } else { format!("{} (ketik {})", a.nama(), a.alias().join(" / ")) };
                    let terkunci = a.sunting() && !self.lisensi;
                    let r = ui.selectable_label(self.kanvas.alat == *a, a.nama()).on_hover_text(if terkunci { format!("{teks} — perlu lisensi") } else { teks });
                    if r.clicked() {
                        self.kanvas.atur_alat(*a);
                    }
                }
                ui.separator();
            }
            if let Some(d) = &self.dimuat {
                ui.label("Lapisan aktif:");
                let nama = d.gambar.lapisan.get(self.kanvas.lapisan_aktif).map(|l| l.nama.clone()).unwrap_or_default();
                egui::ComboBox::from_id_salt("lapisan_aktif").selected_text(nama).show_ui(ui, |ui| {
                    for (i, l) in d.gambar.lapisan.iter().enumerate() {
                        ui.selectable_value(&mut self.kanvas.lapisan_aktif, i, &l.nama);
                    }
                });
                ui.label("Jenis garis:");
                let mut pilih = self.kanvas.jenis_garis_aktif.clone();
                egui::ComboBox::from_id_salt("jenis_garis").selected_text(pilih.clone()).show_ui(ui, |ui| {
                    ui.selectable_value(&mut pilih, "BYLAYER".to_string(), "BYLAYER (ikut lapisan)");
                    for (n, _) in &d.gambar.jenis_garis {
                        if !n.eq_ignore_ascii_case("BYLAYER") && !n.eq_ignore_ascii_case("BYBLOCK") {
                            ui.selectable_value(&mut pilih, n.clone(), n);
                        }
                    }
                });
                self.kanvas.jenis_garis_aktif = pilih;
                let bisa = !self.kanvas.pilihan.is_empty() && self.lisensi;
                if ui.add_enabled(bisa, egui::Button::new("→ pilihan")).on_hover_text("Terapkan jenis garis ke objek terpilih").clicked() {
                    self.kanvas.terapkan_jenis_garis = true;
                }
            }
        });
    }

    fn panel_info(&mut self, ui: &mut egui::Ui) {
        let Some(d) = &self.dimuat else { return };
        ui.heading("Info");
        let p = &self.kanvas.pilihan;
        match p.len() {
            0 => {
                ui.label("Tidak ada yang dipilih.");
            }
            1 => {
                let i = &d.gambar.info[p[0]];
                egui::Grid::new("info").num_columns(2).show(ui, |ui| {
                    ui.label("Jenis");
                    ui.label(&i.jenis);
                    ui.end_row();
                    ui.label("Lapisan");
                    ui.label(d.gambar.lapisan.get(i.lapisan).map(|l| l.nama.as_str()).unwrap_or("-"));
                    ui.end_row();
                    ui.label("Handle");
                    ui.label(if i.handle == 0 { "baru".into() } else { format!("{:X}", i.handle) });
                    ui.end_row();
                    let panjang: f64 = d.gambar.objek[i.objek.clone()].iter().map(|o| o.bentuk.panjang()).sum();
                    if panjang > 0.0 {
                        ui.label("Panjang");
                        ui.label(inti::satuan::panjang(panjang, d.gambar.satuan));
                        ui.end_row();
                    }
                    for o in &d.gambar.objek[i.objek.clone()] {
                        if let Bentuk::Teks { isi, .. } = &o.bentuk {
                            ui.label("Teks");
                            ui.label(isi);
                            ui.end_row();
                            break;
                        }
                    }
                });
            }
            n => {
                ui.label(format!("{n} objek dipilih."));
            }
        }
        ui.separator();
        ui.horizontal(|ui| {
            ui.heading("Hasil ukur");
            if ui.small_button("Salin").on_hover_text("Salin semua hasil ke papan klip").clicked() {
                let t: Vec<String> = self.kanvas.riwayat_ukur.iter().map(|(a, n)| format!("{a}: {}", n.replace('\n', "; "))).collect();
                ui.ctx().copy_text(t.join("\n"));
            }
        });
        egui::ScrollArea::vertical().show(ui, |ui| {
            for (a, n) in self.kanvas.riwayat_ukur.iter().rev() {
                ui.label(egui::RichText::new(a).strong());
                ui.label(n);
                ui.add_space(4.0);
            }
        });
    }

    fn jendela(&mut self, ctx: &egui::Context) {
        if let Some((judul, isi)) = self.pesan.clone() {
            let mut buka = true;
            egui::Window::new(judul).collapsible(false).resizable(false).open(&mut buka).show(ctx, |ui| {
                ui.label(isi);
            });
            if !buka {
                self.pesan = None;
            }
        }
        if let Some(f) = self.kanvas.perlu_lisensi.take() {
            self.pesan = Some(("Perlu lisensi".into(), lisensi::pesan_terkunci(&f)));
        }
        let mut tutup_aktivasi = false;
        if let Some(a) = &mut self.aktivasi {
            let mut buka = true;
            egui::Window::new("Aktivasi TELISIK").collapsible(false).resizable(false).open(&mut buka).show(ctx, |ui| {
                ui.label("Nomor mesin komputer ini:");
                ui.horizontal(|ui| {
                    ui.monospace(&a.nomor);
                    if ui.button("Salin").clicked() {
                        ui.ctx().copy_text(a.nomor.clone());
                    }
                });
                ui.label("Kirim nomor mesin ini ke penjual untuk mendapatkan serial.");
                ui.add_space(6.0);
                ui.label("Serial:");
                ui.add(egui::TextEdit::multiline(&mut a.serial).desired_rows(2).desired_width(380.0));
                if ui.button("Aktifkan").clicked() {
                    if lisensi::periksa_serial(&a.serial, &a.nomor) && lisensi::simpan_serial(&a.serial) {
                        self.lisensi = true;
                        a.pesan = "Lisensi aktif. Terima kasih!".into();
                    } else {
                        a.pesan = "Serial tidak cocok untuk komputer ini.".into();
                    }
                }
                if !a.pesan.is_empty() {
                    ui.label(&a.pesan);
                }
            });
            tutup_aktivasi = !buka;
        }
        if tutup_aktivasi {
            self.aktivasi = None;
        }
        if self.pintasan {
            egui::Window::new("Pintasan").open(&mut self.pintasan).show(ctx, |ui| {
                egui::Grid::new("pintasan").striped(true).show(ui, |ui| {
                    for (_, daftar) in ALAT {
                        for a in daftar.iter().filter(|a| !a.alias().is_empty()) {
                            ui.label(a.nama());
                            ui.label(format!("{} lalu Enter/Spasi", a.alias().join(" / ")));
                            ui.end_row();
                        }
                    }
                    for (n, k) in [
                        ("Buka / Simpan", "Ctrl+O / Ctrl+S"),
                        ("Urungkan / Ulangi", "Ctrl+Z / Ctrl+Y"),
                        ("Pilih semua / Hapus", "Ctrl+A / Del"),
                        ("Hapus / Urungkan / Ulangi (baris perintah)", "E / U / REDO"),
                        ("Selesai / Batal", "Enter, Spasi, klik kanan / Esc"),
                        ("Ulangi perintah terakhir", "Enter atau Spasi kosong"),
                        ("Garis: urungkan ruas / tutup", "U / C lalu Enter"),
                        ("Salin (Ctrl+M) / Cermin hapus asli", "Ctrl+M / tahan Ctrl"),
                        ("Zoom semua", "ZE lalu Enter, atau klik ganda roda"),
                        ("Tangkap titik / Grid / Ortho / Snap / Polar", "F3 / F7 / F8 / F9 / F10"),
                        ("Geser tampilan", "seret roda tetikus"),
                        ("Titik tepat", "x,y · @dx,dy · @jarak<sudut · jarak (ke arah kursor)"),
                        ("Arsir: ganti pola / skala", "ketik ANSI31, ANSI37, SOLID, … / angka lalu Enter"),
                        ("Poligon: jumlah sisi", "ketik angka sebelum klik pusat"),
                        ("MText / teks leader: selesai", "Ctrl+Enter"),
                    ] {
                        ui.label(n);
                        ui.label(k);
                        ui.end_row();
                    }
                });
            });
        }
        self.jendela_cari(ctx);
        if self.tanya_tutup {
            egui::Window::new("Simpan perubahan?").collapsible(false).resizable(false).show(ctx, |ui| {
                ui.label("Ada suntingan yang belum disimpan.");
                ui.horizontal(|ui| {
                    if ui.button("Simpan").clicked() {
                        self.tanya_tutup = false;
                        self.simpan(false);
                    }
                    if ui.button("Tutup tanpa menyimpan").clicked() {
                        self.boleh_tutup = true;
                        ctx.send_viewport_cmd(egui::ViewportCommand::Close);
                    }
                    if ui.button("Batal").clicked() {
                        self.tanya_tutup = false;
                    }
                });
            });
        }
    }

    fn jendela_cari(&mut self, ctx: &egui::Context) {
        let (Some(q), Some(d)) = (&mut self.cari, &mut self.dimuat) else { return };
        let mut buka = true;
        let mut ke: Option<usize> = None;
        egui::Window::new("Cari teks").open(&mut buka).default_width(320.0).show(ctx, |ui| {
            ui.text_edit_singleline(q).request_focus();
            let kunci = q.to_lowercase();
            if kunci.is_empty() {
                return;
            }
            let temuan: Vec<(usize, &str)> = d
                .gambar
                .objek
                .iter()
                .filter(|o| d.gambar.info[o.entitas as usize].tampil())
                .filter_map(|o| match &o.bentuk {
                    Bentuk::Teks { isi, .. } if isi.to_lowercase().contains(&kunci) => Some((o.entitas as usize, isi.as_str())),
                    _ => None,
                })
                .collect();
            ui.label(format!("{} ditemukan", temuan.len()));
            egui::ScrollArea::vertical().max_height(320.0).show(ui, |ui| {
                for (e, isi) in temuan.iter().take(300) {
                    if ui.selectable_label(false, *isi).clicked() {
                        ke = Some(*e);
                    }
                }
            });
        });
        if let Some(e) = ke {
            self.kanvas.pilihan = vec![e];
            let u = self.kanvas.ukuran;
            self.kanvas.zoom_pilihan(d, u);
        }
        if !buka {
            self.cari = None;
        }
    }
}

impl eframe::App for Aplikasi {
    fn ui(&mut self, ui: &mut egui::Ui, _frame: &mut eframe::Frame) {
        let ctx = ui.ctx().clone();
        self.kanvas.lisensi = self.lisensi;

        // Hasil pemuatan dari thread latar
        if let Some((_, terima)) = &self.memuat {
            if let Ok(hasil) = terima.try_recv() {
                match hasil {
                    Ok(d) => {
                        if let Some(f) = d.jalur.parent() {
                            setelan::atur_teks("folderTerakhir", &f.to_string_lossy());
                        }
                        catat_berkas_terakhir(&d.jalur);
                        self.kanvas.baru_dimuat(&d);
                        let mut d = d;
                        d.berubah = true; // perbarui judul jendela
                        self.dimuat = Some(d);
                        self.tanya_tutup = false;
                    }
                    Err(e) => self.pesan = Some(("Tidak dapat membuka".into(), e)),
                }
                self.memuat = None;
            } else {
                ctx.request_repaint_after(std::time::Duration::from_millis(100));
            }
        }
        if let Some(d) = &mut self.dimuat {
            if std::mem::take(&mut d.berubah) || ctx.cumulative_frame_nr() % 30 == 0 {
                ctx.send_viewport_cmd(egui::ViewportCommand::Title(self.judul()));
            }
        }
        // Tutup jendela: tanya dulu bila ada suntingan
        if ctx.input(|i| i.viewport().close_requested()) && !self.boleh_tutup && self.ada_perubahan() {
            ctx.send_viewport_cmd(egui::ViewportCommand::CancelClose);
            self.tanya_tutup = true;
        }
        // Berkas yang diseret ke jendela
        if let Some(j) = ctx.input(|i| i.raw.dropped_files.first().map(|f| f.path().to_path_buf()).filter(|p| !p.as_os_str().is_empty())) {
            self.buka(j);
        }
        let tekan = |k| ctx.input_mut(|i| i.consume_key(egui::Modifiers::COMMAND, k));
        if tekan(egui::Key::O) {
            self.pilih_berkas();
        }
        if tekan(egui::Key::S) {
            self.simpan(false);
        }
        if tekan(egui::Key::F) && self.dimuat.is_some() {
            self.cari = Some(String::new());
        }
        if ctx.input_mut(|i| i.consume_key(egui::Modifiers::NONE, egui::Key::F1)) {
            self.pintasan = true;
        }

        egui::Panel::top("menu").show(ui, |ui| {
            self.menu(ui);
            self.bilah_alat(ui);
            if let Some((j, _)) = &self.memuat {
                ui.horizontal(|ui| {
                    ui.spinner();
                    ui.label(format!("Membuka {}…", j.file_name().unwrap_or_default().to_string_lossy()));
                });
            }
        });

        egui::Panel::bottom("status").show(ui, |ui| {
            ui.horizontal(|ui| match &self.dimuat {
                Some(d) => {
                    ui.label(self.kanvas.petunjuk(Some(d)));
                    ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                        // Tombol mode seperti bilah status AutoCAD
                        let t = &mut self.kanvas.tangkap;
                        let mut ubah = false;
                        for (nama, f) in [("POLAR", &mut t.polar), ("ORTHO", &mut t.ortho), ("OSNAP", &mut t.aktif), ("GRID", &mut t.grid), ("SNAP", &mut t.snap)] {
                            ubah |= ui.selectable_label(*f, egui::RichText::new(nama).small()).clicked().then(|| *f = !*f).is_some();
                        }
                        if ubah {
                            t.simpan();
                        }
                        ui.separator();
                        let g = &d.gambar;
                        ui.label(egui::RichText::new(format!(
                            "{} · {} · entitas {} · dilewati {} · muat {} ms · gambar {:.1} ms",
                            g.jenis,
                            inti::satuan::nama(g.satuan),
                            g.entitas,
                            g.jumlah_dilewati(),
                            d.waktu_muat_ms,
                            self.kanvas.waktu_gambar_ms
                        ))
                        .weak());
                        if !self.lisensi {
                            ui.label(egui::RichText::new("Versi gratis: buka dan ukur").color(Color32::from_rgb(0xe0, 0xa0, 0x30)));
                        }
                    });
                }
                None => {
                    ui.label("Buka berkas DWG atau DXF (Ctrl+O), atau seret berkasnya ke jendela ini.");
                }
            });
        });

        if let Some(d) = &mut self.dimuat {
            let mut pilih_lapisan = None;
            egui::Panel::left("lapisan").resizable(true).default_size(200.0).show(ui, |ui| {
                ui.heading("Lapisan");
                ui.horizontal(|ui| {
                    if ui.small_button("Semua hidup").clicked() {
                        d.gambar.lapisan.iter_mut().for_each(|l| l.tampil = true);
                    }
                    if ui.small_button("Semua mati").clicked() {
                        d.gambar.lapisan.iter_mut().for_each(|l| l.tampil = false);
                    }
                });
                egui::ScrollArea::vertical().show(ui, |ui| {
                    for (i, l) in d.gambar.lapisan.iter_mut().enumerate() {
                        ui.horizontal(|ui| {
                            let (r, _) = ui.allocate_exact_size(Vec2::splat(12.0), Sense::hover());
                            ui.painter().rect_filled(r, 2.0, Color32::from_rgb(l.warna[0], l.warna[1], l.warna[2]));
                            let aktif = i == self.kanvas.lapisan_aktif;
                            let teks = if aktif { egui::RichText::new(&l.nama).strong() } else { egui::RichText::new(&l.nama) };
                            ui.checkbox(&mut l.tampil, teks).context_menu(|ui| {
                                if ui.button("Jadikan lapisan aktif").clicked() {
                                    self.kanvas.lapisan_aktif = i;
                                }
                                if ui.button("Pilih semua objeknya").clicked() {
                                    pilih_lapisan = Some(i);
                                }
                            });
                        });
                    }
                });
            });
            if let Some(i) = pilih_lapisan {
                self.kanvas.pilih_lapisan(d, i);
            }
        }
        egui::Panel::right("info").resizable(true).default_size(220.0).show(ui, |ui| self.panel_info(ui));

        egui::CentralPanel::default().show(ui, |ui| match &mut self.dimuat {
            Some(d) => self.kanvas.tampil(ui, d),
            None => {
                ui.centered_and_justified(|ui| {
                    if ui.button("Buka gambar…").clicked() {
                        self.pilih_berkas();
                    }
                });
            }
        });
        if let Some(d) = &mut self.dimuat {
            self.kanvas.dialog_teks(&ctx, d);
            self.kanvas.dialog_array(&ctx, d);
            self.kanvas.dialog_mteks(&ctx, d);
            self.kanvas.dialog_blok(&ctx, d);
            if std::mem::take(&mut self.kanvas.terapkan_jenis_garis) {
                self.kanvas.jenis_garis_pilihan(d);
            }
        }
        self.jendela(&ctx);
    }
}

/// Daftar berkas terakhir (dipakai bersama versi C++).
fn catat_berkas_terakhir(j: &Path) {
    let s = j.to_string_lossy().replace('\\', "/");
    let mut daftar = setelan::daftar("berkasTerakhir");
    daftar.retain(|x| x.replace('\\', "/") != s);
    daftar.insert(0, s);
    daftar.truncate(10);
    setelan::atur_daftar("berkasTerakhir", &daftar);
}
