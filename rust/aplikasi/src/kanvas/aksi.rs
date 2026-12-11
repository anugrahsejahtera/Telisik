//! Masukan dan gambar kanvas: klik, pintasan, ketikan angka, pratinjau, dan dialog teks.

use super::{Alat, JenisGrip, JenisTangkap, Kanvas, TeksTunda, TOL_PIKSEL};
use crate::Dimuat;
use eframe::egui::{self, Color32, Key, Modifiers, PointerButton, Pos2, Rect, Sense, Shape, Stroke, Vec2};
use inti::gambar::Geo;
use inti::geometri::{busur_tiga_titik, keliling_poligon, luas_poligon, panjang, titik_busur, Ubah};
use inti::sunting::{geo_kini, EntitasBaru, Riwayat};
use inti::{satuan, Bentuk, Titik};
use std::time::Instant;

pub fn segarkan_kotak(d: &mut Dimuat) {
    d.kotak = d.gambar.objek.iter().map(|o| o.bentuk.kotak()).collect();
    d.berubah = true;
}

impl Kanvas {
    fn ke_layar(&self, rect: Rect, p: Titik) -> Pos2 {
        Pos2::new(
            (rect.center().x as f64 + (p[0] - self.pusat[0]) * self.skala) as f32,
            (rect.center().y as f64 - (p[1] - self.pusat[1]) * self.skala) as f32,
        )
    }

    fn ke_dunia(&self, rect: Rect, p: Pos2) -> Titik {
        [self.pusat[0] + (p.x - rect.center().x) as f64 / self.skala, self.pusat[1] - (p.y - rect.center().y) as f64 / self.skala]
    }

    /// Siapkan kanvas untuk gambar yang baru dibuka.
    pub fn baru_dimuat(&mut self, d: &Dimuat) {
        self.pilihan.clear();
        self.atur_alat(Alat::Pilih);
        self.perlu_pas = true;
        self.hasil = None;
        self.lapisan_aktif = d.gambar.lapisan.iter().position(|l| l.nama == "0").unwrap_or(0);
    }

    pub(super) fn boleh_sunting(&mut self, fitur: &str) -> bool {
        if !self.lisensi {
            self.perlu_lisensi = Some(fitur.into());
        }
        self.lisensi
    }

    /// Menjalankan satu operasi suntingan lalu memperbarui kotak batas.
    pub(super) fn jalankan(&mut self, d: &mut Dimuat, f: impl FnOnce(&mut Riwayat, &mut inti::Gambar)) {
        f(&mut d.riwayat, &mut d.gambar);
        segarkan_kotak(d);
    }

    pub fn hapus_pilihan(&mut self, d: &mut Dimuat) {
        if self.pilihan.is_empty() || !self.boleh_sunting("Hapus") {
            return;
        }
        let p = std::mem::take(&mut self.pilihan);
        self.jalankan(d, |r, g| r.hapus(g, &p));
    }

    pub fn urungkan(&mut self, d: &mut Dimuat) {
        if d.riwayat.urungkan(&mut d.gambar) {
            self.pilihan.retain(|&e| e < d.gambar.info.len());
            segarkan_kotak(d);
        }
    }

    pub fn ulangi(&mut self, d: &mut Dimuat) {
        if d.riwayat.ulangi(&mut d.gambar) {
            segarkan_kotak(d);
        }
    }

    fn pintasan(&mut self, ctx: &egui::Context, d: &mut Dimuat) {
        let tekan = |m: Modifiers, k: Key| ctx.input_mut(|i| i.consume_key(m, k));
        if tekan(Modifiers::COMMAND, Key::A) {
            self.pilih_semua(d);
        }
        if tekan(Modifiers::COMMAND, Key::Z) {
            self.urungkan(d);
        }
        if tekan(Modifiers::COMMAND, Key::Y) {
            self.ulangi(d);
        }
        if tekan(Modifiers::COMMAND, Key::M) {
            self.atur_alat(Alat::Salin);
        }
        let n = Modifiers::NONE;
        if tekan(n, Key::Escape) {
            self.batal();
            self.pesan.clear();
        }
        if tekan(n, Key::Delete) {
            self.hapus_pilihan(d);
        }
        // Enter dan Spasi menjalankan baris perintah, seperti AutoCAD
        if tekan(n, Key::Enter) | tekan(n, Key::Space) {
            self.selesai(d);
        }
        let t = &mut self.tangkap;
        let mut ubah = false;
        for (k, f) in [(Key::F3, &mut t.aktif), (Key::F7, &mut t.grid), (Key::F8, &mut t.ortho), (Key::F9, &mut t.snap), (Key::F10, &mut t.polar)] {
            if tekan(n, k) {
                *f = !*f;
                ubah = true;
            }
        }
        if ubah {
            if t.ortho && t.polar {
                t.polar = false; // seperti AutoCAD: ortho dan polar tidak hidup bersamaan
            }
            t.simpan();
        }
        if tekan(n, Key::Backspace) && self.ketikan.pop().is_none() && matches!(self.alat, Alat::Polyline | Alat::Luas) {
            self.titik.pop();
        }
        // Baris perintah: huruf, angka, dan tanda koordinat
        let teks: String = ctx.input(|i| i.events.iter().filter_map(|e| if let egui::Event::Text(t) = e { Some(t.clone()) } else { None }).collect());
        let baru: String = teks.chars().filter(|c| c.is_ascii_alphanumeric() || ".,;-@<".contains(*c)).map(|c| c.to_ascii_uppercase()).collect();
        if !baru.is_empty() {
            self.ketikan.push_str(&baru);
            self.pesan.clear();
        }
    }

