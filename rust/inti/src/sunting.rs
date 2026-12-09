//! Penyuntingan: hapus, ubah (pindah/putar/skala/cermin), salin, gambar baru, geser simpul,
//! ubah jari-jari — beserta urungkan/ulangi. Perubahan dicatat per entitas lalu ditambal
//! ke DXF asli saat disimpan (lihat `tambal`).

use crate::gambar::{lintasan_bulge, Bentuk, Gambar, Geo, InfoEntitas, Objek, Titik};
use crate::geometri::{ubah_busur, Ubah};
use std::f64::consts::TAU;

/// Perubahan atas satu entitas, relatif terhadap keadaan dasarnya (`InfoEntitas::geo`).
#[derive(Clone, Debug, Default)]
pub struct Suntingan {
    pub hapus: bool,
    /// Gabungan semua pindah/putar/skala/cermin.
    pub ubah: Ubah,
    /// Posisi akhir simpul (LINE/LWPOLYLINE) setelah digeser lewat grip; menggantikan `ubah` untuk titik.
    pub simpul: Option<Vec<Titik>>,
    /// Jari-jari akhir (CIRCLE/ARC) setelah diubah lewat grip.
    pub jari: Option<f64>,
}

impl Suntingan {
    pub fn kosong(&self) -> bool {
        !self.hapus && self.ubah.satuan_kah() && self.simpul.is_none() && self.jari.is_none()
    }
    fn tambah_ubah(&mut self, m: &Ubah) {
        self.ubah = m.gabung(&self.ubah);
        if let Some(s) = &mut self.simpul {
            s.iter_mut().for_each(|p| *p = m.titik(*p));
        }
        if let Some(r) = &mut self.jari {
            *r *= m.faktor();
        }
    }
}

/// Asal entitas.
#[derive(Clone, Debug)]
pub enum Asal {
    /// Entitas di berkas.
    Berkas,
    /// Salinan entitas berkas (indeks `Gambar::info`), teksnya digandakan saat disimpan.
    Salinan(usize),
    /// Digambar di TELISIK.
    Baru(EntitasBaru),
}

/// Entitas baru; sudut dalam radian, koordinat dunia.
#[derive(Clone, Debug)]
pub enum EntitasBaru {
    Garis(Titik, Titik),
    Polyline { simpul: Vec<Titik>, tutup: bool },
    Lingkaran { pusat: Titik, r: f64 },
    Busur { pusat: Titik, r: f64, awal: f64, akhir: f64 },
    Teks { pos: Titik, tinggi: f64, sudut: f64, isi: String },
}

impl EntitasBaru {
    pub fn jenis(&self) -> &'static str {
        match self {
            EntitasBaru::Garis(..) => "LINE",
            EntitasBaru::Polyline { .. } => "LWPOLYLINE",
            EntitasBaru::Lingkaran { .. } => "CIRCLE",
            EntitasBaru::Busur { .. } => "ARC",
            EntitasBaru::Teks { .. } => "TEXT",
        }
    }
    fn geo(&self) -> Geo {
        match self {
            EntitasBaru::Garis(p, q) => Geo::Simpul { v: vec![(*p, 0.0), (*q, 0.0)], tutup: false },
            EntitasBaru::Polyline { simpul, tutup } => Geo::Simpul { v: simpul.iter().map(|p| (*p, 0.0)).collect(), tutup: *tutup },
            EntitasBaru::Lingkaran { pusat, r } => Geo::Lingkaran { pusat: *pusat, r: *r, awal: 0.0, akhir: TAU },
            EntitasBaru::Busur { pusat, r, awal, akhir } => Geo::Lingkaran { pusat: *pusat, r: *r, awal: *awal, akhir: *akhir },
            EntitasBaru::Teks { pos, .. } => Geo::Sisip(*pos),
        }
    }
    fn bentuk(&self) -> Bentuk {
        match self {
            EntitasBaru::Teks { pos, tinggi, sudut, isi } => Bentuk::Teks { pos: *pos, tinggi: *tinggi, sudut: *sudut, isi: isi.clone() },
            lain => bentuk_geo(lain.jenis(), &lain.geo()).expect("bentuk dasar"),
        }
    }
}

