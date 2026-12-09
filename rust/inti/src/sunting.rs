//! Penyuntingan: hapus, ubah (pindah/putar/skala/cermin), salin, gambar baru, geser simpul,
//! ubah jari-jari — beserta urungkan/ulangi. Perubahan dicatat per entitas lalu ditambal
//! ke DXF asli saat disimpan (lihat `tambal`).

use crate::anotasi::Dimensi;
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
    /// Jenis garis (kode 6) yang diatur di TELISIK; "BYLAYER" untuk mengikuti lapisan.
    pub jenis_garis: Option<String>,
}

impl Suntingan {
    pub fn kosong(&self) -> bool {
        !self.hapus && self.ubah.satuan_kah() && self.simpul.is_none() && self.jari.is_none() && self.jenis_garis.is_none()
    }
    pub(crate) fn tambah_ubah(&mut self, m: &Ubah) {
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
    /// `mayor`: vektor sumbu mayor dari pusat; `awal`/`akhir`: parameter elips (radian).
    Elips { pusat: Titik, mayor: Titik, rasio: f64, awal: f64, akhir: f64 },
    /// Spline derajat 3 (atau lebih rendah bila titiknya sedikit) dengan titik kendali.
    Spline { kendali: Vec<Titik> },
    MTeks { pos: Titik, tinggi: f64, lebar: f64, sudut: f64, isi: String },
    /// TEXT rata tengah (kode 72/73) di titik `tengah`.
    TeksTengah { tengah: Titik, tinggi: f64, sudut: f64, isi: String },
    /// SOLID 3 atau 4 sudut (urutan keliling).
    Isian(Vec<Titik>),
    Arsir { batas: Vec<Vec<Titik>>, pola: String, skala: f64, sudut: f64 },
    Dimensi(Box<Dimensi>),
    Leader { simpul: Vec<Titik>, panah: f64, gaya: String },
    /// INSERT; `anggota`: entitas (indeks `Gambar::info`) yang menjadi isi blok baru buatan TELISIK.
    Sisip { nama: String, pos: Titik, skala: [f64; 2], sudut: f64, anggota: Vec<usize> },
}

impl EntitasBaru {
    pub fn jenis(&self) -> &'static str {
        match self {
            EntitasBaru::Garis(..) => "LINE",
            EntitasBaru::Polyline { .. } => "LWPOLYLINE",
            EntitasBaru::Lingkaran { .. } => "CIRCLE",
            EntitasBaru::Busur { .. } => "ARC",
            EntitasBaru::Teks { .. } | EntitasBaru::TeksTengah { .. } => "TEXT",
            EntitasBaru::Elips { .. } => "ELLIPSE",
            EntitasBaru::Spline { .. } => "SPLINE",
            EntitasBaru::MTeks { .. } => "MTEXT",
            EntitasBaru::Isian(_) => "SOLID",
            EntitasBaru::Arsir { .. } => "HATCH",
            EntitasBaru::Dimensi(_) => "DIMENSION",
            EntitasBaru::Leader { .. } => "LEADER",
            EntitasBaru::Sisip { .. } => "INSERT",
        }
    }
    /// Entitas sederhana: suntingannya diterapkan lewat tambal biasa (grip simpul/jari-jari).
    pub fn sederhana(&self) -> bool {
        matches!(self, EntitasBaru::Garis(..) | EntitasBaru::Polyline { .. } | EntitasBaru::Lingkaran { .. } | EntitasBaru::Busur { .. } | EntitasBaru::Teks { .. })
    }
    fn geo(&self) -> Geo {
        match self {
            EntitasBaru::Garis(p, q) => Geo::Simpul { v: vec![(*p, 0.0), (*q, 0.0)], tutup: false },
            EntitasBaru::Polyline { simpul, tutup } => Geo::Simpul { v: simpul.iter().map(|p| (*p, 0.0)).collect(), tutup: *tutup },
            EntitasBaru::Lingkaran { pusat, r } => Geo::Lingkaran { pusat: *pusat, r: *r, awal: 0.0, akhir: TAU },
            EntitasBaru::Busur { pusat, r, awal, akhir } => Geo::Lingkaran { pusat: *pusat, r: *r, awal: *awal, akhir: *akhir },
            EntitasBaru::Teks { pos, .. } | EntitasBaru::MTeks { pos, .. } | EntitasBaru::Sisip { pos, .. } => Geo::Sisip(*pos),
            EntitasBaru::TeksTengah { tengah, .. } => Geo::Sisip(*tengah),
            EntitasBaru::Elips { pusat, .. } => Geo::Sisip(*pusat),
            EntitasBaru::Spline { kendali: v } | EntitasBaru::Isian(v) | EntitasBaru::Leader { simpul: v, .. } => v.first().map(|p| Geo::Sisip(*p)).unwrap_or(Geo::Lain),
            EntitasBaru::Arsir { batas, .. } => batas.first().and_then(|l| l.first()).map(|p| Geo::Sisip(*p)).unwrap_or(Geo::Lain),
            EntitasBaru::Dimensi(d) => Geo::Sisip(d.p11),
        }
    }
    /// Bentuk tampil (INSERT dibentuk dari `Gambar::blok`, lihat `tambah_satu`).
    pub fn bentuk(&self) -> Vec<Bentuk> {
        match self {
            EntitasBaru::Teks { pos, tinggi, sudut, isi } => vec![Bentuk::Teks { pos: *pos, tinggi: *tinggi, sudut: *sudut, isi: isi.clone() }],
            EntitasBaru::MTeks { pos, tinggi, sudut, isi, .. } => vec![Bentuk::Teks { pos: *pos, tinggi: *tinggi, sudut: *sudut, isi: isi.clone() }],
            EntitasBaru::TeksTengah { tinggi, sudut, isi, .. } => {
                vec![Bentuk::Teks { pos: self.kiri_teks(), tinggi: *tinggi, sudut: *sudut, isi: crate::gambar::kode_persen(isi) }]
            }
            EntitasBaru::Elips { pusat, mayor, rasio, awal, akhir } => vec![Bentuk::Lintasan { titik: crate::gambar::titik_elips(*pusat, *mayor, *rasio, *awal, *akhir), tutup: false }],
            EntitasBaru::Spline { kendali } => vec![Bentuk::Lintasan { titik: spline_titik(kendali), tutup: false }],
            EntitasBaru::Isian(v) => vec![Bentuk::Isian(v.clone())],
            EntitasBaru::Arsir { batas, pola, skala, sudut } => {
                let def = crate::arsir::pola_bawaan(pola).unwrap_or_default();
                crate::arsir::bentuk(batas, &crate::arsir::pola_diatur(&def, *skala, *sudut), def.is_empty())
            }
            EntitasBaru::Dimensi(d) => d.isi.iter().flat_map(|e| e.bentuk()).collect(),
            EntitasBaru::Leader { simpul, panah, .. } => {
                let mut b = vec![Bentuk::Lintasan { titik: simpul.clone(), tutup: false }];
                if simpul.len() >= 2 {
                    let arah = [simpul[0][0] - simpul[1][0], simpul[0][1] - simpul[1][1]];
                    b.extend(crate::anotasi::panah(simpul[0], arah, *panah).bentuk());
                }
                b
            }
            EntitasBaru::Sisip { .. } => Vec::new(),
            lain => vec![bentuk_geo(lain.jenis(), &lain.geo()).expect("bentuk dasar")],
        }
    }
    /// Titik sisip kiri bawah perkiraan untuk TEXT rata tengah (lebar huruf ≈ 0,6 tinggi).
    pub fn kiri_teks(&self) -> Titik {
        let EntitasBaru::TeksTengah { tengah, tinggi, sudut, isi } = self else { return [0.0; 2] };
        let lebar = crate::gambar::kode_persen(isi).chars().count() as f64 * 0.6 * tinggi;
        let (s, c) = sudut.sin_cos();
        [tengah[0] - c * lebar / 2.0 + s * tinggi / 2.0, tengah[1] - s * lebar / 2.0 - c * tinggi / 2.0]
    }
    /// Salinan yang diubah dengan `u` (untuk entitas tidak sederhana dan isi blok).
    pub fn diubah(&self, u: &Ubah) -> EntitasBaru {
        let t = |p: &Titik| u.titik(*p);
        let k = u.faktor();
        match self {
            EntitasBaru::Garis(p, q) => EntitasBaru::Garis(t(p), t(q)),
            EntitasBaru::Polyline { simpul, tutup } => EntitasBaru::Polyline { simpul: simpul.iter().map(t).collect(), tutup: *tutup },
            EntitasBaru::Lingkaran { pusat, r } => EntitasBaru::Lingkaran { pusat: t(pusat), r: r * k },
            EntitasBaru::Busur { pusat, r, awal, akhir } => match ubah_busur(u, *pusat, *r, *awal, *akhir) {
                Bentuk::Busur { pusat, r, awal, akhir } => EntitasBaru::Busur { pusat, r, awal, akhir },
                _ => self.clone(),
            },
            EntitasBaru::Teks { pos, tinggi, sudut, isi } => EntitasBaru::Teks { pos: t(pos), tinggi: tinggi * k, sudut: u.arah(*sudut), isi: isi.clone() },
            EntitasBaru::TeksTengah { tengah, tinggi, sudut, isi } => EntitasBaru::TeksTengah { tengah: t(tengah), tinggi: tinggi * k, sudut: u.arah(*sudut), isi: isi.clone() },
            EntitasBaru::MTeks { pos, tinggi, lebar, sudut, isi } => EntitasBaru::MTeks { pos: t(pos), tinggi: tinggi * k, lebar: lebar * k, sudut: u.arah(*sudut), isi: isi.clone() },
            EntitasBaru::Elips { pusat, mayor, rasio, awal, akhir } => {
                let (a, z) = if u.cermin_kah() { ((-akhir).rem_euclid(TAU), (-awal).rem_euclid(TAU)) } else { (*awal, *akhir) };
                EntitasBaru::Elips { pusat: t(pusat), mayor: u.vektor(*mayor), rasio: *rasio, awal: a, akhir: z }
            }
            EntitasBaru::Spline { kendali } => EntitasBaru::Spline { kendali: kendali.iter().map(t).collect() },
            EntitasBaru::Isian(v) => EntitasBaru::Isian(v.iter().map(t).collect()),
            EntitasBaru::Arsir { batas, pola, skala, sudut } => {
                EntitasBaru::Arsir { batas: batas.iter().map(|l| l.iter().map(t).collect()).collect(), pola: pola.clone(), skala: skala * k, sudut: u.arah(*sudut) }
            }
            EntitasBaru::Dimensi(d) => EntitasBaru::Dimensi(Box::new(Dimensi {
                p10: t(&d.p10),
                p11: t(&d.p11),
                p13: t(&d.p13),
                p14: t(&d.p14),
                p15: t(&d.p15),
                sudut: u.arah(d.sudut),
                isi: d.isi.iter().map(|e| e.diubah(u)).collect(),
                ..(**d).clone()
            })),
            EntitasBaru::Leader { simpul, panah, gaya } => EntitasBaru::Leader { simpul: simpul.iter().map(t).collect(), panah: panah * k, gaya: gaya.clone() },
            EntitasBaru::Sisip { nama, pos, skala, sudut, anggota } => {
                let (s, c) = sudut.sin_cos();
                let x = u.vektor([c * skala[0], s * skala[0]]);
                let y = u.vektor([-s * skala[1], c * skala[1]]);
                let silang = x[0] * y[1] - x[1] * y[0];
                let sy = if silang < 0.0 { -1.0 } else { 1.0 } * y[0].hypot(y[1]);
                EntitasBaru::Sisip { nama: nama.clone(), pos: t(pos), skala: [x[0].hypot(x[1]), sy], sudut: x[1].atan2(x[0]), anggota: anggota.clone() }
            }
        }
    }
}

