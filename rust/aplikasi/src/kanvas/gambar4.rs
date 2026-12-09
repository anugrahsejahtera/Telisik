//! Gambar lanjutan (R4): poligon, elips, spline, MText, arsir, dimensi, leader, blok, sisip, jenis garis.

use super::{Alat, Kanvas, TOL_PIKSEL};
use crate::Dimuat;
use eframe::egui::{self, Key};
use inti::anotasi::{self, GayaDimensi};
use inti::gambar::Geo;
use inti::geometri::{panjang, proyeksi_ruas};
use inti::sunting::{atur_garis, geo_kini, spline_titik, EntitasBaru};
use inti::{satuan, Bentuk, Titik};

/// Dialog teks majemuk (MText) atau teks leader.
pub struct MTeksTunda {
    pub pos: Titik,
    pub lebar: f64,
    pub isi: String,
    pub tinggi: String,
    /// Leader yang menunggu teksnya (simpul).
    pub leader: Option<Vec<Titik>>,
}

/// Dialog Blok (buat: nama) dan Sisip (pilih nama, skala, sudut).
pub struct BlokTunda {
    pub buat: bool,
    pub nama: String,
    pub skala: String,
    pub sudut: String,
}

/// Blok yang siap disisipkan di klik berikutnya.
pub struct SisipSiap {
    pub nama: String,
    pub skala: f64,
    pub sudut: f64,
}

impl Kanvas {
    pub(super) fn petunjuk_r4(&self) -> String {
        let n = self.titik.len();
        match self.alat {
            Alat::Poligon => if n == 0 { format!("Poligon {} sisi: klik titik pusat. Ketik angka untuk jumlah sisi.", self.sisi_poligon) } else { "Poligon: klik sudut (poligon di dalam lingkaran), atau ketik jari-jari lalu Enter.".into() },
            Alat::Elips => ["Elips: klik titik pusat.", "Elips: klik ujung sumbu pertama.", "Elips: klik panjang setengah sumbu kedua, atau ketik lalu Enter."][n.min(2)].into(),
            Alat::Spline => if n < 2 { "Spline: klik titik-titik kendali.".into() } else { "Spline: klik titik berikutnya. Enter = selesai.".into() },
            Alat::MTeks => if n == 0 { "MText: klik sudut kiri atas kotak teks." } else { "MText: klik sudut seberang (menentukan lebar)." }.into(),
            Alat::Arsir => format!(
                "Arsir {} skala {}: klik di dalam polyline tertutup/lingkaran, atau klik titik-titik batas lalu Enter. Ketik nama pola ({}) atau angka skala.",
                self.pola_arsir,
                satuan::angka(self.skala_arsir, 2),
                inti::arsir::POLA.join(", ")
            ),
            Alat::DimLinear | Alat::DimAligned => ["Dimensi: klik titik asal garis bantu pertama.", "Dimensi: klik titik asal garis bantu kedua.", "Dimensi: klik letak garis ukur."][n.min(2)].into(),
            Alat::DimSudut => if self.pilih_awal.is_none() { "Dimensi sudut: klik garis pertama." } else if n == 0 { "Dimensi sudut: klik garis kedua." } else { "Dimensi sudut: klik letak busur ukur." }.into(),
            Alat::DimJari | Alat::DimDiameter => "Dimensi: klik lingkaran atau busur di sisi tempat garis ukur.".into(),
            Alat::Leader => if n < 2 { "Leader: klik ujung panah, lalu titik-titik berikutnya." } else { "Leader: klik titik berikutnya, Enter = selesai lalu isi teks." }.into(),
            Alat::Blok if self.pilihan.is_empty() => "Blok: pilih objek dulu, lalu ketik B.".into(),
            Alat::Blok if self.blok_tunda.is_some() => "Blok: isi nama blok.".into(),
            Alat::Blok => "Blok: klik titik dasar blok.".into(),
            Alat::Sisip => match &self.sisip_siap {
                Some(s) => format!("Sisip {}: klik titik sisip.", s.nama),
                None => "Sisip: pilih blok di dialog.".into(),
            },
            _ => String::new(),
        }
    }

    /// Angka yang diketik pada perintah R4. `true` bila dipakai.
    pub(super) fn nilai_r4(&mut self, v: f64) -> bool {
        match self.alat {
            Alat::Poligon if self.titik.is_empty() && (3.0..=1024.0).contains(&v) => {
                self.sisi_poligon = v as usize;
                self.pesan = format!("Jumlah sisi poligon = {}", self.sisi_poligon);
                true
            }
            Alat::Arsir if v > 0.0 => {
                self.skala_arsir = v;
                self.pesan = format!("Skala arsir = {}", satuan::angka(v, 2));
                true
            }
            _ => false,
        }
    }

