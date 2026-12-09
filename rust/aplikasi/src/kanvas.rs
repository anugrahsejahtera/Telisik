//! Kanvas: tampilan gambar, navigasi, pilih, tangkap titik, grip, alat ukur, gambar (E2), dan ubah (E3).

use eframe::egui::{Pos2, Vec2};
use inti::geometri::panjang;
use inti::sunting::geo_kini;
use inti::{satuan, setelan, Bentuk, Titik};
use inti::gambar::Geo;

use crate::Dimuat;

mod aksi;

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Alat {
    Pilih,
    Geser,
    Zoom,
    Meteran,
    Luas,
    Koordinat,
    JariJari,
    Diameter,
    Sudut,
    PanjangBusur,
    Garis,
    Polyline,
    Persegi,
    Lingkaran,
    Busur,
    Teks,
    Pindah,
    Salin,
    Putar,
    Skala,
    Cermin,
}

impl Alat {
    pub fn nama(self) -> &'static str {
        match self {
            Alat::Pilih => "Pilih",
            Alat::Geser => "Geser",
            Alat::Zoom => "Zoom",
            Alat::Meteran => "Meteran",
            Alat::Luas => "Luas",
            Alat::Koordinat => "Koordinat",
            Alat::JariJari => "Jari-jari",
            Alat::Diameter => "Diameter",
            Alat::Sudut => "Sudut",
            Alat::PanjangBusur => "Panjang Busur",
            Alat::Garis => "Garis",
            Alat::Polyline => "Polyline",
            Alat::Persegi => "Persegi",
            Alat::Lingkaran => "Lingkaran",
            Alat::Busur => "Busur",
            Alat::Teks => "Teks",
            Alat::Pindah => "Pindah",
            Alat::Salin => "Salin",
            Alat::Putar => "Putar",
            Alat::Skala => "Skala",
            Alat::Cermin => "Cermin",
        }
    }
    pub fn gambar(self) -> bool {
        matches!(self, Alat::Garis | Alat::Polyline | Alat::Persegi | Alat::Lingkaran | Alat::Busur | Alat::Teks)
    }
    pub fn ubah(self) -> bool {
        matches!(self, Alat::Pindah | Alat::Salin | Alat::Putar | Alat::Skala | Alat::Cermin)
    }
    pub fn sunting(self) -> bool {
        self.gambar() || self.ubah()
    }
    /// Alat yang bekerja dengan titik (memakai tangkap titik).
    fn berbasis_titik(self) -> bool {
        matches!(self, Alat::Meteran | Alat::Luas | Alat::Koordinat | Alat::Sudut) || self.sunting()
    }
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum JenisTangkap {
    Ujung,
    Tengah,
    Pusat,
    Sisip,
    PadaGaris,
    Sumbu,
}

pub struct Tangkap {
    pub aktif: bool,
    pub ujung: bool,
    pub tengah: bool,
    pub pusat: bool,
    pub sisip: bool,
    pub pada_garis: bool,
}

impl Tangkap {
    fn muat() -> Tangkap {
        Tangkap {
            aktif: setelan::bool("tangkap/aktif", true),
            ujung: setelan::bool("tangkap/ujung", true),
            tengah: setelan::bool("tangkap/tengah", true),
            pusat: setelan::bool("tangkap/pusat", true),
            sisip: setelan::bool("tangkap/sisip", true),
            pada_garis: setelan::bool("tangkap/padaGaris", true),
        }
    }
    pub fn simpan(&self) {
        setelan::atur_bool("tangkap/aktif", self.aktif);
        setelan::atur_bool("tangkap/ujung", self.ujung);
        setelan::atur_bool("tangkap/tengah", self.tengah);
        setelan::atur_bool("tangkap/pusat", self.pusat);
        setelan::atur_bool("tangkap/sisip", self.sisip);
        setelan::atur_bool("tangkap/padaGaris", self.pada_garis);
    }
}

#[derive(Clone, Copy, PartialEq)]
enum JenisGrip {
    /// Simpul ke-k LINE/LWPOLYLINE.
    Simpul(usize),
    /// Titik kuadran lingkaran/busur: ubah jari-jari.
    Jari,
    /// Pusat/titik sisip: pindahkan entitas.
    Pindah,
}

#[derive(Clone, Copy)]
struct Grip {
    entitas: usize,
    jenis: JenisGrip,
    titik: Titik,
}