/// Geometri dasar setelah suntingan diterapkan.
pub fn geo_kini(info: &InfoEntitas) -> Geo {
    let s = &info.sunting;
    let u = &s.ubah;
    match &info.geo {
        Geo::Simpul { v, tutup } => {
            let tanda = if u.cermin_kah() { -1.0 } else { 1.0 };
            let v = v
                .iter()
                .enumerate()
                .map(|(i, (p, b))| (s.simpul.as_ref().and_then(|t| t.get(i).copied()).unwrap_or_else(|| u.titik(*p)), b * tanda))
                .collect();
            Geo::Simpul { v, tutup: *tutup }
        }
        Geo::Lingkaran { pusat, r, awal, akhir } => match ubah_busur(u, *pusat, *r, *awal, *akhir) {
            Bentuk::Busur { pusat, r: rr, awal, akhir } => Geo::Lingkaran { pusat, r: s.jari.unwrap_or(rr), awal, akhir },
            _ => Geo::Lain,
        },
        Geo::Sisip(p) => Geo::Sisip(u.titik(*p)),
        Geo::Lain => Geo::Lain,
    }
}

/// Bentuk tampil dari geometri dasar (untuk LINE/LWPOLYLINE/CIRCLE/ARC).
fn bentuk_geo(jenis: &str, geo: &Geo) -> Option<Bentuk> {
    match geo {
        Geo::Simpul { v, .. } if jenis == "LINE" && v.len() == 2 => Some(Bentuk::Garis(v[0].0, v[1].0)),
        Geo::Simpul { v, tutup } => Some(lintasan_bulge(&Ubah::SATUAN, v, *tutup)),
        Geo::Lingkaran { pusat, r, awal, akhir } => Some(Bentuk::Busur { pusat: *pusat, r: *r, awal: *awal, akhir: *akhir }),
        _ => None,
    }
}

/// Keadaan sebagian gambar, untuk urungkan/ulangi.
#[derive(Clone, Debug)]
struct Cuplikan {
    info_len: usize,
    objek_len: usize,
    entitas: Vec<(usize, InfoEntitas, Vec<Objek>)>,
    ekor_info: Vec<InfoEntitas>,
    ekor_objek: Vec<Objek>,
}

impl Cuplikan {
    fn ambil(g: &Gambar, indeks: &[usize], info_len: usize, objek_len: usize) -> Cuplikan {
        Cuplikan {
            info_len,
            objek_len,
            entitas: indeks.iter().filter(|&&i| i < info_len).map(|&i| (i, g.info[i].clone(), g.objek[g.info[i].objek.clone()].to_vec())).collect(),
            ekor_info: g.info[info_len..].to_vec(),
            ekor_objek: g.objek[objek_len..].to_vec(),
        }
    }
    fn pulihkan(&self, g: &mut Gambar) {
        g.info.truncate(self.info_len);
        g.objek.truncate(self.objek_len);
        g.info.extend(self.ekor_info.iter().cloned());
        g.objek.extend(self.ekor_objek.iter().cloned());
        for (i, info, objek) in &self.entitas {
            g.info[*i] = info.clone();
            g.objek[info.objek.clone()].clone_from_slice(objek);
        }
    }
}

struct Langkah {
    nama: String,
    indeks: Vec<usize>,
    sebelum: Cuplikan,
    sesudah: Option<Cuplikan>,
}

/// Riwayat suntingan (urungkan tanpa batas).
#[derive(Default)]
pub struct Riwayat {
    urung: Vec<Langkah>,
    ulang: Vec<Langkah>,
}

impl Riwayat {
    fn mulai(&mut self, g: &Gambar, nama: &str, indeks: &[usize]) {
        self.ulang.clear();
        self.urung.push(Langkah {
            nama: nama.into(),
            indeks: indeks.to_vec(),
            sebelum: Cuplikan::ambil(g, indeks, g.info.len(), g.objek.len()),
            sesudah: None,
        });
    }