    /// Nama pola arsir yang diketik. `true` bila dipakai.
    pub(super) fn perintah_r4(&mut self, t: &str) -> bool {
        if self.alat == Alat::Arsir && inti::arsir::POLA.contains(&t) {
            self.pola_arsir = t.to_string();
            self.pesan = format!("Pola arsir = {t}");
            return true;
        }
        false
    }

    fn gaya(&self, d: &Dimuat) -> GayaDimensi {
        let mut g = d.gambar.gaya_dim.clone();
        if g.teks <= 0.0 || !g.teks.is_finite() {
            // shortcut: tanpa nilai gaya dimensi di kepala berkas, ukuran mengikuti layar (±12 piksel)
            let h = 12.0 / self.skala;
            g = GayaDimensi { teks: h, panah: h, ofset: h / 3.0, lebih: h / 2.0, celah: h / 4.0, ..g };
        }
        g
    }

    /// Entitas baru di lapisan aktif dengan jenis garis aktif (satu langkah urungkan).
    pub(super) fn tambah_banyak(&mut self, d: &mut Dimuat, daftar: Vec<EntitasBaru>) {
        if d.gambar.lapisan.is_empty() {
            d.gambar.lapisan.push(inti::Lapisan { nama: "0".into(), warna: [255, 255, 255], tampil: true, pola: 0 });
        }
        let (nama, lap) = (self.alat.nama(), self.lapisan_aktif.min(d.gambar.lapisan.len() - 1));
        let garis = self.jenis_garis_aktif.clone();
        self.jalankan(d, |r, g| {
            let baru = r.tambah_banyak(g, nama, daftar.into_iter().map(|e| (e, lap)).collect());
            if !garis.eq_ignore_ascii_case("BYLAYER") {
                for i in baru {
                    atur_garis(g, i, &garis);
                }
            }
        });
    }

    /// Batas tertutup terkecil yang memuat titik `p`.
    fn batas_di(&self, d: &Dimuat, p: Titik) -> Option<(Vec<Titik>, usize)> {
        (0..d.gambar.objek.len())
            .filter(|&i| self.objek_tampil(d, i) && d.gambar.objek[i].bentuk.memuat(p))
            .filter_map(|i| d.gambar.objek[i].bentuk.luas().map(|l| (l, i)))
            .min_by(|a, b| a.0.total_cmp(&b.0))
            .and_then(|(_, i)| {
                let t = match &d.gambar.objek[i].bentuk {
                    Bentuk::Lintasan { titik, .. } | Bentuk::Isian(titik) => titik.clone(),
                    Bentuk::Busur { pusat, r, .. } => (0..72).map(|k| inti::geometri::titik_busur(*pusat, *r, k as f64 * std::f64::consts::TAU / 72.0)).collect(),
                    _ => return None,
                };
                Some((t, d.gambar.objek[i].entitas as usize))
            })
    }

    fn poligon(&self, pusat: Titik, sudut: Titik) -> Vec<Titik> {
        let r = panjang(pusat, sudut);
        let a0 = (sudut[1] - pusat[1]).atan2(sudut[0] - pusat[0]);
        let n = self.sisi_poligon.max(3);
        (0..n).map(|k| inti::geometri::titik_busur(pusat, r, a0 + k as f64 * std::f64::consts::TAU / n as f64)).collect()
    }

    fn elips(&self, q: Titik) -> Option<EntitasBaru> {
        let [c, a] = self.titik[..] else { return None };
        let mayor = [a[0] - c[0], a[1] - c[1]];
        let l = mayor[0].hypot(mayor[1]);
        if l < 1e-12 {
            return None;
        }
        let n = [-mayor[1] / l, mayor[0] / l];
        let minor = ((q[0] - c[0]) * n[0] + (q[1] - c[1]) * n[1]).abs();
        if minor < 1e-12 {
            return None;
        }
        // Sumbu mayor DXF harus yang terpanjang
        let (mayor, rasio) = if minor <= l { (mayor, minor / l) } else { ([n[0] * minor, n[1] * minor], l / minor) };
        Some(EntitasBaru::Elips { pusat: c, mayor, rasio, awal: 0.0, akhir: std::f64::consts::TAU })
    }