/// Teks yang menunggu isian dialog.
pub struct TeksTunda {
    pub pos: Titik,
    pub isi: String,
    pub tinggi: String,
}

pub struct Kanvas {
    pub pusat: Titik,
    pub skala: f64,
    pub perlu_pas: bool,
    pub alat: Alat,
    /// Entitas terpilih (indeks `Gambar::info`).
    pub pilihan: Vec<usize>,
    titik: Vec<Titik>,
    pub ketikan: String,
    pub tangkap: Tangkap,
    tangkapan: Option<(Titik, JenisTangkap)>,
    /// Hasil ukur terakhir (alat, nilai) dan riwayatnya.
    pub hasil: Option<(String, String)>,
    pub riwayat_ukur: Vec<(String, String)>,
    seret_kotak: Option<Pos2>,
    grip: Option<Grip>,
    pub latar_gelap: bool,
    pub tampil_dimensi: bool,
    pub lapisan_aktif: usize,
    pub teks_tunda: Option<TeksTunda>,
    tinggi_teks: f64,
    pub waktu_gambar_ms: f64,
    /// Diisi saat pengguna mencoba fitur berlisensi tanpa serial.
    pub perlu_lisensi: Option<String>,
    /// Lisensi aktif (diisi aplikasi).
    pub lisensi: bool,
    /// Titik kursor terakhir (arah untuk angka yang diketik).
    arah_kursor: Option<Titik>,
    /// Ukuran kanvas pada bingkai terakhir.
    pub ukuran: Vec2,
    pub pdf_kertas: inti::pdf::Kertas,
}

impl Default for Kanvas {
    fn default() -> Self {
        Kanvas {
            pusat: [0.0, 0.0],
            skala: 0.0,
            perlu_pas: true,
            alat: Alat::Pilih,
            pilihan: Vec::new(),
            titik: Vec::new(),
            ketikan: String::new(),
            tangkap: Tangkap::muat(),
            tangkapan: None,
            hasil: None,
            riwayat_ukur: Vec::new(),
            seret_kotak: None,
            grip: None,
            latar_gelap: setelan::bool("latarGelap", true),
            tampil_dimensi: true,
            lapisan_aktif: 0,
            teks_tunda: None,
            tinggi_teks: 0.0,
            waktu_gambar_ms: 0.0,
            perlu_lisensi: None,
            lisensi: false,
            arah_kursor: None,
            ukuran: Vec2::new(800.0, 600.0),
            pdf_kertas: inti::pdf::Kertas::A3,
        }
    }
}

const TOL_PIKSEL: f64 = 8.0;

impl Kanvas {
    pub fn atur_alat(&mut self, alat: Alat) {
        self.alat = alat;
        self.titik.clear();
        self.ketikan.clear();
        self.grip = None;
    }

    pub fn batal(&mut self) {
        if self.grip.take().is_some() {
            return;
        }
        if !self.titik.is_empty() || !self.ketikan.is_empty() {
            self.titik.clear();
            self.ketikan.clear();
        } else if self.alat != Alat::Pilih {
            self.atur_alat(Alat::Pilih);
        } else {
            self.pilihan.clear();
        }
    }

    /// Objek ke-i tampil (lapisan hidup, entitas tidak dihapus, dimensi sesuai pilihan).
    pub fn objek_tampil(&self, d: &Dimuat, i: usize) -> bool {
        let o = &d.gambar.objek[i];
        let info = &d.gambar.info[o.entitas as usize];
        d.gambar.lapisan[o.lapisan].tampil && info.tampil() && (self.tampil_dimensi || info.jenis != "DIMENSION")
    }

    pub fn pas_layar(&mut self, d: &Dimuat, ukuran: Vec2) {
        let (mut a, mut z) = ([f64::INFINITY; 2], [f64::NEG_INFINITY; 2]);
        for (i, (p, q)) in d.kotak.iter().enumerate() {
            if self.objek_tampil(d, i) && p[0].is_finite() && q[0].is_finite() {
                a = [a[0].min(p[0]), a[1].min(p[1])];
                z = [z[0].max(q[0]), z[1].max(q[1])];
            }
        }
        self.pas_kotak(a, z, ukuran);
    }

    fn pas_kotak(&mut self, a: Titik, z: Titik, ukuran: Vec2) {
        if !(a[0].is_finite() && z[0].is_finite()) {
            return;
        }
        self.pusat = [(a[0] + z[0]) / 2.0, (a[1] + z[1]) / 2.0];
        let (l, t) = ((z[0] - a[0]).max(1e-9), (z[1] - a[1]).max(1e-9));
        self.skala = 0.95 * (ukuran.x as f64 / l).min(ukuran.y as f64 / t);
    }

