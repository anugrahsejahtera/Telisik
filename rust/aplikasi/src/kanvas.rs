//! Kanvas: tampilan gambar, navigasi, pilih, tangkap titik, grip, alat ukur, gambar (E2), dan ubah (E3).

use eframe::egui::{Pos2, Vec2};
use inti::geometri::panjang;
use inti::sunting::geo_kini;
use inti::{satuan, setelan, Bentuk, Titik};
use inti::gambar::Geo;

use crate::Dimuat;

mod aksi;
mod gambar4;
mod ubah3;

pub use gambar4::{BlokTunda, MTeksTunda, SisipSiap};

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
    Offset,
    Trim,
    Extend,
    Fillet,
    Chamfer,
    Break,
    Array,
    Stretch,
    Join,
    Explode,
    Poligon,
    Elips,
    Spline,
    MTeks,
    Arsir,
    DimLinear,
    DimAligned,
    DimSudut,
    DimJari,
    DimDiameter,
    Leader,
    Blok,
    Sisip,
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
            Alat::Offset => "Offset",
            Alat::Trim => "Trim",
            Alat::Extend => "Extend",
            Alat::Fillet => "Fillet",
            Alat::Chamfer => "Chamfer",
            Alat::Break => "Break",
            Alat::Array => "Array",
            Alat::Stretch => "Stretch",
            Alat::Join => "Join",
            Alat::Explode => "Explode",
            Alat::Poligon => "Poligon",
            Alat::Elips => "Elips",
            Alat::Spline => "Spline",
            Alat::MTeks => "MText",
            Alat::Arsir => "Arsir",
            Alat::DimLinear => "Dim. Linear",
            Alat::DimAligned => "Dim. Miring",
            Alat::DimSudut => "Dim. Sudut",
            Alat::DimJari => "Dim. Jari-jari",
            Alat::DimDiameter => "Dim. Diameter",
            Alat::Leader => "Leader",
            Alat::Blok => "Buat Blok",
            Alat::Sisip => "Sisip Blok",
        }
    }
    /// Alias perintah ala AutoCAD (diketik lalu Enter/Spasi); nama Indonesia juga diterima.
    pub fn alias(self) -> &'static [&'static str] {
        match self {
            Alat::Pilih => &[],
            Alat::Geser => &["P", "PAN"],
            Alat::Zoom => &["Z", "ZOOM"],
            Alat::Meteran => &["DI", "DIST"],
            Alat::Luas => &["AA", "AREA"],
            Alat::Koordinat => &["ID"],
            Alat::JariJari => &["UJARI"],
            Alat::Diameter => &["UDIA"],
            Alat::Sudut => &["USUDUT"],
            Alat::PanjangBusur => &["LEN"],
            Alat::Garis => &["L", "LINE"],
            Alat::Polyline => &["PL", "PLINE"],
            Alat::Persegi => &["REC", "RECTANG"],
            Alat::Lingkaran => &["C", "CIRCLE"],
            Alat::Busur => &["A", "ARC"],
            Alat::Teks => &["DT", "TEXT"],
            Alat::Pindah => &["M", "MOVE"],
            Alat::Salin => &["CO", "CP", "COPY"],
            Alat::Putar => &["RO", "ROTATE"],
            Alat::Skala => &["SC", "SCALE"],
            Alat::Cermin => &["MI", "MIRROR"],
            Alat::Offset => &["O", "OFFSET"],
            Alat::Trim => &["TR", "TRIM"],
            Alat::Extend => &["EX", "EXTEND"],
            Alat::Fillet => &["F", "FILLET"],
            Alat::Chamfer => &["CHA", "CHAMFER"],
            Alat::Break => &["BR", "BREAK"],
            Alat::Array => &["AR", "ARRAY"],
            Alat::Stretch => &["S", "STRETCH"],
            Alat::Join => &["J", "JOIN"],
            Alat::Explode => &["X", "EXPLODE"],
            Alat::Poligon => &["POL", "POLYGON"],
            Alat::Elips => &["EL", "ELLIPSE"],
            Alat::Spline => &["SPL", "SPLINE"],
            Alat::MTeks => &["T", "MT", "MTEXT"],
            Alat::Arsir => &["H", "BH", "HATCH"],
            Alat::DimLinear => &["DLI", "DIMLINEAR"],
            Alat::DimAligned => &["DAL", "DIMALIGNED"],
            Alat::DimSudut => &["DAN", "DIMANGULAR"],
            Alat::DimJari => &["DRA", "DIMRADIUS"],
            Alat::DimDiameter => &["DDI", "DIMDIAMETER"],
            Alat::Leader => &["LE", "LEAD", "LEADER", "QLEADER"],
            Alat::Blok => &["B", "BLOCK"],
            Alat::Sisip => &["I", "INSERT"],
        }
    }
    pub const SEMUA: [Alat; 44] = [
        Alat::Pilih,
        Alat::Geser,
        Alat::Zoom,
        Alat::Meteran,
        Alat::Luas,
        Alat::Koordinat,
        Alat::JariJari,
        Alat::Diameter,
        Alat::Sudut,
        Alat::PanjangBusur,
        Alat::Garis,
        Alat::Polyline,
        Alat::Persegi,
        Alat::Lingkaran,
        Alat::Busur,
        Alat::Teks,
        Alat::Pindah,
        Alat::Salin,
        Alat::Putar,
        Alat::Skala,
        Alat::Cermin,
        Alat::Offset,
        Alat::Trim,
        Alat::Extend,
        Alat::Fillet,
        Alat::Chamfer,
        Alat::Break,
        Alat::Array,
        Alat::Stretch,
        Alat::Join,
        Alat::Explode,
        Alat::Poligon,
        Alat::Elips,
        Alat::Spline,
        Alat::MTeks,
        Alat::Arsir,
        Alat::DimLinear,
        Alat::DimAligned,
        Alat::DimSudut,
        Alat::DimJari,
        Alat::DimDiameter,
        Alat::Leader,
        Alat::Blok,
        Alat::Sisip,
    ];
    /// Alat dari teks perintah (alias AutoCAD atau nama Indonesia tanpa spasi/tanda).
    pub fn dari_perintah(t: &str) -> Option<Alat> {
        let bersih = |n: &str| n.chars().filter(|c| c.is_alphanumeric()).collect::<String>().to_uppercase();
        Alat::SEMUA.into_iter().find(|a| a.alias().contains(&t) || bersih(a.nama()) == t)
    }
    pub fn gambar(self) -> bool {
        matches!(self, Alat::Garis | Alat::Polyline | Alat::Persegi | Alat::Lingkaran | Alat::Busur | Alat::Teks) || self.r4()
    }
    /// Gambar lanjutan (R4).
    pub fn r4(self) -> bool {
        matches!(
            self,
            Alat::Poligon | Alat::Elips | Alat::Spline | Alat::MTeks | Alat::Arsir | Alat::DimLinear | Alat::DimAligned | Alat::DimSudut | Alat::DimJari | Alat::DimDiameter | Alat::Leader | Alat::Blok | Alat::Sisip
        )
    }
    pub fn ubah(self) -> bool {
        matches!(self, Alat::Pindah | Alat::Salin | Alat::Putar | Alat::Skala | Alat::Cermin)
    }
    /// Perintah ubah lanjutan (R3).
    pub fn ubah_lanjut(self) -> bool {
        matches!(self, Alat::Offset | Alat::Trim | Alat::Extend | Alat::Fillet | Alat::Chamfer | Alat::Break | Alat::Array | Alat::Stretch | Alat::Join | Alat::Explode)
    }
    pub fn sunting(self) -> bool {
        self.gambar() || self.ubah() || self.ubah_lanjut()
    }
    /// Alat yang bekerja dengan titik (memakai tangkap titik).
    fn berbasis_titik(self) -> bool {
        matches!(self, Alat::Meteran | Alat::Luas | Alat::Koordinat | Alat::Sudut) || self.sunting()
    }
}

