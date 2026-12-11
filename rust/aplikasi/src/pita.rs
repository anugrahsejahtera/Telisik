//! Pita bertab dan tema teal–gading, mengikuti tampilan TELISIK versi C++.

use crate::kanvas::Alat;
use crate::{ikon, Aplikasi};
use eframe::egui::{self, Align2, Color32, CornerRadius, FontId, Rect, Sense, Stroke, StrokeKind, Vec2};
use inti::{pdf, setelan, Bentuk};

pub const TEAL: Color32 = Color32::from_rgb(0x0F, 0x76, 0x6E);
pub const TEAL_TERANG: Color32 = Color32::from_rgb(0x14, 0x95, 0x8A);
pub const GADING: Color32 = Color32::from_rgb(0xFF, 0xFD, 0xF7);
pub const LATAR: Color32 = Color32::from_rgb(0xFB, 0xF8, 0xF0);
pub const KREM: Color32 = Color32::from_rgb(0xF1, 0xEC, 0xDF);
const TEKS: Color32 = Color32::from_rgb(0x1F, 0x29, 0x33);
const TEKS_LEMAH: Color32 = Color32::from_rgb(0x6B, 0x7A, 0x78);
const SOROT: Color32 = Color32::from_rgb(0xE3, 0xF2, 0xEF);
const SOROT_TEPI: Color32 = Color32::from_rgb(0xA8, 0xD5, 0xCF);
const AKTIF: Color32 = Color32::from_rgb(0xCC, 0xE7, 0xE3);
const AKTIF_TEPI: Color32 = Color32::from_rgb(0x5F, 0xB3, 0xAA);
const GARIS: Color32 = Color32::from_rgb(0xE2, 0xDC, 0xCB);

/// Tema terang teal–gading untuk semua widget.
pub fn pasang_tema(ctx: &egui::Context) {
    ctx.set_theme(egui::Theme::Light);
    ctx.style_mut_of(egui::Theme::Light, |s| {
        let v = &mut s.visuals;
        v.panel_fill = LATAR;
        v.window_fill = GADING;
        v.faint_bg_color = Color32::from_rgb(0xF7, 0xF3, 0xE8);
        v.extreme_bg_color = Color32::WHITE;
        v.selection.bg_fill = TEAL;
        v.selection.stroke = Stroke::new(1.0, Color32::WHITE);
        v.hyperlink_color = TEAL;
        v.window_stroke = Stroke::new(1.0, Color32::from_rgb(0xD8, 0xD2, 0xC2));
        v.widgets.noninteractive.bg_stroke = Stroke::new(1.0, GARIS);
        v.widgets.noninteractive.fg_stroke = Stroke::new(1.0, TEKS);
        v.widgets.inactive.weak_bg_fill = GADING;
        v.widgets.inactive.bg_fill = Color32::from_rgb(0xE9, 0xE4, 0xD6);
        v.widgets.inactive.bg_stroke = Stroke::new(1.0, Color32::from_rgb(0xCF, 0xC8, 0xB6));
        v.widgets.inactive.fg_stroke = Stroke::new(1.0, TEKS);
        v.widgets.hovered.weak_bg_fill = SOROT;
        v.widgets.hovered.bg_fill = SOROT;
        v.widgets.hovered.bg_stroke = Stroke::new(1.0, AKTIF_TEPI);
        v.widgets.hovered.fg_stroke = Stroke::new(1.5, TEKS);
        v.widgets.active.weak_bg_fill = AKTIF;
        v.widgets.active.bg_fill = TEAL;
        v.widgets.active.bg_stroke = Stroke::new(1.0, TEAL);
        v.widgets.open.weak_bg_fill = AKTIF;
    });
}

#[derive(Clone, Copy, PartialEq)]
pub enum Aksi {
    Alat(Alat),
    Buka,
    Simpan,
    SimpanSebagai,
    PdfTampil,
    PdfSemua,
    Keluar,
    Urungkan,
    Ulangi,
    PilihSemua,
    Hapus,
    ZoomSemua,
    ZoomPilihan,
    Gelap,
    Dimensi,
    Tangkap,
    Ortho,
    Polar,
    Grid,
    Snap,
    Cari,
    SalinTeks,
    Pintasan,
    Aktivasi,
    Tentang,
}