    /// Zoom ke entitas terpilih.
    pub fn zoom_pilihan(&mut self, d: &Dimuat, ukuran: Vec2) {
        let (mut a, mut z) = ([f64::INFINITY; 2], [f64::NEG_INFINITY; 2]);
        for &e in &self.pilihan {
            for (p, q) in &d.kotak[d.gambar.info[e].objek.clone()] {
                a = [a[0].min(p[0]), a[1].min(p[1])];
                z = [z[0].max(q[0]), z[1].max(q[1])];
            }
        }
        let pad = ((z[0] - a[0]).max(z[1] - a[1]) * 0.15).max(1e-6);
        self.pas_kotak([a[0] - pad, a[1] - pad], [z[0] + pad, z[1] + pad], ukuran);
    }

    /// Bagian gambar yang tampak di layar (dunia).
    pub fn batas_tampilan(&self) -> (Titik, Titik) {
        let (w, h) = (self.ukuran.x as f64 / 2.0 / self.skala, self.ukuran.y as f64 / 2.0 / self.skala);
        ([self.pusat[0] - w, self.pusat[1] - h], [self.pusat[0] + w, self.pusat[1] + h])
    }

    pub fn pilih_semua(&mut self, d: &Dimuat) {
        self.pilihan = (0..d.gambar.info.len()).filter(|&e| self.entitas_tampil(d, e)).collect();
    }

    pub fn pilih_lapisan(&mut self, d: &Dimuat, lapisan: usize) {
        self.pilihan = (0..d.gambar.info.len()).filter(|&e| d.gambar.info[e].lapisan == lapisan && self.entitas_tampil(d, e)).collect();
    }

    fn entitas_tampil(&self, d: &Dimuat, e: usize) -> bool {
        let info = &d.gambar.info[e];
        !info.objek.is_empty() && info.objek.clone().any(|i| self.objek_tampil(d, i))
    }

    /// Entitas terdekat dari titik dunia, dalam toleransi.
    fn entitas_di(&self, d: &Dimuat, p: Titik) -> Option<usize> {
        let tol = TOL_PIKSEL / self.skala;
        let mut terbaik: Option<(f64, usize)> = None;
        for (i, (a, z)) in d.kotak.iter().enumerate() {
            if p[0] < a[0] - tol || p[0] > z[0] + tol || p[1] < a[1] - tol || p[1] > z[1] + tol || !self.objek_tampil(d, i) {
                continue;
            }
            let o = &d.gambar.objek[i];
            let j = o.bentuk.jarak(p);
            if j <= tol && terbaik.is_none_or(|(b, _)| j < b) {
                terbaik = Some((j, o.entitas as usize));
            }
        }
        terbaik.map(|(_, e)| e)
    }

