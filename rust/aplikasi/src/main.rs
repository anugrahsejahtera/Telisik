//! TELISIK (Rust) — tahap R0: buka DXF/DWG, tampilkan, geser, zoom, hidup/matikan lapisan.
#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]

use std::path::PathBuf;
use std::sync::mpsc::{channel, Receiver};
use std::time::Instant;

use eframe::egui::{self, Color32, Pos2, Rect, Sense, Shape, Stroke, Vec2};
use inti::{Bentuk, Gambar, Titik};

fn main() -> eframe::Result {
    let opsi = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default().with_title("TELISIK").with_inner_size([1280.0, 800.0]),
        ..Default::default()
    };
    let awal = std::env::args_os().nth(1).map(PathBuf::from);
    eframe::run_native(
        "TELISIK",
        opsi,
        Box::new(move |_cc| {
            let mut app = Aplikasi::default();
            if let Some(j) = awal {
                app.buka(j);
            }
            Ok(Box::new(app))
        }),
    )
}

/// Gambar yang sudah dimuat beserta kotak batas tiap objek (untuk melewati yang di luar layar).
struct Dimuat {
    jalur: PathBuf,
    gambar: Gambar,
    kotak: Vec<(Titik, Titik)>,
    waktu_muat_ms: u128,
}

#[derive(Default)]
struct Aplikasi {
    dimuat: Option<Dimuat>,
    memuat: Option<(PathBuf, Receiver<Result<Dimuat, String>>)>,
    pesan: Option<String>,
    /// Titik dunia di tengah kanvas, dan piksel per satuan gambar.
    pusat: Titik,
    skala: f64,
    perlu_pas: bool,
    waktu_gambar_ms: f64,
}

impl Aplikasi {
    fn buka(&mut self, jalur: PathBuf) {
        let (kirim, terima) = channel();
        let j = jalur.clone();
        std::thread::spawn(move || {
            let mulai = Instant::now();
            let hasil = inti::baca(&j).map(|gambar| {
                let kotak = gambar.objek.iter().map(|o| kotak_bentuk(&o.bentuk)).collect();
                Dimuat { jalur: j, gambar, kotak, waktu_muat_ms: mulai.elapsed().as_millis() }
            });
            let _ = kirim.send(hasil);
        });
        self.memuat = Some((jalur, terima));
    }

    fn pilih_berkas(&mut self) {
        if let Some(j) = rfd::FileDialog::new()
            .set_title("Buka gambar")
            .add_filter("Gambar DWG/DXF", &["dwg", "dxf", "DWG", "DXF"])
            .pick_file()
        {
            self.buka(j);
        }
    }

    fn pas_layar(&mut self, ukuran: Vec2) {
        let Some(d) = &self.dimuat else { return };
        // Hanya objek di lapisan yang tampil, seperti ZOOM EXTENTS
        let tampak = d.gambar.objek.iter().zip(&d.kotak).filter(|(o, _)| d.gambar.lapisan[o.lapisan].tampil);
        let (a, z) = tampak.fold(([f64::INFINITY; 2], [f64::NEG_INFINITY; 2]), |(a, z), (_, (p, q))| {
            ([a[0].min(p[0]), a[1].min(p[1])], [z[0].max(q[0]), z[1].max(q[1])])
        });
        if !(a[0].is_finite() && z[0].is_finite()) {
            return;
        }
        self.pusat = [(a[0] + z[0]) / 2.0, (a[1] + z[1]) / 2.0];
        let lebar = (z[0] - a[0]).max(1e-9);
        let tinggi = (z[1] - a[1]).max(1e-9);
        self.skala = 0.95 * (ukuran.x as f64 / lebar).min(ukuran.y as f64 / tinggi);
    }
}