struct Tombol(Aksi, &'static str, &'static str);
const fn a(x: Alat, ikon: &'static str) -> Tombol {
    Tombol(Aksi::Alat(x), ikon, "")
}
const fn b(x: Aksi, ikon: &'static str, teks: &'static str) -> Tombol {
    Tombol(x, ikon, teks)
}

#[derive(Clone, Copy)]
enum Khusus {
    Tidak,
    Kertas,
    Properti,
    JenisTitik,
}

struct Kelompok(&'static str, &'static [Tombol], &'static [Tombol], Khusus);

use Alat as L;
use Khusus as K;

const HALAMAN: &[(&str, &[Kelompok])] = &[
    (
        "Berkas",
        &[
            Kelompok("Berkas", &[b(Aksi::Buka, "buka", "Buka"), b(Aksi::Simpan, "simpan", "Simpan"), b(Aksi::SimpanSebagai, "simpanSebagai", "Simpan DXF…")], &[], K::Tidak),
            Kelompok("Keluaran", &[b(Aksi::PdfTampil, "pdf", "PDF tampilan"), b(Aksi::PdfSemua, "pdfSemua", "PDF semua")], &[], K::Kertas),
            Kelompok("Aplikasi", &[b(Aksi::Keluar, "keluar", "Keluar")], &[], K::Tidak),
        ],
    ),
    (
        "Beranda",
        &[
            Kelompok("Pilih", &[a(L::Pilih, "pilih")], &[b(Aksi::PilihSemua, "pilihSemua", "Pilih semua"), b(Aksi::Hapus, "hapus", "Hapus")], K::Tidak),
            Kelompok("Riwayat", &[b(Aksi::Urungkan, "urungkan", "Urungkan"), b(Aksi::Ulangi, "ulangi", "Ulangi")], &[], K::Tidak),
            Kelompok(
                "Gambar",
                &[a(L::Garis, "garis"), a(L::Polyline, "pline"), a(L::Lingkaran, "lingkaran")],
                &[a(L::Persegi, "persegi"), a(L::Busur, "busur"), a(L::Elips, "elips"), a(L::Poligon, "poligon"), a(L::Spline, "spline"), a(L::Teks, "teks")],
                K::Tidak,
            ),
            Kelompok("Ubah", &[a(L::Pindah, "pindah"), a(L::Salin, "salin")], &[a(L::Putar, "putar"), a(L::Skala, "skala"), a(L::Cermin, "cermin")], K::Tidak),
            Kelompok("Properti", &[], &[], K::Properti),
        ],
    ),
    (
        "Ubah",
        &[
            Kelompok(
                "Ubah lanjut",
                &[a(L::Offset, "offset"), a(L::Trim, "trim"), a(L::Extend, "extend")],
                &[a(L::Fillet, "fillet"), a(L::Chamfer, "chamfer"), a(L::Break, "break"), a(L::Stretch, "stretch"), a(L::Join, "join"), a(L::Explode, "explode")],
                K::Tidak,
            ),
            Kelompok("Pola", &[a(L::Array, "array")], &[], K::Tidak),
            Kelompok("Blok", &[a(L::Blok, "blok"), a(L::Sisip, "sisip")], &[], K::Tidak),
        ],
    ),
    (
        "Anotasi",
        &[
            Kelompok("Teks", &[a(L::MTeks, "mteks")], &[b(Aksi::Cari, "cariTeks", "Cari teks"), b(Aksi::SalinTeks, "salinTeks", "Salin semua teks")], K::Tidak),
            Kelompok("Dimensi", &[a(L::DimLinear, "linear"), a(L::DimAligned, "sejajar")], &[a(L::DimSudut, "dimSudut"), a(L::DimJari, "dimJari"), a(L::DimDiameter, "dimDiameter")], K::Tidak),
            Kelompok("Penunjuk", &[a(L::Leader, "leader")], &[], K::Tidak),
            Kelompok("Arsir", &[a(L::Arsir, "arsir")], &[], K::Tidak),
        ],
    ),
    (
        "Ukur",
        &[Kelompok(
            "Ukur",
            &[a(L::Meteran, "meteran"), a(L::Luas, "luas")],
            &[a(L::Koordinat, "koordinat"), a(L::JariJari, "jari"), a(L::Diameter, "diameter"), a(L::Sudut, "sudut"), a(L::PanjangBusur, "panjangBusur")],
            K::Tidak,
        )],
    ),
    (
        "Tampilan",
        &[
            Kelompok("Navigasi", &[a(L::Geser, "geser"), a(L::Zoom, "perbesar")], &[b(Aksi::ZoomSemua, "semua", "Zoom semua"), b(Aksi::ZoomPilihan, "zoomPilihan", "Zoom pilihan")], K::Tidak),
            Kelompok("Tampilan", &[b(Aksi::Gelap, "gelap", "Latar gelap"), b(Aksi::Dimensi, "tampilDimensi", "Dimensi")], &[], K::Tidak),
            Kelompok("Inferensi", &[b(Aksi::Tangkap, "tangkap", "Tangkap")], &[b(Aksi::Ortho, "ortho", "Ortho"), b(Aksi::Polar, "polar", "Polar"), b(Aksi::Grid, "grid", "Grid"), b(Aksi::Snap, "snap", "Snap")], K::JenisTitik),
        ],
    ),
    ("Bantuan", &[Kelompok("Bantuan", &[b(Aksi::Pintasan, "pintasan", "Pintasan"), b(Aksi::Tentang, "tentang", "Tentang"), b(Aksi::Aktivasi, "kunci", "Aktivasi")], &[], K::Tidak)]),
];

impl Aplikasi {
    /// (bisa ditekan, sedang aktif)
    fn keadaan(&self, x: Aksi) -> (bool, bool) {
        let ada = self.dimuat.is_some();
        let pilih = !self.kanvas.pilihan.is_empty();
        let t = &self.kanvas.tangkap;
        match x {
            Aksi::Alat(l) => (ada, self.kanvas.alat == l),
            Aksi::Buka | Aksi::Keluar | Aksi::Pintasan | Aksi::Tentang => (true, false),
            Aksi::Aktivasi => (true, self.lisensi),
            Aksi::Simpan | Aksi::SimpanSebagai | Aksi::PdfTampil | Aksi::PdfSemua | Aksi::PilihSemua | Aksi::ZoomSemua | Aksi::Cari | Aksi::SalinTeks => (ada, false),
            Aksi::Urungkan => (self.dimuat.as_ref().is_some_and(|d| d.riwayat.nama_urungkan().is_some()), false),
            Aksi::Ulangi => (self.dimuat.as_ref().is_some_and(|d| d.riwayat.nama_ulangi().is_some()), false),
            Aksi::Hapus | Aksi::ZoomPilihan => (ada && pilih, false),
            Aksi::Gelap => (true, self.kanvas.latar_gelap),
            Aksi::Dimensi => (true, self.kanvas.tampil_dimensi),
            Aksi::Tangkap => (true, t.aktif),
            Aksi::Ortho => (true, t.ortho),
            Aksi::Polar => (true, t.polar),
            Aksi::Grid => (true, t.grid),
            Aksi::Snap => (true, t.snap),
        }
    }

    fn jalankan_aksi(&mut self, ctx: &egui::Context, x: Aksi) {
        let t = &mut self.kanvas.tangkap;
        let mut simpan_tangkap = true;
        match x {
            Aksi::Tangkap => t.aktif = !t.aktif,
            Aksi::Ortho => t.ortho = !t.ortho,
            Aksi::Polar => t.polar = !t.polar,
            Aksi::Grid => t.grid = !t.grid,
            Aksi::Snap => t.snap = !t.snap,
            _ => simpan_tangkap = false,
        }
        if simpan_tangkap {
            t.simpan();
            return;
        }
        match x {
            Aksi::Alat(l) => self.kanvas.atur_alat(l),
            Aksi::Buka => self.pilih_berkas(),
            Aksi::Simpan => self.simpan(false),
            Aksi::SimpanSebagai => self.simpan(true),
            Aksi::PdfTampil => self.ekspor_pdf(true),
            Aksi::PdfSemua => self.ekspor_pdf(false),
            Aksi::Keluar => ctx.send_viewport_cmd(egui::ViewportCommand::Close),
            Aksi::Pintasan => self.pintasan = true,
            Aksi::Aktivasi => self.buka_aktivasi(),
            Aksi::Tentang => {
                self.pesan = Some((
                    "Tentang TELISIK".into(),
                    format!(
                        "TELISIK {} — Anugrah Sejahtera\nPembuka, pengukur, dan penyunting gambar DWG/DXF.\n\ntelisik.exe bebas GPL. Pembacaan DWG lewat telisik-dwg.exe (libdxfrw, GPL v2), sumbernya ikut di folder sumber/.",
                        env!("CARGO_PKG_VERSION")
                    ),
                ))
            }
            Aksi::Gelap => {
                self.kanvas.latar_gelap = !self.kanvas.latar_gelap;
                setelan::atur_bool("latarGelap", self.kanvas.latar_gelap);
            }
            Aksi::Dimensi => self.kanvas.tampil_dimensi = !self.kanvas.tampil_dimensi,
            _ => {}
        }
        let Some(d) = &mut self.dimuat else { return };
        match x {
            Aksi::Urungkan => self.kanvas.urungkan(d),
            Aksi::Ulangi => self.kanvas.ulangi(d),
            Aksi::PilihSemua => self.kanvas.pilih_semua(d),
            Aksi::Hapus => self.kanvas.hapus_pilihan(d),
            Aksi::ZoomSemua => self.kanvas.perlu_pas = true,
            Aksi::ZoomPilihan => {
                let u = self.kanvas.ukuran;
                self.kanvas.zoom_pilihan(d, u);
            }
            Aksi::Cari => self.cari = Some(String::new()),
            Aksi::SalinTeks => {
                let semua: Vec<&str> = d
                    .gambar
                    .objek
                    .iter()
                    .filter(|o| d.gambar.info[o.entitas as usize].tampil())
                    .filter_map(|o| if let Bentuk::Teks { isi, .. } = &o.bentuk { Some(isi.as_str()) } else { None })
                    .collect();
                ctx.copy_text(semua.join("\n"));
                self.pesan = Some(("Teks disalin".into(), format!("{} teks disalin ke papan klip.", semua.len())));
            }
            _ => {}
        }
    }

    fn keterangan(&self, t: &Tombol) -> (String, String) {
        match t.0 {
            Aksi::Alat(l) => {
                let mut tip = l.nama().to_string();
                if !l.alias().is_empty() {
                    tip += &format!("  (ketik {})", l.alias().join(" / "));
                }
                if l.sunting() && !self.lisensi {
                    tip += " — perlu lisensi";
                }
                (l.nama().to_string(), tip)
            }
            _ => (t.2.to_string(), t.2.to_string()),
        }
    }

    /// Tombol pita. `besar`: ikon 30 px dengan teks di bawah; selain itu ikon 16 px dengan teks di samping.
    fn tombol(&mut self, ui: &mut egui::Ui, t: &Tombol, besar: bool) {
        let (bisa, aktif) = self.keadaan(t.0);
        let (teks, tip) = self.keterangan(t);
        let huruf = FontId::proportional(if besar { 11.5 } else { 12.0 });
        let warna_teks = if bisa { TEKS } else { Color32::from_rgb(0xA9, 0xB1, 0xAF) };
        let galley = ui.painter().layout_no_wrap(teks, huruf, warna_teks);
        let ukuran = if besar { Vec2::new((galley.size().x + 10.0).max(58.0), 56.0) } else { Vec2::new(galley.size().x + 30.0, 22.0) };
        let (r, resp) = ui.allocate_exact_size(ukuran, if bisa { Sense::click() } else { Sense::hover() });
        let p = ui.painter();
        let (isi, tepi) = if aktif {
            (AKTIF, AKTIF_TEPI)
        } else if bisa && resp.hovered() {
            (SOROT, SOROT_TEPI)
        } else {
            (Color32::TRANSPARENT, Color32::TRANSPARENT)
        };
        p.rect(r, CornerRadius::same(4), isi, Stroke::new(1.0, tepi), StrokeKind::Inside);
        if besar {
            let ik = Rect::from_min_size(egui::pos2(r.center().x - 15.0, r.min.y + 3.0), Vec2::splat(30.0));
            ikon::gambar(p, ik, t.1, !bisa);
            p.galley(egui::pos2(r.center().x - galley.size().x / 2.0, r.max.y - galley.size().y - 3.0), galley, warna_teks);
        } else {
            let ik = Rect::from_min_size(egui::pos2(r.min.x + 4.0, r.center().y - 8.0), Vec2::splat(16.0));
            ikon::gambar(p, ik, t.1, !bisa);
            p.galley(egui::pos2(r.min.x + 24.0, r.center().y - galley.size().y / 2.0), galley, warna_teks);
        }
        if resp.on_hover_text(tip).clicked() {
            self.jalankan_aksi(ui.ctx(), t.0);
        }
    }

    fn kelompok(&mut self, ui: &mut egui::Ui, k: &Kelompok) {
        ui.vertical(|ui| {
            ui.set_min_height(76.0);
            ui.horizontal_top(|ui| {
                ui.spacing_mut().item_spacing = Vec2::new(1.0, 0.0);
                for t in k.1 {
                    self.tombol(ui, t, true);
                }
                for kolom in k.2.chunks(3) {
                    ui.vertical(|ui| {
                        ui.spacing_mut().item_spacing = Vec2::ZERO;
                        for t in kolom {
                            self.tombol(ui, t, false);
                        }
                    });
                }
                self.khusus(ui, k.3);
            });
            let r = ui.min_rect();
            ui.painter().text(egui::pos2(r.center().x, r.min.y + 70.0), Align2::CENTER_CENTER, k.0, FontId::proportional(10.5), TEKS_LEMAH);
        });
    }

    fn khusus(&mut self, ui: &mut egui::Ui, k: Khusus) {
        match k {
            Khusus::Tidak => {}
            Khusus::Kertas => {
                ui.vertical(|ui| {
                    ui.label(egui::RichText::new("Kertas").color(TEKS_LEMAH).size(11.0));
                    for kt in pdf::Kertas::SEMUA {
                        ui.radio_value(&mut self.kanvas.pdf_kertas, kt, kt.nama());
                    }
                });
                ui.vertical(|ui| {
                    ui.label(egui::RichText::new("Skala").color(TEKS_LEMAH).size(11.0));
                    ui.radio_value(&mut self.kanvas.pdf_skala, None, "Pas kertas");
                    for n in [50, 100, 200] {
                        ui.radio_value(&mut self.kanvas.pdf_skala, Some(n), format!("1:{n}"));
                    }
                });
                ui.vertical(|ui| {
                    ui.label(egui::RichText::new("Warna").color(TEKS_LEMAH).size(11.0));
                    for mw in pdf::ModeWarna::SEMUA {
                        ui.radio_value(&mut self.kanvas.pdf_warna, mw, mw.nama());
                    }
                    ui.checkbox(&mut self.kanvas.pdf_etiket, "Etiket").on_hover_text("Kotak judul, skala, kertas, dan tanggal di kanan bawah (tanpa kop)");
                });
            }
            Khusus::Properti => {
                let Some(d) = &self.dimuat else {
                    ui.label(egui::RichText::new("Buka gambar dulu").color(TEKS_LEMAH));
                    return;
                };
                egui::Grid::new("properti_pita").spacing(Vec2::new(6.0, 3.0)).show(ui, |ui| {
                    ui.label("Lapisan");
                    let nama = d.gambar.lapisan.get(self.kanvas.lapisan_aktif).map(|l| l.nama.clone()).unwrap_or_default();
                    egui::ComboBox::from_id_salt("lapisan_aktif").width(150.0).selected_text(nama).show_ui(ui, |ui| {
                        for (i, l) in d.gambar.lapisan.iter().enumerate() {
                            ui.selectable_value(&mut self.kanvas.lapisan_aktif, i, &l.nama);
                        }
                    });
                    ui.end_row();
                    ui.label("Jenis garis");
                    let mut pilih = self.kanvas.jenis_garis_aktif.clone();
                    egui::ComboBox::from_id_salt("jenis_garis").width(150.0).selected_text(pilih.clone()).show_ui(ui, |ui| {
                        ui.selectable_value(&mut pilih, "BYLAYER".to_string(), "BYLAYER (ikut lapisan)");
                        for (n, _) in &d.gambar.jenis_garis {
                            if !n.eq_ignore_ascii_case("BYLAYER") && !n.eq_ignore_ascii_case("BYBLOCK") {
                                ui.selectable_value(&mut pilih, n.clone(), n);
                            }
                        }
                    });
                    self.kanvas.jenis_garis_aktif = pilih;
                    ui.end_row();
                    ui.label("");
                    let bisa = !self.kanvas.pilihan.is_empty() && self.lisensi;
                    if ui.add_enabled(bisa, egui::Button::new("Terapkan ke pilihan")).on_hover_text("Jenis garis untuk objek terpilih").clicked() {
                        self.kanvas.terapkan_jenis_garis = true;
                    }
                    ui.end_row();
                });
            }
            Khusus::JenisTitik => {
                ui.menu_button("Jenis titik ▾", |ui| {
                    let t = &mut self.kanvas.tangkap;
                    let mut ubah = false;
                    for (nama, f) in [
                        ("Ujung", &mut t.ujung),
                        ("Tengah", &mut t.tengah),
                        ("Pusat", &mut t.pusat),
                        ("Titik teks", &mut t.sisip),
                        ("Pada garis (terdekat)", &mut t.pada_garis),
                        ("Titik potong", &mut t.potong),
                        ("Tegak lurus", &mut t.tegak_lurus),
                        ("Kuadran", &mut t.kuadran),
                        ("Singgung", &mut t.singgung),
                    ] {
                        ubah |= ui.checkbox(f, nama).changed();
                    }
                    if ubah {
                        t.simpan();
                    }
                });
            }
        }
    }

    /// Pita: bilah tab teal lalu halaman berisi kelompok tombol.
    pub fn pita(&mut self, ui: &mut egui::Ui) {
        ui.spacing_mut().item_spacing.y = 0.0;
        egui::Frame::new().fill(TEAL).show(ui, |ui| {
            ui.set_width(ui.available_width());
            ui.horizontal(|ui| {
                ui.spacing_mut().item_spacing.x = 1.0;
                for (i, (nama, _)) in HALAMAN.iter().enumerate() {
                    let pilih = self.halaman_pita == i;
                    let galley = ui.painter().layout_no_wrap(nama.to_string(), FontId::proportional(13.0), Color32::WHITE);
                    let (r, resp) = ui.allocate_exact_size(Vec2::new(galley.size().x + 32.0, 28.0), Sense::click());
                    let (isi, warna) = if pilih {
                        (GADING, TEAL)
                    } else if resp.hovered() {
                        (TEAL_TERANG, Color32::WHITE)
                    } else {
                        (TEAL, Color32::from_rgb(0xE6, 0xF4, 0xF2))
                    };
                    ui.painter().rect_filled(r, CornerRadius::ZERO, isi);
                    ui.painter().text(r.center(), Align2::CENTER_CENTER, *nama, FontId::proportional(13.0), warna);
                    if resp.clicked() {
                        self.halaman_pita = i;
                    }
                }
                ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                    ui.add_space(8.0);
                    ui.label(egui::RichText::new("TELISIK").color(Color32::WHITE).strong());
                });
            });
        });
        egui::Frame::new().fill(GADING).inner_margin(egui::Margin { left: 4, right: 4, top: 3, bottom: 2 }).show(ui, |ui| {
            ui.set_width(ui.available_width());
            ui.horizontal(|ui| {
                let halaman = HALAMAN[self.halaman_pita.min(HALAMAN.len() - 1)].1;
                for (i, k) in halaman.iter().enumerate() {
                    self.kelompok(ui, k);
                    if i + 1 < halaman.len() {
                        let x = ui.cursor().min.x + 3.0;
                        let y = ui.min_rect().min.y;
                        ui.painter().vline(x, (y + 4.0)..=(y + 72.0), Stroke::new(1.0, GARIS));
                        ui.add_space(7.0);
                    }
                }
            });
        });
        let r = ui.min_rect();
        ui.painter().hline(r.x_range(), r.max.y, Stroke::new(1.0, Color32::from_rgb(0xD8, 0xD2, 0xC2)));
    }
}

/// Untuk jendela pintasan: semua alat yang punya alias, urut sesuai pita.
pub fn alat_pita() -> Vec<Alat> {
    let mut v = Vec::new();
    for (_, kel) in HALAMAN {
        for k in *kel {
            for t in k.1.iter().chain(k.2) {
                if let Aksi::Alat(l) = t.0 {
                    if !v.contains(&l) {
                        v.push(l);
                    }
                }
            }
        }
    }
    v
}