    /// Titik tertangkap di sekitar `p` (dunia).
    fn cari_tangkapan(&self, d: &Dimuat, p: Titik, acuan: Option<Titik>) -> Option<(Titik, JenisTangkap)> {
        if !self.tangkap.aktif {
            return None;
        }
        let tol = TOL_PIKSEL * 1.5 / self.skala;
        let mut titik: Option<(f64, Titik, JenisTangkap)> = None;
        let mut garis: Option<(f64, Titik)> = None;
        let mut calon = |q: Titik, j: JenisTangkap| {
            let jarak = panjang(p, q);
            if jarak <= tol && titik.is_none_or(|(b, ..)| jarak < b) {
                titik = Some((jarak, q, j));
            }
        };
        let t = &self.tangkap;
        for (i, (a, z)) in d.kotak.iter().enumerate() {
            if p[0] < a[0] - tol || p[0] > z[0] + tol || p[1] < a[1] - tol || p[1] > z[1] + tol || !self.objek_tampil(d, i) {
                continue;
            }
            let b = &d.gambar.objek[i].bentuk;
            match b {
                Bentuk::Garis(x, y) => {
                    if t.ujung {
                        calon(*x, JenisTangkap::Ujung);
                        calon(*y, JenisTangkap::Ujung);
                    }
                    if t.tengah {
                        calon([(x[0] + y[0]) / 2.0, (x[1] + y[1]) / 2.0], JenisTangkap::Tengah);
                    }
                }
                Bentuk::Lintasan { titik: v, .. } | Bentuk::Isian(v) => {
                    // shortcut: semua titik lintasan dianggap simpul, termasuk titik pecahan busur/spline
                    if t.ujung {
                        v.iter().for_each(|q| calon(*q, JenisTangkap::Ujung));
                    }
                    if t.tengah {
                        let tutup = matches!(b, Bentuk::Isian(_) | Bentuk::Lintasan { tutup: true, .. });
                        inti::geometri::ruas(v, tutup).for_each(|(x, y)| calon([(x[0] + y[0]) / 2.0, (x[1] + y[1]) / 2.0], JenisTangkap::Tengah));
                    }
                }
                Bentuk::Busur { pusat, r, awal, akhir } => {
                    if t.pusat {
                        calon(*pusat, JenisTangkap::Pusat);
                    }
                    if akhir - awal < std::f64::consts::TAU - 1e-9 {
                        if t.ujung {
                            calon(inti::geometri::titik_busur(*pusat, *r, *awal), JenisTangkap::Ujung);
                            calon(inti::geometri::titik_busur(*pusat, *r, *akhir), JenisTangkap::Ujung);
                        }
                        if t.tengah {
                            calon(inti::geometri::titik_busur(*pusat, *r, (awal + akhir) / 2.0), JenisTangkap::Tengah);
                        }
                    }
                }
                Bentuk::Teks { pos, .. } => {
                    if t.sisip {
                        calon(*pos, JenisTangkap::Sisip)
                    }
                }
                Bentuk::Titik(q) => calon(*q, JenisTangkap::Ujung),
            }
            if t.pada_garis {
                if let Some(q) = b.titik_terdekat(p) {
                    let jarak = panjang(p, q);
                    if jarak <= tol && garis.is_none_or(|(g, _)| jarak < g) {
                        garis = Some((jarak, q));
                    }
                }
            }
        }
        if let Some((_, q, j)) = titik {
            return Some((q, j));
        }
        // Sumbu dari titik acuan: datar atau tegak dalam toleransi
        if let Some(r) = acuan {
            let tol_sumbu = TOL_PIKSEL / self.skala;
            if (p[1] - r[1]).abs() < tol_sumbu && garis.is_none() {
                return Some(([p[0], r[1]], JenisTangkap::Sumbu));
            }
            if (p[0] - r[0]).abs() < tol_sumbu && garis.is_none() {
                return Some(([r[0], p[1]], JenisTangkap::Sumbu));
            }
        }
        garis.map(|(_, q)| (q, JenisTangkap::PadaGaris))
    }

    fn grip_pilihan(&self, d: &Dimuat) -> Vec<Grip> {
        let mut g = Vec::new();
        if self.pilihan.len() > 40 {
            return g; // terlalu banyak untuk ditampilkan
        }
        for &e in &self.pilihan {
            match geo_kini(&d.gambar.info[e]) {
                Geo::Simpul { v, .. } => g.extend(v.iter().enumerate().map(|(k, p)| Grip { entitas: e, jenis: JenisGrip::Simpul(k), titik: p.0 })),
                Geo::Lingkaran { pusat, r, awal, akhir } => {
                    g.push(Grip { entitas: e, jenis: JenisGrip::Pindah, titik: pusat });
                    for k in 0..4 {
                        let a = k as f64 * std::f64::consts::FRAC_PI_2;
                        if inti::geometri::sudut_dalam(a, awal, akhir) {
                            g.push(Grip { entitas: e, jenis: JenisGrip::Jari, titik: inti::geometri::titik_busur(pusat, r, a) });
                        }
                    }
                }
                Geo::Sisip(p) => g.push(Grip { entitas: e, jenis: JenisGrip::Pindah, titik: p }),
                Geo::Lain => {}
            }
        }
        g
    }

    fn catat_hasil(&mut self, alat: &str, nilai: String) {
        self.hasil = Some((alat.into(), nilai.clone()));
        self.riwayat_ukur.push((alat.into(), nilai));
        if self.riwayat_ukur.len() > 50 {
            self.riwayat_ukur.remove(0);
        }
    }

    fn teks_meteran(a: Titik, b: Titik, s: i32) -> String {
        let (dx, dy) = (b[0] - a[0], b[1] - a[1]);
        let sudut = dy.atan2(dx).to_degrees().rem_euclid(360.0);
        format!(
            "{}\nΔX {} · ΔY {}\nsudut {}°",
            satuan::panjang(dx.hypot(dy), s),
            satuan::angka(dx.abs(), 2),
            satuan::angka(dy.abs(), 2),
            satuan::angka(sudut, 2)
        )
    }