    /// Transformasi alat ubah bila titik berikutnya `q`.
    fn ubah_dari(&self, q: Titik) -> Option<Ubah> {
        let t = &self.titik;
        match (self.alat, t.len()) {
            (Alat::Pindah | Alat::Salin, 1) => Some(Ubah::geser(q[0] - t[0][0], q[1] - t[0][1])),
            (Alat::Putar, 1) => Some(Ubah::putar(t[0], (q[1] - t[0][1]).atan2(q[0] - t[0][0]))),
            (Alat::Skala, 2) => {
                let acuan = panjang(t[0], t[1]);
                (acuan > 1e-12).then(|| Ubah::skala(t[0], panjang(t[0], q) / acuan))
            }
            (Alat::Cermin, 1) if panjang(t[0], q) > 1e-12 => Some(Ubah::cermin(t[0], q)),
            _ => None,
        }
    }

    fn terapkan_ubah(&mut self, d: &mut Dimuat, m: Ubah, ctrl: bool) {
        let p = self.pilihan.clone();
        let nama = self.alat.nama();
        match self.alat {
            Alat::Salin => {
                self.jalankan(d, |r, g| {
                    r.salin(g, nama, &p, &m);
                });
                return; // salin berkali-kali dari titik dasar yang sama
            }
            Alat::Cermin if !ctrl => {
                let mut baru = Vec::new();
                self.jalankan(d, |r, g| baru = r.salin(g, nama, &p, &m));
                self.pilihan = baru;
            }
            _ => self.jalankan(d, |r, g| r.ubah(g, nama, &p, &m)),
        }
        self.atur_alat(Alat::Pilih);
    }

    fn tambah(&mut self, d: &mut Dimuat, e: EntitasBaru) {
        if d.gambar.lapisan.is_empty() {
            d.gambar.lapisan.push(inti::Lapisan { nama: "0".into(), warna: [255, 255, 255], tampil: true, pola: 0 });
        }
        self.tambah_banyak(d, vec![e]);
    }

    fn klik(&mut self, d: &mut Dimuat, mentah: Titik, q: Titik, shift: bool, ctrl: bool) {
        // k: koreksi skala gambar (DWG berlabel salah), dikalikan ke setiap hasil ukur
        let (s, k) = (d.gambar.satuan, d.gambar.skala());
        match self.alat {
            Alat::Pilih => {
                if let Some(g) = self.grip.take() {
                    self.jalankan(d, |r, gb| match g.jenis {
                        JenisGrip::Simpul(k) => r.geser_simpul(gb, g.entitas, k, q),
                        JenisGrip::Jari => {
                            if let Geo::Lingkaran { pusat, .. } = geo_kini(&gb.info[g.entitas]) {
                                r.ubah_jari(gb, g.entitas, panjang(pusat, q))
                            }
                        }
                        JenisGrip::Pindah => r.ubah(gb, "Pindah", &[g.entitas], &Ubah::geser(q[0] - g.titik[0], q[1] - g.titik[1])),
                    });
                    return;
                }
                let tol = 6.0 / self.skala;
                if let Some(g) = self.grip_pilihan(d).into_iter().find(|g| panjang(g.titik, mentah) <= tol) {
                    if self.boleh_sunting("Ubah lewat grip") {
                        self.grip = Some(g);
                    }
                    return;
                }
                match self.entitas_di(d, mentah) {
                    Some(e) if shift => match self.pilihan.iter().position(|&x| x == e) {
                        Some(i) => {
                            self.pilihan.remove(i);
                        }
                        None => self.pilihan.push(e),
                    },
                    Some(e) => self.pilihan = vec![e],
                    None if !shift => self.pilihan.clear(),
                    None => {}
                }
            }
            Alat::Geser | Alat::Zoom => {}
            Alat::Meteran => {
                if self.titik.len() >= 2 {
                    self.titik.clear();
                }
                self.titik.push(q);
                if self.titik.len() == 2 {
                    let t = Self::teks_meteran(self.titik[0], self.titik[1], s, k);
                    self.catat_hasil("Meteran", t);
                }
            }
            Alat::Luas => {
                if self.titik.is_empty() && self.tangkapan.is_none() {
                    // Bidang tertutup terkecil yang memuat titik klik
                    let calon = (0..d.gambar.objek.len())
                        .filter(|&i| self.objek_tampil(d, i) && d.gambar.objek[i].bentuk.memuat(mentah))
                        .filter_map(|i| d.gambar.objek[i].bentuk.luas().map(|l| (l, i)))
                        .min_by(|a, b| a.0.total_cmp(&b.0));
                    if let Some((l, i)) = calon {
                        let o = &d.gambar.objek[i];
                        let t = format!("{}\nkeliling {}", satuan::luas(l * k * k, s), satuan::panjang(o.bentuk.panjang() * k, s));
                        self.pilihan = vec![o.entitas as usize];
                        self.catat_hasil("Luas", t);
                        return;
                    }
                }
                self.titik.push(q);
            }
            Alat::Koordinat => {
                let t = format!("X {}\nY {}", satuan::angka(q[0], 3), satuan::angka(q[1], 3));
                self.catat_hasil("Koordinat", t);
            }
            Alat::JariJari | Alat::Diameter | Alat::PanjangBusur => {
                let Some(e) = self.entitas_di(d, mentah) else { return };
                self.pilihan = vec![e];
                let info = &d.gambar.info[e];
                let objek = &d.gambar.objek[info.objek.clone()];
                let r = match geo_kini(info) {
                    Geo::Lingkaran { r, .. } => Some(r),
                    _ => objek.iter().find_map(|o| if let Bentuk::Busur { r, .. } = o.bentuk { Some(r) } else { None }),
                };
                let t = match (self.alat, r) {
                    (Alat::JariJari, Some(r)) => format!("R {}", satuan::panjang(r * k, s)),
                    (Alat::Diameter, Some(r)) => format!("Ø {}", satuan::panjang(2.0 * r * k, s)),
                    (Alat::PanjangBusur, _) => format!("panjang {}", satuan::panjang(objek.iter().map(|o| o.bentuk.panjang()).sum::<f64>() * k, s)),
                    _ => "Bukan lingkaran atau busur.".into(),
                };
                let nama = self.alat.nama();
                self.catat_hasil(nama, t);
            }
            Alat::Sudut => {
                if self.titik.len() >= 3 {
                    self.titik.clear();
                }
                self.titik.push(q);
                if let [a, b, c] = self.titik[..] {
                    let (u, v) = ((b[1] - a[1]).atan2(b[0] - a[0]), (c[1] - a[1]).atan2(c[0] - a[0]));
                    let mut sudut = (v - u).abs().to_degrees() % 360.0;
                    if sudut > 180.0 {
                        sudut = 360.0 - sudut;
                    }
                    self.catat_hasil("Sudut", format!("{}°  (luar {}°)", satuan::angka(sudut, 2), satuan::angka(360.0 - sudut, 2)));
                }
            }
            Alat::Garis => {
                if let Some(&p) = self.titik.last() {
                    if panjang(p, q) > 1e-12 {
                        self.tambah(d, EntitasBaru::Garis(p, q));
                    }
                }
                self.titik.push(q);
            }
            Alat::Polyline => {
                if self.titik.len() >= 2 && panjang(self.titik[0], q) <= TOL_PIKSEL / self.skala {
                    let simpul = std::mem::take(&mut self.titik);
                    self.tambah(d, EntitasBaru::Polyline { simpul, tutup: true });
                } else {
                    self.titik.push(q);
                }
            }
            Alat::Persegi => match self.titik.pop() {
                Some(p) if (q[0] - p[0]).abs() > 1e-12 && (q[1] - p[1]).abs() > 1e-12 => {
                    self.tambah(d, EntitasBaru::Polyline { simpul: vec![p, [q[0], p[1]], q, [p[0], q[1]]], tutup: true });
                }
                Some(_) => {}
                None => self.titik.push(q),
            },
            Alat::Lingkaran => match self.titik.pop() {
                Some(p) if panjang(p, q) > 1e-12 => self.tambah(d, EntitasBaru::Lingkaran { pusat: p, r: panjang(p, q) }),
                Some(_) => {}
                None => self.titik.push(q),
            },
            Alat::Busur => {
                if self.titik.len() == 2 {
                    let (a, b) = (self.titik[0], self.titik[1]);
                    self.titik.clear();
                    if let Some((pusat, r, awal, akhir)) = busur_tiga_titik(a, b, q) {
                        self.tambah(d, EntitasBaru::Busur { pusat, r, awal, akhir });
                    }
                } else {
                    self.titik.push(q);
                }
            }
            Alat::Teks => {
                if self.tinggi_teks <= 0.0 {
                    // shortcut: tinggi awal ±20 piksel layar, dibulatkan ke 1/2/5×10ⁿ
                    let kasar = 20.0 / self.skala;
                    let e = 10f64.powf(kasar.log10().floor());
                    self.tinggi_teks = [1.0, 2.0, 5.0, 10.0].into_iter().map(|k| k * e).find(|v| *v >= kasar * 0.7).unwrap_or(kasar);
                }
                self.teks_tunda = Some(TeksTunda { pos: q, isi: String::new(), tinggi: satuan::angka(self.tinggi_teks, 2).replace('.', "") });
            }
            Alat::Pindah | Alat::Salin | Alat::Putar | Alat::Skala | Alat::Cermin => {
                if self.pilihan.is_empty() {
                    return;
                }
                match self.ubah_dari(q) {
                    Some(m) => self.terapkan_ubah(d, m, ctrl),
                    None => self.titik.push(q),
                }
            }
            a if a.r4() => self.klik_r4(d, mentah, q),
            _ => self.klik_r3(d, mentah, q, shift),
        }
    }