/// Jenis garis entitas `i` tanpa langkah urungkan sendiri (dipakai di dalam langkah lain).
pub fn atur_garis(g: &mut Gambar, i: usize, nama: &str) {
    let pola = if nama.eq_ignore_ascii_case("BYLAYER") { g.lapisan[g.info[i].lapisan].pola } else { g.indeks_pola(nama) };
    g.info[i].sunting.jenis_garis = Some(nama.to_string());
    for o in g.info[i].objek.clone() {
        g.objek[o].pola = pola;
    }
}

/// Titik kurva spline seragam terjepit dari titik kendali.
pub fn spline_titik(kendali: &[Titik]) -> Vec<Titik> {
    let (p, simpul) = spline_simpul(kendali.len());
    crate::gambar::kurva_nurbs(p, kendali, &simpul, &[])
}

/// Derajat dan vektor simpul (knot) spline terjepit seragam untuk `n` titik kendali.
pub fn spline_simpul(n: usize) -> (usize, Vec<f64>) {
    let p = n.saturating_sub(1).clamp(1, 3);
    let dalam = n.saturating_sub(p + 1);
    let mut k = vec![0.0; p + 1];
    k.extend((1..=dalam).map(|i| i as f64 / (dalam + 1) as f64));
    k.extend(std::iter::repeat_n(1.0, p + 1));
    (p, k)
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
    let k = g.info.len();
    let warna = g.lapisan[lapisan].warna;
    let pola = g.lapisan[lapisan].pola;
    let mulai = g.objek.len();
    if let EntitasBaru::Sisip { nama, pos, skala, sudut, .. } = &e {
        // Isi blok dari definisinya (koordinat lokal), lapisan "0" ikut lapisan sisipan
        let u = crate::gambar::ubah_insert(*pos, skala[0], skala[1], *sudut, [0.0, 0.0]);
        let nol = g.lapisan.iter().position(|l| l.nama == "0");
        let isi: Vec<Objek> = g.blok.get(&nama.to_uppercase()).map(|b| b.objek.clone()).unwrap_or_default();
        g.objek.extend(isi.into_iter().map(|o| {
            let ikut = Some(o.lapisan) == nol;
            Objek {
                bentuk: o.bentuk.diubah(&u),
                lapisan: if ikut { lapisan } else { o.lapisan },
                warna: if ikut { warna } else { o.warna },
                entitas: k as u32,
                pola: if ikut { pola } else { o.pola },
            }
        }));
    } else {
        g.objek.extend(e.bentuk().into_iter().map(|bentuk| Objek { bentuk, lapisan, warna, entitas: k as u32, pola }));
    }
    g.info.push(InfoEntitas {
        handle: 0,
        jenis: e.jenis().into(),
        lapisan,
        urutan: usize::MAX,
        objek: mulai..g.objek.len(),
        geo: e.geo(),
        asal: Asal::Baru(e),
        sunting: Suntingan::default(),
        ruang_kertas: false,
    });
    k
}