    fn dimensi_linear(&self, d: &Dimuat, q: Titik) -> Option<EntitasBaru> {
        let [p1, p2] = self.titik[..] else { return None };
        let sudut = (self.alat == Alat::DimLinear).then(|| {
            let m = [(p1[0] + p2[0]) / 2.0, (p1[1] + p2[1]) / 2.0];
            let dx = (q[0] - m[0]).abs() - (p2[0] - p1[0]).abs() / 2.0;
            let dy = (q[1] - m[1]).abs() - (p2[1] - p1[1]).abs() / 2.0;
            if dx > dy { std::f64::consts::FRAC_PI_2 } else { 0.0 }
        });
        anotasi::linear(p1, p2, q, sudut, &self.gaya(d)).map(|x| EntitasBaru::Dimensi(Box::new(x)))
    }

    /// Garis lurus (LINE atau ruas polyline) di dekat titik klik.
    fn garis_di(&self, d: &Dimuat, p: Titik) -> Option<(Titik, Titik)> {
        let tol = TOL_PIKSEL / self.skala;
        let e = self.entitas_di(d, p)?;
        let Geo::Simpul { v, tutup } = geo_kini(&d.gambar.info[e]) else { return None };
        let t: Vec<Titik> = v.iter().map(|x| x.0).collect();
        let hasil = inti::geometri::ruas(&t, tutup).find(|(a, b)| inti::geometri::jarak_ruas(p, *a, *b) <= tol);
        hasil
    }

    fn lingkaran_di(&self, d: &Dimuat, p: Titik) -> Option<(Titik, f64)> {
        let e = self.entitas_di(d, p)?;
        match geo_kini(&d.gambar.info[e]) {
            Geo::Lingkaran { pusat, r, .. } => Some((pusat, r)),
            _ => None,
        }
    }

    pub(super) fn klik_r4(&mut self, d: &mut Dimuat, mentah: Titik, q: Titik) {
        match self.alat {
            Alat::Poligon => match self.titik.pop() {
                Some(c) if panjang(c, q) > 1e-12 => {
                    let simpul = self.poligon(c, q);
                    self.tambah_banyak(d, vec![EntitasBaru::Polyline { simpul, tutup: true }]);
                }
                Some(_) => {}
                None => self.titik.push(q),
            },
            Alat::Elips => {
                if self.titik.len() == 2 {
                    if let Some(e) = self.elips(q) {
                        self.tambah_banyak(d, vec![e]);
                    }
                    self.titik.clear();
                } else {
                    self.titik.push(q);
                }
            }
            Alat::Spline | Alat::Leader => self.titik.push(q),
            Alat::MTeks => match self.titik.pop() {
                Some(p) if (q[0] - p[0]).abs() > 1e-12 => {
                    let pos = [p[0].min(q[0]), p[1].max(q[1])];
                    let h = self.tinggi_awal(d.gambar.gaya_dim.teks);
                    self.mteks_tunda = Some(MTeksTunda { pos, lebar: (q[0] - p[0]).abs(), isi: String::new(), tinggi: satuan::angka(h, 2), leader: None });
                }
                Some(_) => {}
                None => self.titik.push(q),
            },
            Alat::Arsir => {
                if self.titik.is_empty() && self.tangkapan.is_none() {
                    if let Some((batas, e)) = self.batas_di(d, mentah) {
                        let arsir = EntitasBaru::Arsir { batas: vec![batas], pola: self.pola_arsir.clone(), skala: self.skala_arsir, sudut: 0.0 };
                        self.tambah_banyak(d, vec![arsir]);
                        self.pilihan = vec![e];
                        return;
                    }
                }
                self.titik.push(q);
            }
            Alat::DimLinear | Alat::DimAligned => {
                if self.titik.len() == 2 {
                    if let Some(e) = self.dimensi_linear(d, q) {
                        self.tambah_banyak(d, vec![e]);
                    }
                    self.titik.clear();
                } else {
                    self.titik.push(q);
                }
            }
            Alat::DimSudut => {
                let pertama = self.pilih_awal.map(|x| x.1);
                match (pertama, self.titik.first().copied()) {
                    (None, _) => {
                        if self.garis_di(d, mentah).is_some() {
                            self.pilih_awal = Some((0, mentah));
                        }
                    }
                    (Some(_), None) => {
                        if self.garis_di(d, mentah).is_some() {
                            self.titik.push(mentah);
                        }
                    }
                    (Some(k1), Some(k2)) => {
                        let (Some(g1), Some(g2)) = (self.garis_di(d, k1), self.garis_di(d, k2)) else { return };
                        let Some(v) = potong_garis_tak_hingga(g1, g2) else {
                            self.pesan = "Kedua garis sejajar.".into();
                            return;
                        };
                        let (p1, p2) = (proyeksi_ruas(k1, g1.0, g1.1), proyeksi_ruas(k2, g2.0, g2.1));
                        if let Some(x) = anotasi::sudut(v, p1, p2, q, &self.gaya(d)) {
                            self.tambah_banyak(d, vec![EntitasBaru::Dimensi(Box::new(x))]);
                        }
                        self.pilih_awal = None;
                        self.titik.clear();
                    }
                }
            }
            Alat::DimJari | Alat::DimDiameter => {
                let Some((c, r)) = self.lingkaran_di(d, mentah) else { return };
                let g = self.gaya(d);
                let x = if self.alat == Alat::DimJari { anotasi::jari_jari(c, r, mentah, &g) } else { anotasi::diameter(c, r, mentah, &g) };
                if let Some(x) = x {
                    self.tambah_banyak(d, vec![EntitasBaru::Dimensi(Box::new(x))]);
                }
            }
            Alat::Blok if !self.pilihan.is_empty() && self.blok_tunda.is_none() => {
                let Some(nama) = self.nama_blok_baru.take() else { return };
                let (p, lap) = (std::mem::take(&mut self.pilihan), self.lapisan_aktif.min(d.gambar.lapisan.len().saturating_sub(1)));
                let mut baru = 0;
                self.jalankan(d, |r, g| baru = r.buat_blok(g, &nama, &p, q, lap));
                self.pilihan = vec![baru];
                self.pesan = format!("Blok {nama} dibuat.");
                self.atur_alat(Alat::Pilih);
            }
            Alat::Sisip => {
                let Some(s) = &self.sisip_siap else { return };
                let e = EntitasBaru::Sisip { nama: s.nama.clone(), pos: q, skala: [s.skala, s.skala], sudut: s.sudut, anggota: Vec::new() };
                self.tambah_banyak(d, vec![e]);
            }
            _ => {}
        }
    }