    /// Petunjuk langkah untuk bilah status.
    pub fn petunjuk(&self, d: Option<&Dimuat>) -> String {
        let n = self.titik.len();
        let lap = " Ketik angka lalu Enter untuk ukuran tepat.";
        let t = match self.alat {
            Alat::Pilih if self.grip.is_some() => "Klik titik tujuan grip. Esc = batal.".into(),
            Alat::Pilih => "Klik objek (Shift = tambah/kurangi). Seret kiri→kanan = yang masuk penuh, kanan→kiri = yang tersentuh. Klik kotak biru (grip) untuk mengubah.".into(),
            Alat::Geser => "Seret untuk menggeser tampilan.".into(),
            Alat::Zoom => "Seret naik/turun untuk zoom.".into(),
            Alat::Meteran => if n == 0 { "Meteran: klik titik pertama." } else { "Meteran: klik titik kedua." }.into(),
            Alat::Luas => "Luas: klik di dalam bidang tertutup, atau klik titik-titik sudut lalu Enter.".into(),
            Alat::Koordinat => "Koordinat: klik sebuah titik.".into(),
            Alat::JariJari | Alat::Diameter => "Klik lingkaran atau busur.".into(),
            Alat::Sudut => ["Sudut: klik titik puncak.", "Sudut: klik ujung lengan pertama.", "Sudut: klik ujung lengan kedua."][n.min(2)].into(),
            Alat::PanjangBusur => "Klik busur, lingkaran, garis, atau polyline.".into(),
            Alat::Garis => if n == 0 { "Garis: klik titik awal.".into() } else { format!("Garis: klik titik berikutnya (berantai). Enter/klik kanan = selesai.{lap}") },
            Alat::Polyline => if n == 0 { "Polyline: klik titik pertama.".into() } else { format!("Polyline: klik titik berikutnya. Klik titik pertama = tutup; Enter/klik kanan = selesai; Backspace = urungkan titik.{lap}") },
            Alat::Persegi => if n == 0 { "Persegi: klik sudut pertama." } else { "Persegi: klik sudut seberang, atau ketik lebar;tinggi lalu Enter." }.into(),
            Alat::Lingkaran => if n == 0 { "Lingkaran: klik titik pusat." } else { "Lingkaran: klik titik pada keliling, atau ketik jari-jari lalu Enter." }.into(),
            Alat::Busur => ["Busur: klik titik awal.", "Busur: klik titik yang dilalui busur.", "Busur: klik titik akhir."][n.min(2)].into(),
            Alat::Teks => "Teks: klik titik sisip (kiri bawah teks).".into(),
            a if self.pilihan.is_empty() => format!("{}: pilih objek dulu (Spasi → klik objek), lalu pilih alat ini lagi.", a.nama()),
            Alat::Pindah => if n == 0 { "Pindah: klik titik dasar.".into() } else { format!("Pindah: klik titik tujuan.{lap}") },
            Alat::Salin => if n == 0 { "Salin: klik titik dasar.".into() } else { format!("Salin: klik titik tujuan (boleh berkali-kali). Esc = selesai.{lap}") },
            Alat::Putar => if n == 0 { "Putar: klik titik pusat putaran." } else { "Putar: klik arah sudut baru (dari sumbu X), atau ketik derajat lalu Enter." }.into(),
            Alat::Skala => ["Skala: klik titik dasar.", "Skala: ketik faktor lalu Enter, atau klik titik acuan.", "Skala: klik titik baru — faktor = jarak baru ÷ jarak acuan."][n.min(2)].into(),
            Alat::Cermin => if n == 0 { "Cermin: klik titik pertama garis cermin." } else { "Cermin: klik titik kedua. Hasilnya salinan cermin; tahan Ctrl untuk menghapus aslinya." }.into(),
        };
        let mut t: String = t;
        if self.alat.sunting() && self.alat != Alat::Teks {
            if let Some(l) = d.and_then(|d| d.gambar.lapisan.get(self.lapisan_aktif)).map(|l| &l.nama) {
                t.push_str(&format!(" [lapisan {l}]"));
            }
        }
        if !self.ketikan.is_empty() {
            t.push_str(&format!("  ⌨ {}", self.ketikan));
        }
        if !self.tangkap.aktif && self.alat.berbasis_titik() {
            t.push_str(" (Tangkap titik mati — F3)");
        }
        t
    }
}