impl eframe::App for Aplikasi {
    fn ui(&mut self, ui: &mut egui::Ui, _frame: &mut eframe::Frame) {
        let ctx = ui.ctx().clone();

        // Hasil pemuatan dari thread latar
        if let Some((_, terima)) = &self.memuat {
            if let Ok(hasil) = terima.try_recv() {
                match hasil {
                    Ok(d) => {
                        let nama = d.jalur.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
                        ctx.send_viewport_cmd(egui::ViewportCommand::Title(format!("{nama} — TELISIK")));
                        self.pesan = None;
                        self.dimuat = Some(d);
                        self.perlu_pas = true;
                    }
                    Err(e) => self.pesan = Some(e),
                }
                self.memuat = None;
            } else {
                ctx.request_repaint_after(std::time::Duration::from_millis(100));
            }
        }
        // Berkas yang diseret ke jendela
        if let Some(j) = ctx.input(|i| i.raw.dropped_files.first().map(|f| f.path().to_path_buf()).filter(|p| !p.as_os_str().is_empty())) {
            self.buka(j);
        }
        if ctx.input_mut(|i| i.consume_key(egui::Modifiers::CTRL, egui::Key::O)) {
            self.pilih_berkas();
        }

        egui::Panel::top("menu").show(ui, |ui| {
            ui.horizontal(|ui| {
                if ui.button("Buka…").on_hover_text("Ctrl+O").clicked() {
                    self.pilih_berkas();
                }
                if ui.button("Pas layar").on_hover_text("Klik ganda roda tetikus").clicked() {
                    self.perlu_pas = true;
                }
                if let Some((j, _)) = &self.memuat {
                    ui.spinner();
                    ui.label(format!("Membuka {}…", j.file_name().unwrap_or_default().to_string_lossy()));
                }
            });
        });

        egui::Panel::bottom("status").show(ui, |ui| {
            ui.horizontal(|ui| match &self.dimuat {
                Some(d) => {
                    let g = &d.gambar;
                    ui.label(format!(
                        "{} | entitas {} | objek {} | dilewati {} | muat {} ms | gambar {:.1} ms",
                        g.jenis,
                        g.entitas,
                        g.objek.len(),
                        g.jumlah_dilewati(),
                        d.waktu_muat_ms,
                        self.waktu_gambar_ms
                    ));
                }
                None => {
                    ui.label("Buka berkas DWG atau DXF (Ctrl+O), atau seret berkasnya ke jendela ini.");
                }
            });
        });

        if let Some(d) = &mut self.dimuat {
            egui::Panel::left("lapisan").resizable(true).show(ui, |ui| {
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
                    for l in &mut d.gambar.lapisan {
                        ui.horizontal(|ui| {
                            let (r, _) = ui.allocate_exact_size(Vec2::splat(12.0), Sense::hover());
                            ui.painter().rect_filled(r, 2.0, Color32::from_rgb(l.warna[0], l.warna[1], l.warna[2]));
                            ui.checkbox(&mut l.tampil, &l.nama);
                        });
                    }
                });
            });
        }

        egui::CentralPanel::default().show(ui, |ui| self.kanvas(ui));

        if let Some(p) = self.pesan.clone() {
            let mut buka = true;
            egui::Window::new("Tidak dapat membuka").collapsible(false).resizable(false).open(&mut buka).show(&ctx, |ui| {
                ui.label(p);
            });
            if !buka {
                self.pesan = None;
            }
        }
    }
}