    /// Enter atau klik kanan.
    pub fn selesai(&mut self, d: &mut Dimuat) {
        if !self.ketikan.is_empty() {
            self.terapkan_ketikan(d);
            return;
        }
        if self.selesai_r4(d) {
            return;
        }
        match self.alat {
            Alat::Join | Alat::Explode | Alat::Array if !self.pilihan.is_empty() => self.jalankan_pilihan_r3(d),
            Alat::Polyline if self.titik.len() >= 2 => {
                let simpul = std::mem::take(&mut self.titik);
                self.tambah(d, EntitasBaru::Polyline { simpul, tutup: false });
            }
            Alat::Luas if self.titik.len() >= 3 => {
                let (s, k) = (d.gambar.satuan, d.gambar.skala());
                let t = format!("{}\nkeliling {}", satuan::luas(luas_poligon(&self.titik) * k * k, s), satuan::panjang(keliling_poligon(&self.titik) * k, s));
                self.catat_hasil("Luas", t);
                self.titik.clear();
            }
            Alat::Pilih if self.titik.is_empty() && self.grip.is_none() => {
                // Enter kosong mengulang perintah terakhir
                if let Some(a) = self.perintah_terakhir {
                    self.atur_alat(a);
                }
            }
            _ => self.titik.clear(),
        }
    }