    pub fn nama_urungkan(&self) -> Option<&str> {
        self.urung.last().map(|l| l.nama.as_str())
    }
    pub fn nama_ulangi(&self) -> Option<&str> {
        self.ulang.last().map(|l| l.nama.as_str())
    }

    pub fn urungkan(&mut self, g: &mut Gambar) -> bool {
        let Some(mut l) = self.urung.pop() else { return false };
        l.sesudah = Some(Cuplikan::ambil(g, &l.indeks, l.sebelum.info_len, l.sebelum.objek_len));
        l.sebelum.pulihkan(g);
        self.ulang.push(l);
        true
    }

    pub fn ulangi(&mut self, g: &mut Gambar) -> bool {
        let Some(l) = self.ulang.pop() else { return false };
        if let Some(s) = &l.sesudah {
            s.pulihkan(g);
        }
        self.urung.push(l);
        true
    }

    /// Kosongkan (setelah membuka berkas lain atau menyimpan ke berkas baru).
    pub fn kosongkan(&mut self) {
        self.urung.clear();
        self.ulang.clear();
    }

    // --- Operasi -----------------------------------------------------------

    pub fn hapus(&mut self, g: &mut Gambar, entitas: &[usize]) {
        self.mulai(g, "Hapus", entitas);
        for &i in entitas {
            g.info[i].sunting.hapus = true;
        }
    }

    /// Pindah/putar/skala/cermin entitas.
    pub fn ubah(&mut self, g: &mut Gambar, nama: &str, entitas: &[usize], m: &Ubah) {
        self.mulai(g, nama, entitas);
        for &i in entitas {
            g.info[i].sunting.tambah_ubah(m);
            segarkan(g, i, m);
        }
    }

    /// Salinan entitas yang diubah dengan `m`. Mengembalikan indeks entitas baru.
    pub fn salin(&mut self, g: &mut Gambar, nama: &str, entitas: &[usize], m: &Ubah) -> Vec<usize> {
        self.salin_banyak(g, nama, entitas, std::slice::from_ref(m))
    }

    /// Beberapa salinan sekaligus (array), satu langkah urungkan.
    pub fn salin_banyak(&mut self, g: &mut Gambar, nama: &str, entitas: &[usize], ubah: &[Ubah]) -> Vec<usize> {
        self.mulai(g, nama, &[]);
        let mut baru = Vec::new();
        for m in ubah {
            baru.extend(salin_satu(g, entitas, m));
        }
        baru
    }

    /// Perubahan gabungan perintah R3 sebagai satu langkah urungkan. Mengembalikan indeks entitas baru.
    pub fn terapkan(&mut self, g: &mut Gambar, nama: &str, p: Perubahan) -> Vec<usize> {
        let mut indeks: Vec<usize> = p.hapus.clone();
        indeks.extend(p.simpul.iter().map(|x| x.0));
        indeks.extend(p.ubah.iter().map(|x| x.0));
        indeks.extend(p.ganti.iter().map(|x| x.0));
        self.mulai(g, nama, &indeks);
        for (i, v) in p.simpul {
            g.info[i].sunting.simpul = Some(v);
            segarkan(g, i, &Ubah::SATUAN);
        }
        for (i, m) in p.ubah {
            g.info[i].sunting.tambah_ubah(&m);
            segarkan(g, i, &m);
        }
        let mut baru_daftar = p.baru;
        for (i, daftar) in p.ganti {
            // Garis/polyline dengan jumlah simpul sama: cukup geser simpulnya agar entitas asli tetap
            let sama = match (&geo_kini(&g.info[i]), daftar.as_slice()) {
                (Geo::Simpul { v, tutup }, [EntitasBaru::Polyline { simpul, tutup: t2 }]) if v.len() == simpul.len() && tutup == t2 => Some(simpul.clone()),
                (Geo::Simpul { v, .. }, [EntitasBaru::Garis(a, b)]) if v.len() == 2 => Some(vec![*a, *b]),
                _ => None,
            };
            match sama {
                Some(t) => {
                    g.info[i].sunting.simpul = Some(t);
                    segarkan(g, i, &Ubah::SATUAN);
                }
                None => {
                    g.info[i].sunting.hapus = true;
                    let lap = g.info[i].lapisan;
                    baru_daftar.extend(daftar.into_iter().map(|e| (e, lap)));
                }
            }
        }
        for &i in &p.hapus {
            g.info[i].sunting.hapus = true;
        }
        baru_daftar.into_iter().map(|(e, lap)| tambah_satu(g, e, lap)).collect()
    }
}