    fn tinggi_awal(&mut self, dari_berkas: f64) -> f64 {
        if self.tinggi_teks <= 0.0 {
            self.tinggi_teks = if dari_berkas > 0.0 { dari_berkas } else { 20.0 / self.skala };
        }
        self.tinggi_teks
    }

    /// Enter pada perintah R4. `true` bila ditangani.
    pub(super) fn selesai_r4(&mut self, d: &mut Dimuat) -> bool {
        match self.alat {
            Alat::Spline if self.titik.len() >= 2 => {
                let kendali = std::mem::take(&mut self.titik);
                self.tambah_banyak(d, vec![EntitasBaru::Spline { kendali }]);
                true
            }
            Alat::Leader if self.titik.len() >= 2 => {
                let simpul = std::mem::take(&mut self.titik);
                let akhir = *simpul.last().unwrap();
                let h = self.tinggi_awal(d.gambar.gaya_dim.teks);
                self.mteks_tunda = Some(MTeksTunda { pos: akhir, lebar: 0.0, isi: String::new(), tinggi: satuan::angka(h, 2), leader: Some(simpul) });
                true
            }
            Alat::Arsir if self.titik.len() >= 3 => {
                let batas = std::mem::take(&mut self.titik);
                let arsir = EntitasBaru::Arsir { batas: vec![batas], pola: self.pola_arsir.clone(), skala: self.skala_arsir, sudut: 0.0 };
                self.tambah_banyak(d, vec![arsir]);
                true
            }
            _ => false,
        }
    }