    fn terapkan_ketikan(&mut self, d: &mut Dimuat) {
        let teks = std::mem::take(&mut self.ketikan);
        if teks.starts_with(|c: char| c.is_ascii_alphabetic()) {
            self.jalankan_perintah(d, &teks);
            return;
        }
        let akhir = self.titik.last().copied().or(self.grip.map(|g| g.titik));
        if let Some(q) = urai_titik(&teks, akhir) {
            if self.alat.berbasis_titik() || self.grip.is_some() {
                self.klik(d, q, q, false, false);
            }
            return;
        }
        if let (Ok(v), true) = (teks.parse::<f64>(), matches!(self.alat, Alat::Offset | Alat::Fillet | Alat::Chamfer)) {
            self.nilai_r3(v);
            return;
        }
        if teks.parse::<f64>().is_ok_and(|v| self.nilai_r4(v)) {
            return;
        }
        let (Ok(v), Some(p)) = (teks.parse::<f64>(), self.titik.last().copied()) else {
            self.pesan = format!("Masukan tidak dikenal: {teks}");
            return;
        };
        // Jarak langsung: dari titik terakhir ke arah kursor (ikut ortho/polar)
        let arah = self.arah_kursor.map(|k| [k[0] - p[0], k[1] - p[1]]).filter(|a| a[0].hypot(a[1]) > 1e-12).unwrap_or([1.0, 0.0]);
        let l = arah[0].hypot(arah[1]);
        let sepanjang = [p[0] + arah[0] / l * v, p[1] + arah[1] / l * v];
        match self.alat {
            Alat::Garis | Alat::Polyline | Alat::Pindah | Alat::Salin | Alat::Meteran | Alat::Luas | Alat::Stretch => self.klik(d, sepanjang, sepanjang, false, false),
            Alat::Persegi => {
                let q = [p[0] + v * arah[0].signum(), p[1] + v * arah[1].signum()];
                self.klik(d, q, q, false, false);
            }
            Alat::Lingkaran | Alat::Poligon => self.klik(d, [p[0] + v, p[1]], [p[0] + v, p[1]], false, false),
            Alat::Elips if self.titik.len() == 2 => {
                let (c, a) = (self.titik[0], self.titik[1]);
                let l = panjang(c, a).max(1e-300);
                let q = [c[0] - (a[1] - c[1]) / l * v, c[1] + (a[0] - c[0]) / l * v];
                self.klik(d, q, q, false, false);
            }
            Alat::Elips | Alat::Spline | Alat::Leader | Alat::Arsir | Alat::DimLinear | Alat::DimAligned => self.klik(d, sepanjang, sepanjang, false, false),
            Alat::Putar if self.titik.len() == 1 => self.terapkan_ubah(d, Ubah::putar(p, v.to_radians()), false),
            Alat::Skala if v > 0.0 => {
                let m = Ubah::skala(self.titik[0], v);
                self.terapkan_ubah(d, m, false);
            }
            _ => {}
        }
    }

    /// Perintah huruf dari baris perintah.
    fn jalankan_perintah(&mut self, d: &mut Dimuat, t: &str) {
        let n = self.titik.len();
        match (t, self.alat) {
            ("U", Alat::Garis) if n >= 2 => {
                self.urungkan(d);
                self.titik.pop();
            }
            ("U", Alat::Polyline | Alat::Luas) if n > 0 => {
                self.titik.pop();
            }
            ("C", Alat::Garis) if n >= 3 => {
                let awal = self.titik[0];
                self.klik(d, awal, awal, false, false);
                self.titik.clear();
            }
            ("C", Alat::Polyline) if n >= 3 => {
                let simpul = std::mem::take(&mut self.titik);
                self.tambah(d, EntitasBaru::Polyline { simpul, tutup: true });
            }
            ("U" | "UNDO", _) => self.urungkan(d),
            ("REDO", _) => self.ulangi(d),
            ("E" | "ERASE" | "HAPUS", _) if self.pilihan.is_empty() => self.pesan = "Hapus: pilih objek dulu, lalu ketik E.".into(),
            ("E" | "ERASE" | "HAPUS", _) => self.hapus_pilihan(d),
            ("ZE" | "ZA", _) => self.perlu_pas = true,
            (t, _) if self.perintah_r4(t) => {}
            _ => match Alat::dari_perintah(t) {
                Some(a) => self.atur_alat(a),
                None => self.pesan = format!("Perintah tidak dikenal: {t}"),
            },
        }
    }

    fn warna(&self, w: [u8; 3]) -> Color32 {
        // Di latar terang, warna putih/hampir putih (ACI 7) digambar hitam
        if !self.latar_gelap && w.iter().map(|&c| c as u32).sum::<u32>() > 600 {
            Color32::BLACK
        } else {
            Color32::from_rgb(w[0], w[1], w[2])
        }
    }

    /// `pola`: panjang putus-putus jenis garis (dunia); kosong = utuh.
    #[allow(clippy::too_many_arguments)]
    fn bentuk_layar(&self, ui: &egui::Ui, rect: Rect, b: &Bentuk, warna: Color32, tebal: f32, pola: &[f64], keluar: &mut Vec<Shape>) {
        let garis = Stroke::new(tebal, warna);
        let kl = |p: Titik| self.ke_layar(rect, p);
        let pola_px: Vec<f32> = pola.iter().map(|d| (d * self.skala) as f32).collect();
        match b {
            Bentuk::Garis(p, q) => putus_putus(vec![kl(*p), kl(*q)], &pola_px, garis, keluar),
            Bentuk::Lintasan { titik, tutup } => {
                let mut t: Vec<Pos2> = titik.iter().map(|p| kl(*p)).collect();
                if *tutup && t.len() > 2 {
                    t.push(t[0]);
                }
                putus_putus(t, &pola_px, garis, keluar);
            }
            Bentuk::Busur { pusat: c, r, awal, akhir } => {
                // Jumlah ruas menyesuaikan ukuran busur di layar
                let sapuan = akhir - awal;
                let n = ((r * self.skala).sqrt() * sapuan.abs() * 1.5).clamp(8.0, 720.0) as usize;
                let t = (0..=n).map(|i| kl(titik_busur(*c, *r, awal + sapuan * i as f64 / n as f64))).collect();
                putus_putus(t, &pola_px, garis, keluar);
            }
            Bentuk::Isian(t) => keluar.push(Shape::convex_polygon(t.iter().map(|p| kl(*p)).collect(), warna, Stroke::NONE)),
            Bentuk::Titik(p) => keluar.push(Shape::circle_filled(kl(*p), 1.5 * tebal, warna)),
            Bentuk::Teks { pos, tinggi, sudut, isi } => {
                let px = (tinggi * self.skala) as f32;
                if !(3.0..=400.0).contains(&px) || isi.is_empty() {
                    return; // terlalu kecil untuk dibaca, atau terlalu besar
                }
                let galley = ui.painter().layout_no_wrap(isi.clone(), egui::FontId::proportional(px * 1.35), warna);
                // Titik sisip teks DXF ada di garis dasar kiri; galley egui berpangkal di kiri atas
                let (s, c) = (*sudut as f32).sin_cos();
                let naik = galley.size().y * 0.78;
                let pangkal = kl(*pos) + Vec2::new(-naik * s, -naik * c);
                keluar.push(egui::epaint::TextShape::new(pangkal, galley, warna).with_angle(-*sudut as f32).into());
            }
        }
    }