impl Aplikasi {
    fn kanvas(&mut self, ui: &mut egui::Ui) {
        let (respons, lukis) = ui.allocate_painter(ui.available_size(), Sense::click_and_drag());
        let rect = respons.rect;
        lukis.rect_filled(rect, 0.0, Color32::from_rgb(0x21, 0x26, 0x2c));
        if self.dimuat.is_none() {
            return;
        }
        if self.perlu_pas || self.skala <= 0.0 {
            self.pas_layar(rect.size());
            self.perlu_pas = false;
        }

        // Geser: seret tombol kiri atau tengah. Zoom: roda tetikus di posisi kursor.
        if respons.dragged() {
            let g = respons.drag_delta();
            self.pusat[0] -= g.x as f64 / self.skala;
            self.pusat[1] += g.y as f64 / self.skala;
        }
        if respons.double_clicked_by(egui::PointerButton::Middle) {
            self.pas_layar(rect.size());
        }
        if let Some(kursor) = respons.hover_pos() {
            let gulir = ui.input(|i| i.smooth_scroll_delta.y);
            let faktor = ui.input(|i| i.zoom_delta()) as f64 * (gulir as f64 / 200.0).exp();
            if (faktor - 1.0).abs() > 1e-6 {
                let sebelum = ke_dunia(kursor, rect, self.pusat, self.skala);
                self.skala = (self.skala * faktor).clamp(1e-9, 1e9);
                let sesudah = ke_dunia(kursor, rect, self.pusat, self.skala);
                self.pusat[0] += sebelum[0] - sesudah[0];
                self.pusat[1] += sebelum[1] - sesudah[1];
            }
        }

        let mulai = Instant::now();
        let (pusat, skala) = (self.pusat, self.skala);
        let d = self.dimuat.as_ref().unwrap();
        let ke_layar = |p: Titik| -> Pos2 {
            Pos2::new(
                (rect.center().x as f64 + (p[0] - pusat[0]) * skala) as f32,
                (rect.center().y as f64 - (p[1] - pusat[1]) * skala) as f32,
            )
        };
        let tampak_a = ke_dunia(rect.left_bottom(), rect, pusat, skala);
        let tampak_z = ke_dunia(rect.right_top(), rect, pusat, skala);
        let lukis = lukis.with_clip_rect(rect);
        let mut bentuk = Vec::new();
        for (o, (a, z)) in d.gambar.objek.iter().zip(&d.kotak) {
            if !d.gambar.lapisan[o.lapisan].tampil || z[0] < tampak_a[0] || a[0] > tampak_z[0] || z[1] < tampak_a[1] || a[1] > tampak_z[1] {
                continue;
            }
            let warna = Color32::from_rgb(o.warna[0], o.warna[1], o.warna[2]);
            let garis = Stroke::new(1.0, warna);
            // Objek lebih kecil dari satu piksel cukup digambar sebagai titik
            if (z[0] - a[0]).max(z[1] - a[1]) * skala < 1.0 && !matches!(o.bentuk, Bentuk::Teks { .. }) {
                bentuk.push(Shape::rect_filled(Rect::from_center_size(ke_layar(*a), Vec2::splat(1.0)), 0.0, warna));
                continue;
            }
            match &o.bentuk {
                Bentuk::Garis(p, q) => bentuk.push(Shape::line_segment([ke_layar(*p), ke_layar(*q)], garis)),
                Bentuk::Lintasan { titik, tutup } => {
                    let mut t: Vec<Pos2> = titik.iter().map(|p| ke_layar(*p)).collect();
                    if *tutup && t.len() > 2 {
                        t.push(t[0]);
                    }
                    bentuk.push(Shape::line(t, garis));
                }
                Bentuk::Busur { pusat: c, r, awal, akhir } => {
                    // Jumlah ruas menyesuaikan ukuran busur di layar
                    let sapuan = akhir - awal;
                    let n = ((r * skala).sqrt() * sapuan.abs() * 1.5).clamp(8.0, 720.0) as usize;
                    let t = (0..=n)
                        .map(|i| {
                            let s = awal + sapuan * i as f64 / n as f64;
                            ke_layar([c[0] + r * s.cos(), c[1] + r * s.sin()])
                        })
                        .collect();
                    bentuk.push(Shape::line(t, garis));
                }
                Bentuk::Isian(t) => {
                    bentuk.push(Shape::convex_polygon(t.iter().map(|p| ke_layar(*p)).collect(), warna, Stroke::NONE));
                }
                Bentuk::Titik(p) => bentuk.push(Shape::circle_filled(ke_layar(*p), 1.5, warna)),
                Bentuk::Teks { pos, tinggi, sudut, isi } => {
                    let px = (tinggi * skala) as f32;
                    if !(3.0..=400.0).contains(&px) || isi.is_empty() {
                        continue; // terlalu kecil untuk dibaca, atau terlalu besar
                    }
                    let galley = ui.painter().layout_no_wrap(isi.clone(), egui::FontId::proportional(px * 1.35), warna);
                    // Titik sisip teks DXF ada di garis dasar kiri; galley egui berpangkal di kiri atas
                    let (s, c) = (*sudut as f32).sin_cos();
                    let naik = galley.size().y * 0.78;
                    let pangkal = ke_layar(*pos) + Vec2::new(-naik * s, -naik * c);
                    bentuk.push(egui::epaint::TextShape::new(pangkal, galley, warna).with_angle(-*sudut as f32).into());
                }
            }
        }
        lukis.extend(bentuk);
        self.waktu_gambar_ms = mulai.elapsed().as_secs_f64() * 1000.0;

        if let Some(k) = respons.hover_pos() {
            let w = ke_dunia(k, rect, pusat, skala);
            lukis.text(rect.right_bottom() - Vec2::new(8.0, 8.0), egui::Align2::RIGHT_BOTTOM, format!("X {:.2}   Y {:.2}", w[0], w[1]), egui::FontId::monospace(12.0), Color32::LIGHT_GRAY);
        }
    }
}

fn ke_dunia(p: Pos2, rect: Rect, pusat: Titik, skala: f64) -> Titik {
    [pusat[0] + (p.x - rect.center().x) as f64 / skala, pusat[1] - (p.y - rect.center().y) as f64 / skala]
}

fn kotak_bentuk(b: &Bentuk) -> (Titik, Titik) {
    let mut a = [f64::INFINITY; 2];
    let mut z = [f64::NEG_INFINITY; 2];
    let mut tambah = |p: Titik| {
        a = [a[0].min(p[0]), a[1].min(p[1])];
        z = [z[0].max(p[0]), z[1].max(p[1])];
    };
    match b {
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
        // shortcut: kotak teks diperkirakan dari tinggi × jumlah huruf; cukup untuk memotong yang di luar layar
        Bentuk::Teks { pos, tinggi, isi, .. } => {
            let panjang = tinggi * isi.chars().count() as f64;
            tambah([pos[0] - panjang, pos[1] - panjang]);
            tambah([pos[0] + panjang, pos[1] + panjang])
        }
    }
    (a, z)
}