    /// Pratinjau alat R4 di posisi kursor `q` (bentuk dunia).
    pub(super) fn pratinjau_r4(&self, d: &Dimuat, q: Titik) -> Vec<Bentuk> {
        let n = self.titik.len();
        let e = match self.alat {
            Alat::Poligon if n == 1 => Some(EntitasBaru::Polyline { simpul: self.poligon(self.titik[0], q), tutup: true }),
            Alat::Elips if n == 2 => self.elips(q),
            Alat::Spline if n >= 1 => {
                let mut k = self.titik.clone();
                k.push(q);
                return vec![Bentuk::Lintasan { titik: spline_titik(&k), tutup: false }];
            }
            Alat::Leader if n >= 1 => {
                let mut k = self.titik.clone();
                k.push(q);
                Some(EntitasBaru::Leader { simpul: k, panah: self.gaya(d).panah, gaya: String::new() })
            }
            Alat::MTeks if n == 1 => {
                let p = self.titik[0];
                return vec![Bentuk::Lintasan { titik: vec![p, [q[0], p[1]], q, [p[0], q[1]]], tutup: true }];
            }
            Alat::Arsir if n >= 1 => {
                let mut k = self.titik.clone();
                k.push(q);
                return vec![Bentuk::Lintasan { titik: k, tutup: true }];
            }
            Alat::DimLinear | Alat::DimAligned if n == 2 => self.dimensi_linear(d, q),
            _ => None,
        };
        if self.alat == Alat::Sisip {
            if let (Some(s), Some(b)) = (&self.sisip_siap, d.gambar.blok.get(&self.sisip_siap.as_ref().map(|s| s.nama.to_uppercase()).unwrap_or_default())) {
                let (sn, cs) = s.sudut.sin_cos();
                let u = inti::geometri::Ubah { a: cs * s.skala, b: -sn * s.skala, c: q[0], d: sn * s.skala, e: cs * s.skala, f: q[1] };
                return b.objek.iter().take(2000).map(|o| o.bentuk.diubah(&u)).collect();
            }
            return Vec::new();
        }
        e.map(|e| e.bentuk()).unwrap_or_default()
    }

    /// Dialog MText / teks leader.
    pub fn dialog_mteks(&mut self, ctx: &egui::Context, d: &mut Dimuat) {
        let Some(t) = &mut self.mteks_tunda else { return };
        let (mut ok, mut batal) = (false, false);
        let judul = if t.leader.is_some() { "Teks leader" } else { "MText" };
        egui::Window::new(judul).collapsible(false).resizable(false).show(ctx, |ui| {
            ui.label("Isi teks (Enter = baris baru):");
            let r = ui.text_edit_multiline(&mut t.isi);
            if !r.has_focus() && !r.lost_focus() {
                r.request_focus();
            }
            ui.horizontal(|ui| {
                ui.label("Tinggi:");
                ui.text_edit_singleline(&mut t.tinggi);
            });
            ui.horizontal(|ui| {
                ok = ui.button("OK").clicked() || ui.input(|i| i.key_pressed(Key::Enter) && i.modifiers.ctrl);
                batal = ui.button("Batal").clicked() || ui.input(|i| i.key_pressed(Key::Escape));
            });
            ui.label(egui::RichText::new("Ctrl+Enter = OK").weak());
        });
        if ok {
            let t = self.mteks_tunda.take().unwrap();
            let tinggi: f64 = t.tinggi.trim().replace(',', ".").parse().unwrap_or(self.tinggi_teks);
            let isi = t.isi.trim_end().to_string();
            let mut daftar = Vec::new();
            if let Some(simpul) = t.leader {
                let gaya = self.gaya(d);
                daftar.push(EntitasBaru::Leader { simpul, panah: gaya.panah, gaya: gaya.nama.clone() });
            }
            if !isi.is_empty() && tinggi > 0.0 {
                self.tinggi_teks = tinggi;
                let lebar = if t.lebar > 0.0 { t.lebar } else { 0.0 };
                // Teks leader: kiri bawah di ujung leader, MText: kiri atas kotak
                let pos = if lebar > 0.0 { [t.pos[0], t.pos[1] - tinggi] } else { [t.pos[0] + tinggi * 0.5, t.pos[1] - tinggi / 2.0] };
                daftar.push(EntitasBaru::MTeks { pos, tinggi, lebar, sudut: 0.0, isi });
            }
            if !daftar.is_empty() {
                self.tambah_banyak(d, daftar);
            }
        } else if batal {
            self.mteks_tunda = None;
        }
    }