    /// Menggambar dan menangani masukan kanvas.
    pub fn tampil(&mut self, ui: &mut egui::Ui, d: &mut Dimuat) {
        let (respons, lukis) = ui.allocate_painter(ui.available_size(), Sense::click_and_drag());
        let rect = respons.rect;
        self.ukuran = rect.size();
        let latar = if self.latar_gelap { Color32::from_rgb(0x21, 0x26, 0x2c) } else { Color32::WHITE };
        lukis.rect_filled(rect, 0.0, latar);
        if self.perlu_pas || self.skala <= 0.0 {
            self.pas_layar(d, rect.size());
            self.perlu_pas = false;
            if self.skala <= 0.0 {
                self.skala = 1.0;
            }
        }
        let ctx = ui.ctx().clone();
        if ctx.memory(|m| m.focused().is_none()) && self.teks_tunda.is_none() && self.array_tunda.is_none() && self.mteks_tunda.is_none() && self.blok_tunda.is_none() {
            self.pintasan(&ctx, d);
        }
        if std::mem::take(&mut self.segera) {
            self.jalankan_pilihan_r3(d);
        }
        if self.alat.sunting() && !self.lisensi {
            let a = format!("Alat {}", self.alat.nama());
            self.boleh_sunting(&a);
            self.atur_alat(Alat::Pilih);
        }

        // Navigasi: seret tombol tengah (atau kiri dengan alat Geser), roda = zoom di kursor
        if respons.dragged_by(PointerButton::Middle) || (respons.dragged_by(PointerButton::Primary) && self.alat == Alat::Geser) {
            let g = respons.drag_delta();
            self.pusat[0] -= g.x as f64 / self.skala;
            self.pusat[1] += g.y as f64 / self.skala;
        }
        let mut faktor = 1.0;
        let mut pangkal_zoom = respons.hover_pos();
        if self.alat == Alat::Zoom && respons.dragged_by(PointerButton::Primary) {
            faktor = (-respons.drag_delta().y as f64 / 150.0).exp();
            pangkal_zoom = ctx.input(|i| i.pointer.press_origin());
        }
        if respons.double_clicked_by(PointerButton::Middle) {
            self.pas_layar(d, rect.size());
        }
        if let Some(k) = pangkal_zoom {
            if respons.hovered() {
                let gulir = ui.input(|i| i.smooth_scroll_delta.y);
                faktor *= ui.input(|i| i.zoom_delta()) as f64 * (gulir as f64 / 200.0).exp();
            }
            if (faktor - 1.0).abs() > 1e-6 {
                let sebelum = self.ke_dunia(rect, k);
                self.skala = (self.skala * faktor).clamp(1e-9, 1e9);
                let sesudah = self.ke_dunia(rect, k);
                self.pusat[0] += sebelum[0] - sesudah[0];
                self.pusat[1] += sebelum[1] - sesudah[1];
            }
        }

        let kursor = respons.hover_pos().map(|k| self.ke_dunia(rect, k));
        self.kursor_dunia = kursor.or(self.kursor_dunia);
        let acuan = self.titik.last().copied().or(self.grip.map(|g| g.titik));
        self.tangkapan = match kursor {
            Some(p) if self.alat.berbasis_titik() || self.grip.is_some() => self.cari_tangkapan(d, p, acuan),
            _ => None,
        };
        let q = self.tangkapan.map(|t| t.0).or(kursor);
        if q.is_some() {
            self.arah_kursor = q;
        }

        let (shift, ctrl) = ctx.input(|i| (i.modifiers.shift, i.modifiers.command));
        if respons.clicked_by(PointerButton::Primary) {
            if let (Some(m), Some(q)) = (kursor, q) {
                self.klik(d, m, q, shift, ctrl);
            }
        }
        if respons.clicked_by(PointerButton::Secondary) {
            self.selesai(d);
        }
        // Pilih dengan kotak
        if self.alat == Alat::Pilih && self.grip.is_none() {
            if respons.drag_started_by(PointerButton::Primary) {
                self.seret_kotak = ctx.input(|i| i.pointer.press_origin());
            }
            if respons.drag_stopped_by(PointerButton::Primary) {
                if let (Some(a), Some(z)) = (self.seret_kotak.take(), respons.interact_pointer_pos().or(respons.hover_pos())) {
                    self.pilih_kotak(d, rect, a, z, shift);
                }
            }
        } else {
            self.seret_kotak = None;
        }

        // Grid (F7)
        if self.tangkap.grid {
            let g = self.jarak_grid();
            let (a, z) = self.batas_tampilan();
            let (i0, i1, j0, j1) = ((a[0] / g).ceil() as i64, (z[0] / g).floor() as i64, (a[1] / g).ceil() as i64, (z[1] / g).floor() as i64);
            if (i1 - i0 + 1) * (j1 - j0 + 1) <= 40_000 {
                let w = if self.latar_gelap { Color32::from_gray(80) } else { Color32::from_gray(190) };
                for i in i0..=i1 {
                    for j in j0..=j1 {
                        let c = self.ke_layar(rect, [i as f64 * g, j as f64 * g]);
                        lukis.rect_filled(Rect::from_center_size(c, Vec2::splat(if i % 5 == 0 && j % 5 == 0 { 2.0 } else { 1.0 })), 0.0, w);
                    }
                }
            }
        }

        // Gambar
        let mulai = Instant::now();
        let tampak_a = self.ke_dunia(rect, rect.left_bottom());
        let tampak_z = self.ke_dunia(rect, rect.right_top());
        let lukis = lukis.with_clip_rect(rect);
        let mut bentuk = Vec::new();
        for (i, (a, z)) in d.kotak.iter().enumerate() {
            if z[0] < tampak_a[0] || a[0] > tampak_z[0] || z[1] < tampak_a[1] || a[1] > tampak_z[1] || !self.objek_tampil(d, i) {
                continue;
            }
            let o = &d.gambar.objek[i];
            let warna = self.warna(o.warna);
            // Objek lebih kecil dari satu piksel cukup digambar sebagai titik
            if (z[0] - a[0]).max(z[1] - a[1]) * self.skala < 1.0 && !matches!(o.bentuk, Bentuk::Teks { .. }) {
                bentuk.push(Shape::rect_filled(Rect::from_center_size(self.ke_layar(rect, *a), Vec2::splat(1.0)), 0.0, warna));
                continue;
            }
            let pola = d.gambar.pola.get(o.pola as usize).map(|p| p.as_slice()).unwrap_or(&[]);
            self.bentuk_layar(ui, rect, &o.bentuk, warna, 1.0, pola, &mut bentuk);
        }
        // Sorot pilihan
        let sorot = Color32::from_rgb(0x4d, 0xa3, 0xff);
        for &e in &self.pilihan {
            for i in d.gambar.info[e].objek.clone() {
                if self.objek_tampil(d, i) {
                    self.bentuk_layar(ui, rect, &d.gambar.objek[i].bentuk, sorot, 2.5, &[], &mut bentuk);
                }
            }
        }
        lukis.extend(bentuk);
        self.waktu_gambar_ms = mulai.elapsed().as_secs_f64() * 1000.0;

        // Pratinjau alat
        let bantu = if self.latar_gelap { Color32::from_rgb(0xff, 0xd0, 0x40) } else { Color32::from_rgb(0xc0, 0x60, 0x00) };
        let gb = Stroke::new(1.0, bantu);
        let mut pratinjau = Vec::new();
        let titik_layar: Vec<Pos2> = self.titik.iter().map(|p| self.ke_layar(rect, *p)).collect();
        if titik_layar.len() >= 2 && matches!(self.alat, Alat::Polyline | Alat::Luas | Alat::Meteran | Alat::Sudut) {
            pratinjau.push(Shape::line(titik_layar, gb));
        }
        if let (Some(q), Some(&akhir)) = (q, self.titik.last()) {
            let (ql, al) = (self.ke_layar(rect, q), self.ke_layar(rect, akhir));
            let selesai_ukur = (self.alat == Alat::Meteran && self.titik.len() >= 2) || (self.alat == Alat::Sudut && self.titik.len() >= 3);
            match self.alat {
                Alat::Persegi => pratinjau.push(Shape::rect_stroke(Rect::from_two_pos(al, ql), 0.0, gb, egui::StrokeKind::Middle)),
                Alat::Stretch if self.titik.len() == 1 => {
                    pratinjau.extend(Shape::dashed_line(&[al, Pos2::new(ql.x, al.y), ql, Pos2::new(al.x, ql.y), al], gb, 5.0, 3.0));
                }
                Alat::Stretch if self.titik.len() == 2 => {}
                Alat::Lingkaran => pratinjau.push(Shape::circle_stroke(al, al.distance(ql), gb)),
                Alat::Busur if self.titik.len() == 2 => {
                    if let Some((c, r, a, z)) = busur_tiga_titik(self.titik[0], self.titik[1], q) {
                        self.bentuk_layar(ui, rect, &Bentuk::Busur { pusat: c, r, awal: a, akhir: z }, bantu, 1.0, &[], &mut pratinjau);
                    }
                }
                Alat::Sudut if self.titik.len() == 2 => pratinjau.push(Shape::line_segment([self.ke_layar(rect, self.titik[0]), ql], gb)),
                _ if selesai_ukur => {}
                _ if self.alat.berbasis_titik() => pratinjau.push(Shape::line_segment([al, ql], gb)),
                _ => {}
            }
            if self.alat.r4() {
                for b in self.pratinjau_r4(d, q) {
                    self.bentuk_layar(ui, rect, &b, bantu, 1.0, &[], &mut pratinjau);
                }
            }
            if let Some(m) = self.ubah_dari(q) {
                for &e in self.pilihan.iter().take(500) {
                    for i in d.gambar.info[e].objek.clone() {
                        self.bentuk_layar(ui, rect, &d.gambar.objek[i].bentuk.diubah(&m), bantu, 1.0, &[], &mut pratinjau);
                    }
                }
            }
        }
        if let (Some(g), Some(q)) = (self.grip, q) {
            pratinjau.push(Shape::line_segment([self.ke_layar(rect, g.titik), self.ke_layar(rect, q)], gb));
        }
        // Grip
        if self.alat == Alat::Pilih {
            for g in self.grip_pilihan(d) {
                let r = Rect::from_center_size(self.ke_layar(rect, g.titik), Vec2::splat(7.0));
                let aktif = self.grip.is_some_and(|x| x.entitas == g.entitas && x.jenis == g.jenis);
                pratinjau.push(Shape::rect_filled(r, 0.0, if aktif { Color32::RED } else { sorot }));
            }
        }
        // Kotak pilih: kiri→kanan biru (masuk penuh), kanan→kiri hijau (tersentuh)
        if let (Some(a), Some(z)) = (self.seret_kotak, respons.hover_pos()) {
            let r = Rect::from_two_pos(a, z);
            let (w, isi) = if z.x >= a.x {
                (Color32::from_rgb(0x4d, 0xa3, 0xff), Color32::from_rgba_unmultiplied(0x4d, 0xa3, 0xff, 40))
            } else {
                (Color32::from_rgb(0x40, 0xd0, 0x60), Color32::from_rgba_unmultiplied(0x40, 0xd0, 0x60, 40))
            };
            pratinjau.push(Shape::rect_filled(r, 0.0, isi));
            pratinjau.push(Shape::rect_stroke(r, 0.0, Stroke::new(1.0, w), egui::StrokeKind::Middle));
        }
        lukis.extend(pratinjau);
        // Penanda tangkap titik
        if let Some((p, j)) = self.tangkapan {
            let c = self.ke_layar(rect, p);
            let w = Color32::from_rgb(0x30, 0xe0, 0x50);
            let st = Stroke::new(1.5, w);
            let nama = match j {
                JenisTangkap::Ujung => {
                    lukis.rect_stroke(Rect::from_center_size(c, Vec2::splat(10.0)), 0.0, st, egui::StrokeKind::Middle);
                    "ujung"
                }
                JenisTangkap::Tengah => {
                    lukis.add(Shape::closed_line(vec![c + Vec2::new(0.0, -6.0), c + Vec2::new(6.0, 5.0), c + Vec2::new(-6.0, 5.0)], st));
                    "tengah"
                }
                JenisTangkap::Pusat => {
                    lukis.circle_stroke(c, 6.0, st);
                    "pusat"
                }
                JenisTangkap::Sisip => {
                    lukis.line_segment([c - Vec2::splat(5.0), c + Vec2::splat(5.0)], st);
                    lukis.line_segment([c + Vec2::new(-5.0, 5.0), c + Vec2::new(5.0, -5.0)], st);
                    "titik teks"
                }
                JenisTangkap::PadaGaris => {
                    lukis.rect_stroke(Rect::from_center_size(c, Vec2::splat(8.0)), 4.0, st, egui::StrokeKind::Middle);
                    "pada garis"
                }
                JenisTangkap::Potong => {
                    lukis.line_segment([c - Vec2::splat(6.0), c + Vec2::splat(6.0)], st);
                    lukis.line_segment([c + Vec2::new(-6.0, 6.0), c + Vec2::new(6.0, -6.0)], st);
                    "potong"
                }
                JenisTangkap::TegakLurus => {
                    lukis.add(Shape::line(vec![c + Vec2::new(-6.0, -6.0), c + Vec2::new(-6.0, 6.0), c + Vec2::new(6.0, 6.0)], st));
                    lukis.add(Shape::line(vec![c + Vec2::new(-6.0, 0.0), c, c + Vec2::new(0.0, 6.0)], st));
                    "tegak lurus"
                }
                JenisTangkap::Kuadran => {
                    lukis.add(Shape::closed_line(vec![c + Vec2::new(0.0, -7.0), c + Vec2::new(7.0, 0.0), c + Vec2::new(0.0, 7.0), c + Vec2::new(-7.0, 0.0)], st));
                    "kuadran"
                }
                JenisTangkap::Singgung => {
                    lukis.circle_stroke(c, 5.0, st);
                    lukis.line_segment([c + Vec2::new(-7.0, -5.0), c + Vec2::new(7.0, -5.0)], st);
                    "singgung"
                }
                JenisTangkap::Ortho | JenisTangkap::Polar(_) => {
                    if let Some(a) = acuan {
                        lukis.extend(Shape::dashed_line(&[self.ke_layar(rect, a), c], st, 4.0, 4.0));
                    }
                    ""
                }
                JenisTangkap::Grid => {
                    lukis.circle_filled(c, 2.5, w);
                    ""
                }
            };
            let nama = match (j, acuan) {
                (JenisTangkap::Polar(s), Some(a)) => format!("polar {} < {}°", satuan::angka(panjang(a, p), 2), satuan::angka(s, 0)),
                (JenisTangkap::Ortho, Some(a)) => format!("ortho {}", satuan::angka(panjang(a, p), 2)),
                _ => nama.to_string(),
            };
            lukis.text(c + Vec2::new(9.0, 9.0), egui::Align2::LEFT_TOP, nama, egui::FontId::proportional(11.0), w);
        }

        // Koordinat kursor dan hasil ukur terakhir
        let teks_warna = if self.latar_gelap { Color32::LIGHT_GRAY } else { Color32::DARK_GRAY };
        if let Some(k) = q {
            let t = format!("X {}   Y {}", satuan::angka(k[0], 2), satuan::angka(k[1], 2));
            lukis.text(rect.right_bottom() - Vec2::new(8.0, 8.0), egui::Align2::RIGHT_BOTTOM, t, egui::FontId::monospace(12.0), teks_warna);
        }
        let alat_ukur = matches!(self.alat, Alat::Meteran | Alat::Luas | Alat::Koordinat | Alat::JariJari | Alat::Diameter | Alat::Sudut | Alat::PanjangBusur);
        if let (Some((alat, nilai)), true) = (&self.hasil, alat_ukur) {
            let galley = ui.painter().layout_no_wrap(format!("{alat}\n{nilai}"), egui::FontId::proportional(14.0), Color32::WHITE);
            let r = Rect::from_min_size(rect.left_top() + Vec2::splat(10.0), galley.size() + Vec2::splat(12.0));
            lukis.rect_filled(r, 4.0, Color32::from_black_alpha(190));
            lukis.galley(r.min + Vec2::splat(6.0), galley, Color32::WHITE);
        }
    }