#[derive(Clone, Copy, PartialEq)]
enum JenisTangkap {
    Ujung,
    Tengah,
    Pusat,
    Sisip,
    PadaGaris,
    Potong,
    TegakLurus,
    Kuadran,
    Singgung,
    /// Bantuan tanpa objek: ortho, polar (sudut derajat), grid.
    Ortho,
    Polar(f64),
    Grid,
}

pub struct Tangkap {
    pub aktif: bool,
    pub ujung: bool,
    pub tengah: bool,
    pub pusat: bool,
    pub sisip: bool,
    pub pada_garis: bool,
    pub potong: bool,
    pub tegak_lurus: bool,
    pub kuadran: bool,
    pub singgung: bool,
    /// F8, F10, F7, F9
    pub ortho: bool,
    pub polar: bool,
    pub grid: bool,
    pub snap: bool,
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
            potong: setelan::bool("tangkap/potong", true),
            tegak_lurus: setelan::bool("tangkap/tegakLurus", true),
            kuadran: setelan::bool("tangkap/kuadran", true),
            singgung: setelan::bool("tangkap/singgung", false),
            ortho: setelan::bool("bantu/ortho", false),
            polar: setelan::bool("bantu/polar", true),
            grid: setelan::bool("bantu/grid", false),
            snap: setelan::bool("bantu/snap", false),
        }
    }
    pub fn simpan(&self) {
        setelan::atur_bool("tangkap/aktif", self.aktif);
        setelan::atur_bool("tangkap/ujung", self.ujung);
        setelan::atur_bool("tangkap/tengah", self.tengah);
        setelan::atur_bool("tangkap/pusat", self.pusat);
        setelan::atur_bool("tangkap/sisip", self.sisip);
        setelan::atur_bool("tangkap/padaGaris", self.pada_garis);
        setelan::atur_bool("tangkap/potong", self.potong);
        setelan::atur_bool("tangkap/tegakLurus", self.tegak_lurus);
        setelan::atur_bool("tangkap/kuadran", self.kuadran);
        setelan::atur_bool("tangkap/singgung", self.singgung);
        setelan::atur_bool("bantu/ortho", self.ortho);
        setelan::atur_bool("bantu/polar", self.polar);
        setelan::atur_bool("bantu/grid", self.grid);
        setelan::atur_bool("bantu/snap", self.snap);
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

/// Isian dialog Array.
pub struct ArrayTunda {
    pub polar: bool,
    pub baris: String,
    pub kolom: String,
    pub jarak_baris: String,
    pub jarak_kolom: String,
    pub jumlah: String,
    pub sudut: String,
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
    /// Posisi kursor di dunia (bilah status).
    pub kursor_dunia: Option<Titik>,
    /// Ukuran kanvas pada bingkai terakhir.
    pub ukuran: Vec2,
    pub pdf_kertas: inti::pdf::Kertas,
    pub pdf_warna: inti::pdf::ModeWarna,
    /// Skala cetak tetap 1:n; None = dipaskan ke kertas.
    pub pdf_skala: Option<u32>,
    /// Beri etiket standar (judul, skala, kertas, tanggal) di kanan bawah PDF.
    pub pdf_etiket: bool,
    /// Diulang dengan Enter/Spasi kosong (seperti AutoCAD).
    perintah_terakhir: Option<Alat>,
    /// Pesan baris perintah (mis. perintah tidak dikenal).
    pub pesan: String,
    /// Nilai perintah R3 (diketik lalu Enter).
    jarak_offset: f64,
    jari_fillet: f64,
    jarak_chamfer: f64,
    /// Pilihan pertama R3: entitas dan titik kliknya (offset, fillet, chamfer, break).
    pilih_awal: Option<(usize, Titik)>,
    pub array_tunda: Option<ArrayTunda>,
    /// Array polar menunggu titik pusat: (jumlah, sudut isi derajat).
    array_polar: Option<(usize, f64)>,
    /// Join/Explode/Array dijalankan langsung bila objek sudah dipilih sebelum perintah.
    segera: bool,
    /// R4
    sisi_poligon: usize,
    pola_arsir: String,
    skala_arsir: f64,
    pub mteks_tunda: Option<MTeksTunda>,
    pub blok_tunda: Option<BlokTunda>,
    nama_blok_baru: Option<String>,
    sisip_siap: Option<SisipSiap>,
    /// Jenis garis untuk objek baru ("BYLAYER" = ikut lapisan).
    pub jenis_garis_aktif: String,
    /// Tombol "→ pilihan" ditekan.
    pub terapkan_jenis_garis: bool,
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
            kursor_dunia: None,
            ukuran: Vec2::new(800.0, 600.0),
            pdf_kertas: inti::pdf::Kertas::A3,
            pdf_warna: inti::pdf::ModeWarna::Asli,
            pdf_skala: None,
            pdf_etiket: true,
            perintah_terakhir: None,
            pesan: String::new(),
            jarak_offset: 0.0,
            jari_fillet: 0.0,
            jarak_chamfer: 0.0,
            pilih_awal: None,
            array_tunda: None,
            array_polar: None,
            segera: false,
            sisi_poligon: 6,
            pola_arsir: "ANSI31".into(),
            skala_arsir: 1.0,
            mteks_tunda: None,
            blok_tunda: None,
            nama_blok_baru: None,
            sisip_siap: None,
            jenis_garis_aktif: "BYLAYER".into(),
            terapkan_jenis_garis: false,
        }
    }
}