    /// Dialog nama blok (B) atau pilih blok (I).
    pub fn dialog_blok(&mut self, ctx: &egui::Context, d: &mut Dimuat) {
        let Some(t) = &mut self.blok_tunda else { return };
        let (mut ok, mut batal) = (false, false);
        let tersedia = d.gambar.blok_tersedia();
        let mut galat = String::new();
        egui::Window::new(if t.buat { "Buat blok" } else { "Sisip blok" }).collapsible(false).resizable(false).show(ctx, |ui| {
            if t.buat {
                ui.label("Nama blok:");
                let r = ui.text_edit_singleline(&mut t.nama);
                if !r.has_focus() && !r.lost_focus() {
                    r.request_focus();
                }
            } else if tersedia.is_empty() {
                ui.label("Gambar ini tidak punya blok bernama.");
            } else {
                if t.nama.is_empty() {
                    t.nama = tersedia[0].clone();
                }
                egui::ComboBox::from_label("Blok").selected_text(t.nama.clone()).show_ui(ui, |ui| {
                    for n in &tersedia {
                        ui.selectable_value(&mut t.nama, n.clone(), n);
                    }
                });
                egui::Grid::new("isi_sisip").show(ui, |ui| {
                    ui.label("Skala:");
                    ui.text_edit_singleline(&mut t.skala);
                    ui.end_row();
                    ui.label("Sudut (°):");
                    ui.text_edit_singleline(&mut t.sudut);
                    ui.end_row();
                });
            }
            ui.horizontal(|ui| {
                ok = ui.button("OK").clicked() || ui.input(|i| i.key_pressed(Key::Enter));
                batal = ui.button("Batal").clicked() || ui.input(|i| i.key_pressed(Key::Escape));
            });
        });
        if batal {
            self.blok_tunda = None;
            self.atur_alat(Alat::Pilih);
            return;
        }
        if !ok {
            return;
        }
        let t = self.blok_tunda.take().unwrap();
        let nama = t.nama.trim().to_string();
        if t.buat {
            let sah = !nama.is_empty() && nama.len() <= 255 && !nama.chars().any(|c| "<>/\\\":;?*|=`,".contains(c));
            if !sah {
                galat = "Nama blok kosong atau memuat tanda yang tidak boleh (< > / \\ \" : ; ? * | = ` ,).".into();
            } else if d.gambar.blok.contains_key(&nama.to_uppercase()) {
                galat = format!("Blok {nama} sudah ada.");
            } else {
                self.nama_blok_baru = Some(nama);
            }
        } else if tersedia.contains(&nama) {
            let angka = |s: &str, bawaan: f64| s.trim().replace(',', ".").parse::<f64>().ok().filter(|v| v.is_finite()).unwrap_or(bawaan);
            let skala = angka(&t.skala, 1.0);
            self.sisip_siap = Some(SisipSiap { nama, skala: if skala == 0.0 { 1.0 } else { skala }, sudut: angka(&t.sudut, 0.0).to_radians() });
        }
        if !galat.is_empty() {
            self.pesan = galat;
            self.blok_tunda = Some(t);
        }
    }

    /// Jenis garis aktif diterapkan ke objek terpilih (satu langkah urungkan).
    pub fn jenis_garis_pilihan(&mut self, d: &mut Dimuat) {
        if self.pilihan.is_empty() || !self.boleh_sunting("Jenis garis") {
            return;
        }
        let (p, nama) = (self.pilihan.clone(), self.jenis_garis_aktif.clone());
        self.jalankan(d, |r, g| r.atur_jenis_garis(g, &p, &nama));
    }

    /// Dipanggil saat alat R4 dipilih: buka dialog yang dibutuhkan.
    pub(super) fn mulai_r4(&mut self) {
        match self.alat {
            Alat::Blok if !self.pilihan.is_empty() => {
                self.nama_blok_baru = None;
                self.blok_tunda = Some(BlokTunda { buat: true, nama: String::new(), skala: "1".into(), sudut: "0".into() });
            }
            Alat::Sisip => {
                self.sisip_siap = None;
                self.blok_tunda = Some(BlokTunda { buat: false, nama: String::new(), skala: "1".into(), sudut: "0".into() });
            }
            _ => {}
        }
    }
}

/// Titik potong dua garis tak hingga.
fn potong_garis_tak_hingga(a: (Titik, Titik), b: (Titik, Titik)) -> Option<Titik> {
    let (d1, d2) = ([a.1[0] - a.0[0], a.1[1] - a.0[1]], [b.1[0] - b.0[0], b.1[1] - b.0[1]]);
    let silang = d1[0] * d2[1] - d1[1] * d2[0];
    if silang.abs() < 1e-12 * d1[0].hypot(d1[1]) * d2[0].hypot(d2[1]) {
        return None;
    }
    let t = ((b.0[0] - a.0[0]) * d2[1] - (b.0[1] - a.0[1]) * d2[0]) / silang;
    Some([a.0[0] + d1[0] * t, a.0[1] + d1[1] * t])
}