    fn pilih_kotak(&mut self, d: &Dimuat, rect: Rect, a: Pos2, z: Pos2, shift: bool) {
        if a.distance(z) < 4.0 {
            return;
        }
        let penuh = z.x >= a.x;
        let (p, q) = (self.ke_dunia(rect, a), self.ke_dunia(rect, z));
        let (lo, hi) = ([p[0].min(q[0]), p[1].min(q[1])], [p[0].max(q[0]), p[1].max(q[1])]);
        let masuk = |k: &(Titik, Titik)| k.0[0] >= lo[0] && k.0[1] >= lo[1] && k.1[0] <= hi[0] && k.1[1] <= hi[1];
        // shortcut: "tersentuh" diuji dengan kotak batas, bukan perpotongan bentuk yang sebenarnya
        let sentuh = |k: &(Titik, Titik)| k.0[0] <= hi[0] && k.1[0] >= lo[0] && k.0[1] <= hi[1] && k.1[1] >= lo[1];
        let hasil: Vec<usize> = (0..d.gambar.info.len())
            .filter(|&e| self.entitas_tampil(d, e))
            .filter(|&e| {
                let r = d.gambar.info[e].objek.clone();
                if penuh {
                    d.kotak[r].iter().all(masuk)
                } else {
                    d.kotak[r].iter().any(sentuh)
                }
            })
            .collect();
        if !shift {
            self.pilihan.clear();
        }
        for e in hasil {
            if !self.pilihan.contains(&e) {
                self.pilihan.push(e);
            }
        }
    }