impl Riwayat {
    /// Entitas baru di lapisan `lapisan`. Mengembalikan indeksnya.
    pub fn tambah(&mut self, g: &mut Gambar, nama: &str, e: EntitasBaru, lapisan: usize) -> usize {
        self.mulai(g, nama, &[]);
        tambah_satu(g, e, lapisan)
    }

    /// Beberapa entitas baru sekaligus (mis. leader + teksnya), satu langkah urungkan.
    pub fn tambah_banyak(&mut self, g: &mut Gambar, nama: &str, daftar: Vec<(EntitasBaru, usize)>) -> Vec<usize> {
        self.mulai(g, nama, &[]);
        daftar.into_iter().map(|(e, l)| tambah_satu(g, e, l)).collect()
    }

    /// Atur jenis garis entitas ("BYLAYER" untuk mengikuti lapisan).
    pub fn atur_jenis_garis(&mut self, g: &mut Gambar, entitas: &[usize], nama: &str) {
        self.mulai(g, "Jenis garis", entitas);
        for &i in entitas {
            atur_garis(g, i, nama);
        }
    }

    /// Blok baru dari entitas terpilih: entitasnya dihapus dan diganti satu INSERT di `dasar`.
    pub fn buat_blok(&mut self, g: &mut Gambar, nama: &str, entitas: &[usize], dasar: Titik, lapisan: usize) -> usize {
        self.mulai(g, "Buat blok", entitas);
        let geser = Ubah::geser(-dasar[0], -dasar[1]);
        let objek: Vec<Objek> = entitas
            .iter()
            .flat_map(|&i| g.objek[g.info[i].objek.clone()].to_vec())
            .map(|mut o| {
                o.bentuk = o.bentuk.diubah(&geser);
                o
            })
            .collect();
        for &i in entitas {
            g.info[i].sunting.hapus = true;
        }
        let k = g.info.len();
        g.blok.insert(nama.to_uppercase(), crate::gambar::BlokDef { nama: nama.to_string(), objek, dari: Some(k) });
        tambah_satu(g, EntitasBaru::Sisip { nama: nama.to_string(), pos: dasar, skala: [1.0, 1.0], sudut: 0.0, anggota: entitas.to_vec() }, lapisan)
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
        g.lapisan.push(Lapisan { nama: "0".into(), warna: [255, 255, 255], tampil: true, pola: 0 });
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