/// Perubahan gabungan untuk `Riwayat::terapkan`.
#[derive(Default, Debug)]
pub struct Perubahan {
    /// Entitas diganti oleh daftar entitas baru (di lapisan yang sama).
    pub ganti: Vec<(usize, Vec<EntitasBaru>)>,
    /// Simpul baru LINE/LWPOLYLINE (jumlah simpul sama).
    pub simpul: Vec<(usize, Vec<Titik>)>,
    /// Pindah/putar/skala/cermin per entitas.
    pub ubah: Vec<(usize, Ubah)>,
    /// Entitas baru beserta lapisannya.
    pub baru: Vec<(EntitasBaru, usize)>,
    pub hapus: Vec<usize>,
}

fn salin_satu(g: &mut Gambar, entitas: &[usize], m: &Ubah) -> Vec<usize> {
    {
        let mut baru = Vec::new();
        for &i in entitas {
            let mut info = g.info[i].clone();
            info.asal = match &info.asal {
                Asal::Berkas => Asal::Salinan(i),
                lain => lain.clone(),
            };
            info.handle = 0;
            info.urutan = usize::MAX;
            info.sunting.hapus = false;
            info.sunting.tambah_ubah(m);
            let objek: Vec<Objek> = g.objek[g.info[i].objek.clone()].to_vec();
            let k = g.info.len();
            let mulai = g.objek.len();
            g.objek.extend(objek.into_iter().map(|mut o| {
                o.entitas = k as u32;
                o.bentuk = o.bentuk.diubah(m);
                o
            }));
            info.objek = mulai..g.objek.len();
            g.info.push(info);
            segarkan(g, k, &Ubah::SATUAN);
            baru.push(k);
        }
        baru
    }
}

fn tambah_satu(g: &mut Gambar, e: EntitasBaru, lapisan: usize) -> usize {
    {
        let k = g.info.len();
        let warna = g.lapisan[lapisan].warna;
        g.objek.push(Objek { bentuk: e.bentuk(), lapisan, warna, entitas: k as u32 });
        g.info.push(InfoEntitas {
            handle: 0,
            jenis: e.jenis().into(),
            lapisan,
            urutan: usize::MAX,
            objek: g.objek.len() - 1..g.objek.len(),
            geo: e.geo(),
            asal: Asal::Baru(e),
            sunting: Suntingan::default(),
            ruang_kertas: false,
        });
        k
    }
}

impl Riwayat {
    /// Entitas baru di lapisan `lapisan`. Mengembalikan indeksnya.
    pub fn tambah(&mut self, g: &mut Gambar, nama: &str, e: EntitasBaru, lapisan: usize) -> usize {
        self.mulai(g, nama, &[]);
        tambah_satu(g, e, lapisan)
    }

    /// Geser satu simpul LINE/LWPOLYLINE ke titik baru.
    pub fn geser_simpul(&mut self, g: &mut Gambar, i: usize, k: usize, ke: Titik) {
        let Geo::Simpul { v, .. } = geo_kini(&g.info[i]) else { return };
        if k >= v.len() {
            return;
        }
        self.mulai(g, "Geser simpul", &[i]);
        let mut t: Vec<Titik> = v.iter().map(|p| p.0).collect();
        t[k] = ke;
        g.info[i].sunting.simpul = Some(t);
        segarkan(g, i, &Ubah::SATUAN);
    }