    /// Dialog isi teks untuk alat Teks.
    pub fn dialog_teks(&mut self, ctx: &egui::Context, d: &mut Dimuat) {
        let Some(t) = &mut self.teks_tunda else { return };
        let (mut ok, mut batal) = (false, false);
        egui::Window::new("Teks baru").collapsible(false).resizable(false).show(ctx, |ui| {
            ui.label("Isi teks:");
            let r = ui.text_edit_singleline(&mut t.isi);
            if !r.has_focus() && !r.lost_focus() {
                r.request_focus();
            }
            ui.horizontal(|ui| {
                ui.label("Tinggi:");
                ui.text_edit_singleline(&mut t.tinggi);
            });
            ui.horizontal(|ui| {
                ok = ui.button("OK").clicked() || ui.input(|i| i.key_pressed(Key::Enter));
                batal = ui.button("Batal").clicked() || ui.input(|i| i.key_pressed(Key::Escape));
            });
        });
        if ok {
            let t = self.teks_tunda.take().unwrap();
            let tinggi = t.tinggi.replace('.', "").replace(',', ".").trim().parse().unwrap_or(self.tinggi_teks);
            if !t.isi.trim().is_empty() && tinggi > 0.0 {
                self.tinggi_teks = tinggi;
                self.tambah(d, EntitasBaru::Teks { pos: t.pos, tinggi, sudut: 0.0, isi: t.isi });
            }
        } else if batal {
            self.teks_tunda = None;
        }
    }
}