const TOL_PIKSEL: f64 = 8.0;
/// shortcut: kelipatan sudut polar tetap 15°, belum bisa diatur
const SUDUT_POLAR: f64 = 15.0;

impl Kanvas {
    pub fn atur_alat(&mut self, alat: Alat) {
        self.alat = alat;
        self.titik.clear();
        self.ketikan.clear();
        self.grip = None;
        self.pilih_awal = None;
        self.array_polar = None;
        self.segera = matches!(alat, Alat::Join | Alat::Explode | Alat::Array) && !self.pilihan.is_empty();
        if alat != Alat::Pilih {
            self.perintah_terakhir = Some(alat);
        }
        self.mulai_r4();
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
        // Tanpa pencilan, seperti "Tampilkan Semua" versi C++
        if let Some((a, z)) = inti::geometri::batas_utama(&d.kotak, |i| self.objek_tampil(d, i)) {
            self.pas_kotak(a, z, ukuran);
        }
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

    /// Jarak grid (dunia): 1/2/5×10ⁿ, paling rapat sekitar 15 piksel.
    /// shortcut: jarak grid mengikuti zoom, belum bisa diisi angka tetap
    pub fn jarak_grid(&self) -> f64 {
        let kasar = 15.0 / self.skala;
        let e = 10f64.powf(kasar.log10().floor());
        [1.0, 2.0, 5.0, 10.0].into_iter().map(|k| k * e).find(|v| *v >= kasar).unwrap_or(kasar)
    }

    /// Titik tertangkap di sekitar `p` (dunia): osnap dulu, lalu ortho/polar/grid, lalu pada garis.
    fn cari_tangkapan(&self, d: &Dimuat, p: Titik, acuan: Option<Titik>) -> Option<(Titik, JenisTangkap)> {
        use inti::geometri::{kaki_tegak_lurus, potong_lingkaran, potong_ruas, potong_ruas_lingkaran, ruas, sudut_dalam, titik_busur, titik_singgung};
        let tol = TOL_PIKSEL * 1.5 / self.skala;
        let t = &self.tangkap;
        let mut titik: Option<(f64, Titik, JenisTangkap)> = None;
        let mut khusus: Option<(f64, Titik, JenisTangkap)> = None;
        let mut garis: Option<(f64, Titik)> = None;
        if t.aktif {
            let mut calon = |q: Titik, j: JenisTangkap| {
                let jarak = panjang(p, q);
                if jarak <= tol && titik.is_none_or(|(b, ..)| jarak < b) {
                    titik = Some((jarak, q, j));
                }
            };
            // Ruas dan lingkaran di dekat kursor, untuk titik potong, tegak lurus, dan singgung
            let mut ruas_dekat: Vec<(Titik, Titik)> = Vec::new();
            let mut lingk_dekat: Vec<(Titik, f64, f64, f64)> = Vec::new();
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
                        ruas_dekat.push((*x, *y));
                    }
                    Bentuk::Lintasan { titik: v, .. } | Bentuk::Isian(v) => {
                        // shortcut: semua titik lintasan dianggap simpul, termasuk titik pecahan busur/spline
                        if t.ujung {
                            v.iter().for_each(|q| calon(*q, JenisTangkap::Ujung));
                        }
                        let tutup = matches!(b, Bentuk::Isian(_) | Bentuk::Lintasan { tutup: true, .. });
                        for (x, y) in ruas(v, tutup) {
                            if t.tengah {
                                calon([(x[0] + y[0]) / 2.0, (x[1] + y[1]) / 2.0], JenisTangkap::Tengah);
                            }
                            if inti::geometri::jarak_ruas(p, x, y) <= tol {
                                ruas_dekat.push((x, y));
                            }
                        }
                    }
                    Bentuk::Busur { pusat, r, awal, akhir } => {
                        if t.pusat {
                            calon(*pusat, JenisTangkap::Pusat);
                        }
                        if t.kuadran {
                            for k in 0..4 {
                                let s = k as f64 * std::f64::consts::FRAC_PI_2;
                                if sudut_dalam(s, *awal, *akhir) {
                                    calon(titik_busur(*pusat, *r, s), JenisTangkap::Kuadran);
                                }
                            }
                        }
                        if akhir - awal < std::f64::consts::TAU - 1e-9 {
                            if t.ujung {
                                calon(titik_busur(*pusat, *r, *awal), JenisTangkap::Ujung);
                                calon(titik_busur(*pusat, *r, *akhir), JenisTangkap::Ujung);
                            }
                            if t.tengah {
                                calon(titik_busur(*pusat, *r, (awal + akhir) / 2.0), JenisTangkap::Tengah);
                            }
                        }
                        lingk_dekat.push((*pusat, *r, *awal, *akhir));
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
            // shortcut: titik potong hanya dicari di antara 200 bagian terdekat
            ruas_dekat.retain(|(x, y)| inti::geometri::jarak_ruas(p, *x, *y) <= tol);
            ruas_dekat.truncate(200);
            lingk_dekat.retain(|(c, r, ..)| (panjang(p, *c) - r).abs() <= tol);
            lingk_dekat.truncate(50);
            let di_busur = |q: Titik, (c, _, a, z): (Titik, f64, f64, f64)| sudut_dalam((q[1] - c[1]).atan2(q[0] - c[0]), a, z);
            if t.potong {
                for (i, &(a, b)) in ruas_dekat.iter().enumerate() {
                    for &(c, e) in &ruas_dekat[i + 1..] {
                        if let Some(q) = potong_ruas(a, b, c, e) {
                            calon(q, JenisTangkap::Potong);
                        }
                    }
                    for &l in &lingk_dekat {
                        for q in potong_ruas_lingkaran(a, b, l.0, l.1) {
                            if di_busur(q, l) {
                                calon(q, JenisTangkap::Potong);
                            }
                        }
                    }
                }
                for (i, &l) in lingk_dekat.iter().enumerate() {
                    for &m in &lingk_dekat[i + 1..] {
                        for q in potong_lingkaran(l.0, l.1, m.0, m.1) {
                            if di_busur(q, l) && di_busur(q, m) {
                                calon(q, JenisTangkap::Potong);
                            }
                        }
                    }
                }
            }
            // Tegak lurus dan singgung dari titik sebelumnya: berlaku bila kursor di atas objeknya
            if let Some(r) = acuan {
                let mut khas = |q: Titik, jarak: f64, j: JenisTangkap| {
                    if khusus.is_none_or(|(b, ..)| jarak < b) {
                        khusus = Some((jarak, q, j));
                    }
                };
                if t.tegak_lurus {
                    for &(a, b) in &ruas_dekat {
                        if let Some((k, s)) = kaki_tegak_lurus(r, a, b) {
                            if (0.0..=1.0).contains(&s) && panjang(k, r) > 1e-9 {
                                khas(k, inti::geometri::jarak_ruas(p, a, b), JenisTangkap::TegakLurus);
                            }
                        }
                    }
                }
                if t.singgung {
                    for &l in &lingk_dekat {
                        let q = titik_singgung(r, l.0, l.1).into_iter().filter(|q| di_busur(*q, l)).min_by(|a, b| panjang(p, *a).total_cmp(&panjang(p, *b)));
                        if let Some(q) = q {
                            khas(q, (panjang(p, l.0) - l.1).abs(), JenisTangkap::Singgung);
                        }
                    }
                }
            }
        }
        if let Some((_, q, j)) = titik.or(khusus) {
            return Some((q, j));
        }
        if let Some(r) = acuan {
            let (dx, dy) = (p[0] - r[0], p[1] - r[1]);
            if t.ortho {
                return Some((if dx.abs() >= dy.abs() { [p[0], r[1]] } else { [r[0], p[1]] }, JenisTangkap::Ortho));
            }
            if t.polar && dx.hypot(dy) > 1e-12 {
                let langkah = SUDUT_POLAR.to_radians();
                let s = (dy.atan2(dx) / langkah).round() * langkah;
                let (ux, uy) = (s.cos(), s.sin());
                let jauh = dx * ux + dy * uy;
                let q = [r[0] + jauh * ux, r[1] + jauh * uy];
                if jauh > 0.0 && panjang(p, q) <= TOL_PIKSEL / self.skala && garis.is_none() {
                    return Some((q, JenisTangkap::Polar(s.to_degrees().rem_euclid(360.0))));
                }
            }
        }
        if let Some((_, q)) = garis {
            return Some((q, JenisTangkap::PadaGaris));
        }
        if t.snap {
            let g = self.jarak_grid();
            return Some(([(p[0] / g).round() * g, (p[1] / g).round() * g], JenisTangkap::Grid));
        }
        None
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

    fn teks_meteran(a: Titik, b: Titik, s: i32, k: f64) -> String {
        let (dx, dy) = ((b[0] - a[0]) * k, (b[1] - a[1]) * k);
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
        let lap = " Ketik jarak, @x,y, atau @jarak<sudut lalu Enter.";
        let t = match self.alat {
            Alat::Pilih if self.grip.is_some() => "Klik titik tujuan grip. Esc = batal.".into(),
            Alat::Pilih => "Ketik perintah (L, PL, REC, C, M, CO, …) lalu Enter/Spasi. Klik objek (Shift = tambah/kurangi), seret untuk memilih dengan kotak, klik kotak biru (grip) untuk mengubah.".into(),
            Alat::Geser => "Seret untuk menggeser tampilan.".into(),
            Alat::Zoom => "Seret naik/turun untuk zoom.".into(),
            Alat::Meteran => if n == 0 { "Meteran: klik titik pertama." } else { "Meteran: klik titik kedua." }.into(),
            Alat::Luas => "Luas: klik di dalam bidang tertutup, atau klik titik-titik sudut lalu Enter.".into(),
            Alat::Koordinat => "Koordinat: klik sebuah titik.".into(),
            Alat::JariJari | Alat::Diameter => "Klik lingkaran atau busur.".into(),
            Alat::Sudut => ["Sudut: klik titik puncak.", "Sudut: klik ujung lengan pertama.", "Sudut: klik ujung lengan kedua."][n.min(2)].into(),
            Alat::PanjangBusur => "Klik busur, lingkaran, garis, atau polyline.".into(),
            Alat::Garis => if n == 0 { "Garis: klik titik awal, atau ketik x,y.".into() } else { format!("Garis: klik titik berikutnya. Enter = selesai, U = urungkan ruas, C = tutup.{lap}") },
            Alat::Polyline => if n == 0 { "Polyline: klik titik pertama.".into() } else { format!("Polyline: klik titik berikutnya. Klik titik pertama = tutup; Enter/klik kanan = selesai; Backspace = urungkan titik.{lap}") },
            Alat::Persegi => if n == 0 { "Persegi: klik sudut pertama." } else { "Persegi: klik sudut seberang, atau ketik @lebar,tinggi lalu Enter." }.into(),
            Alat::Lingkaran => if n == 0 { "Lingkaran: klik titik pusat." } else { "Lingkaran: klik titik pada keliling, atau ketik jari-jari lalu Enter." }.into(),
            Alat::Busur => ["Busur: klik titik awal.", "Busur: klik titik yang dilalui busur.", "Busur: klik titik akhir."][n.min(2)].into(),
            Alat::Teks => "Teks: klik titik sisip (kiri bawah teks).".into(),
            a if a.r4() => self.petunjuk_r4(),
            a if self.pilihan.is_empty() => format!("{}: pilih objek dulu (Spasi → klik objek), lalu pilih alat ini lagi.", a.nama()),
            Alat::Pindah => if n == 0 { "Pindah: klik titik dasar.".into() } else { format!("Pindah: klik titik tujuan.{lap}") },
            Alat::Salin => if n == 0 { "Salin: klik titik dasar.".into() } else { format!("Salin: klik titik tujuan (boleh berkali-kali). Esc = selesai.{lap}") },
            Alat::Putar => if n == 0 { "Putar: klik titik pusat putaran." } else { "Putar: klik arah sudut baru (dari sumbu X), atau ketik derajat lalu Enter." }.into(),
            Alat::Skala => ["Skala: klik titik dasar.", "Skala: ketik faktor lalu Enter, atau klik titik acuan.", "Skala: klik titik baru — faktor = jarak baru ÷ jarak acuan."][n.min(2)].into(),
            Alat::Cermin => if n == 0 { "Cermin: klik titik pertama garis cermin." } else { "Cermin: klik titik kedua. Hasilnya salinan cermin; tahan Ctrl untuk menghapus aslinya." }.into(),
            _ => self.petunjuk_r3(),
        };
        let mut t: String = t;
        if self.alat.sunting() && self.alat != Alat::Teks {
            if let Some(l) = d.and_then(|d| d.gambar.lapisan.get(self.lapisan_aktif)).map(|l| &l.nama) {
                t.push_str(&format!(" [lapisan {l}]"));
            }
        }
        if !self.ketikan.is_empty() {
            t = format!("Perintah: {}▏   {t}", self.ketikan);
        } else if !self.pesan.is_empty() {
            t = format!("{}   {t}", self.pesan);
        }
        if !self.tangkap.aktif && self.alat.berbasis_titik() {
            t.push_str(" (Tangkap titik mati — F3)");
        }
        t
    }
}