    /// Ubah jari-jari CIRCLE/ARC.
    pub fn ubah_jari(&mut self, g: &mut Gambar, i: usize, r: f64) {
        if !matches!(g.info[i].geo, Geo::Lingkaran { .. }) || r <= 0.0 {
            return;
        }
        self.mulai(g, "Ubah jari-jari", &[i]);
        g.info[i].sunting.jari = Some(r);
        segarkan(g, i, &Ubah::SATUAN);
    }
}

/// Perbarui objek tampil entitas `i`: dibentuk ulang dari geometri dasarnya bila bisa,
/// atau diubah dengan `m` (perubahan yang baru saja ditambahkan).
fn segarkan(g: &mut Gambar, i: usize, m: &Ubah) {
    let info = &g.info[i];
    let r = info.objek.clone();
    if let (1, Some(b)) = (r.len(), bentuk_geo(&info.jenis, &geo_kini(info))) {
        g.objek[r.start].bentuk = b;
    } else if !m.satuan_kah() {
        for o in &mut g.objek[r] {
            o.bentuk = o.bentuk.diubah(m);
        }
    }
}

/// Jumlah entitas yang berubah (dihapus, diubah, disalin, atau baru).
pub fn jumlah_berubah(g: &Gambar) -> usize {
    g.info
        .iter()
        .filter(|i| match i.asal {
            Asal::Berkas => !i.sunting.kosong(),
            _ => !i.sunting.hapus,
        })
        .count()
}

#[cfg(test)]
mod uji {
    use super::*;
    use crate::gambar::Lapisan;

    fn gambar_garis() -> Gambar {
        let mut g = Gambar::default();
        g.lapisan.push(Lapisan { nama: "0".into(), warna: [255, 255, 255], tampil: true });
        g
    }

    #[test]
    fn tambah_ubah_urungkan_ulangi() {
        let mut g = gambar_garis();
        let mut r = Riwayat::default();
        let k = r.tambah(&mut g, "Garis", EntitasBaru::Garis([0.0, 0.0], [10.0, 0.0]), 0);
        r.ubah(&mut g, "Pindah", &[k], &Ubah::geser(5.0, 5.0));
        let Bentuk::Garis(a, _) = g.objek[0].bentuk else { panic!() };
        assert_eq!(a, [5.0, 5.0]);
        r.geser_simpul(&mut g, k, 1, [20.0, 20.0]);
        let Bentuk::Garis(_, b) = g.objek[0].bentuk else { panic!() };
        assert_eq!(b, [20.0, 20.0]);
        assert!(r.urungkan(&mut g) && r.urungkan(&mut g));
        let Bentuk::Garis(a, b) = g.objek[0].bentuk else { panic!() };
        assert_eq!((a, b), ([0.0, 0.0], [10.0, 0.0]));
        assert!(r.urungkan(&mut g));
        assert!(g.info.is_empty() && g.objek.is_empty());
        assert!(r.ulangi(&mut g) && r.ulangi(&mut g));
        let Bentuk::Garis(a, _) = g.objek[0].bentuk else { panic!() };
        assert_eq!(a, [5.0, 5.0]);
    }

    #[test]
    fn salin_dan_hapus() {
        let mut g = gambar_garis();
        let mut r = Riwayat::default();
        let k = r.tambah(&mut g, "Lingkaran", EntitasBaru::Lingkaran { pusat: [0.0, 0.0], r: 1.0 }, 0);
        let s = r.salin(&mut g, "Salin", &[k], &Ubah::geser(3.0, 0.0));
        assert_eq!(s, vec![1]);
        let Bentuk::Busur { pusat, .. } = g.objek[1].bentuk else { panic!() };
        assert_eq!(pusat, [3.0, 0.0]);
        r.ubah_jari(&mut g, 1, 2.0);
        let Bentuk::Busur { r: jari, .. } = g.objek[1].bentuk else { panic!() };
        assert_eq!(jari, 2.0);
        r.hapus(&mut g, &[0]);
        assert!(!g.info[0].tampil() && jumlah_berubah(&g) == 1);
    }
}