/// Garis layar putus-putus menurut pola (piksel; + garis, − celah, 0 titik).
/// Utuh bila pola kosong, terlalu rapat (< 4 piksel), atau terlalu banyak potongan.
fn putus_putus(t: Vec<Pos2>, pola: &[f32], garis: Stroke, keluar: &mut Vec<Shape>) {
    let total: f32 = pola.iter().map(|d| d.abs()).sum();
    let panjang: f32 = t.windows(2).map(|w| w[0].distance(w[1])).sum();
    if pola.is_empty() || total < 4.0 || panjang / total > 5000.0 {
        keluar.push(Shape::line(t, garis));
        return;
    }
    let (mut k, mut sisa) = (0usize, pola[0].abs().max(1.0));
    let mut kini: Vec<Pos2> = vec![t[0]];
    for w in t.windows(2) {
        let (mut a, b) = (w[0], w[1]);
        let mut l = a.distance(b);
        while l > 0.0 {
            let langkah = sisa.min(l);
            let p = a + (b - a) * (langkah / l);
            if pola[k] >= 0.0 {
                kini.push(p);
            }
            a = p;
            l -= langkah;
            sisa -= langkah;
            if sisa <= 1e-3 {
                if pola[k] >= 0.0 && kini.len() >= 2 {
                    keluar.push(Shape::line(std::mem::take(&mut kini), garis));
                }
                kini.clear();
                k = (k + 1) % pola.len();
                sisa = pola[k].abs().max(1.0);
                kini.push(a);
            }
        }
    }
    if pola[k] >= 0.0 && kini.len() >= 2 {
        keluar.push(Shape::line(kini, garis));
    }
}

/// Koordinat yang diketik: `x,y`, `@dx,dy`, `jarak<sudut`, `@jarak<sudut` (titik desimal, sudut derajat).
/// `;` diterima sebagai pemisah selain koma. `@` saja = titik terakhir.
fn urai_titik(teks: &str, akhir: Option<Titik>) -> Option<Titik> {
    let (relatif, isi) = match teks.strip_prefix('@') {
        Some(s) => (true, s),
        None => (false, teks),
    };
    let dasar = if relatif { akhir.unwrap_or([0.0, 0.0]) } else { [0.0, 0.0] };
    if relatif && isi.is_empty() {
        return Some(dasar);
    }
    let v = if let Some((j, s)) = isi.split_once('<') {
        let (j, s): (f64, f64) = (j.parse().ok()?, s.parse().ok()?);
        [j * s.to_radians().cos(), j * s.to_radians().sin()]
    } else {
        let (x, y) = isi.split_once([',', ';'])?;
        [x.parse().ok()?, y.parse().ok()?]
    };
    Some([dasar[0] + v[0], dasar[1] + v[1]])
}

#[cfg(test)]
mod uji {
    use super::urai_titik;

    #[test]
    fn koordinat_ketik() {
        assert_eq!(urai_titik("100,50", Some([5.0, 5.0])), Some([100.0, 50.0]));
        assert_eq!(urai_titik("@100,-50", Some([5.0, 5.0])), Some([105.0, -45.0]));
        assert_eq!(urai_titik("@2.5;1", Some([0.0, 0.0])), Some([2.5, 1.0]));
        let p = urai_titik("@10<90", Some([1.0, 1.0])).unwrap();
        assert!((p[0] - 1.0).abs() < 1e-9 && (p[1] - 11.0).abs() < 1e-9);
        assert_eq!(urai_titik("@", Some([3.0, 4.0])), Some([3.0, 4.0]));
        assert_eq!(urai_titik("250", None), None); // jarak langsung, bukan titik
        assert_eq!(urai_titik("1,2,3", None), None);
    }
}
