//! Model gambar untuk ditampilkan, dibaca dari DXF (crate `dxf`) atau DWG (lewat telisik-dwg.exe).
//!
//! Blok, dimensi, dan susunan (array) INSERT diuraikan menjadi bentuk dasar di ruang model.

use std::collections::HashMap;
use std::ops::Range;
use std::path::{Path, PathBuf};
use std::process::Command;

use dxf::entities::{Entity, EntityType};
use dxf::{Block, Drawing};

use crate::geometri::{ubah_busur, Ubah};
use crate::sunting::{Asal, Suntingan};
use crate::warna::aci_ke_rgb;

pub type Titik = [f64; 2];

/// Bentuk dasar yang dapat digambar. Sudut dalam radian, berlawanan arah jarum jam.
#[derive(Clone, Debug)]
pub enum Bentuk {
    Garis(Titik, Titik),
    Lintasan { titik: Vec<Titik>, tutup: bool },
    /// Busur penuh bila `akhir - awal >= 2π`.
    Busur { pusat: Titik, r: f64, awal: f64, akhir: f64 },
    Teks { pos: Titik, tinggi: f64, sudut: f64, isi: String },
    Isian(Vec<Titik>),
    Titik(Titik),
}

#[derive(Clone, Debug)]
pub struct Objek {
    pub bentuk: Bentuk,
    pub lapisan: usize,
    pub warna: [u8; 3],
    /// Indeks entitas tingkat atas pemiliknya di `Gambar::info`.
    pub entitas: u32,
}

/// Geometri dasar entitas (koordinat dunia saat dibaca), untuk grip dan suntingan.
#[derive(Clone, Debug)]
pub enum Geo {
    /// LINE (2 simpul) dan LWPOLYLINE: simpul dengan tonjolan (bulge).
    Simpul { v: Vec<(Titik, f64)>, tutup: bool },
    /// CIRCLE dan ARC; sudut radian.
    Lingkaran { pusat: Titik, r: f64, awal: f64, akhir: f64 },
    /// Titik sisip (teks, INSERT, titik, pusat elips).
    Sisip(Titik),
    Lain,
}

/// Satu entitas tingkat atas: penanda di berkas, objek tampilnya, dan suntingannya.
#[derive(Clone, Debug)]
pub struct InfoEntitas {
    /// Kode 5; 0 bila tidak ada.
    pub handle: u64,
    /// Nama jenis DXF (LINE, LWPOLYLINE, ...).
    pub jenis: String,
    pub lapisan: usize,
    /// Urutan di bagian ENTITIES (usize::MAX untuk entitas baru/salinan).
    pub urutan: usize,
    pub objek: Range<usize>,
    pub geo: Geo,
    pub asal: Asal,
    pub sunting: Suntingan,
    pub ruang_kertas: bool,
}

impl InfoEntitas {
    pub fn tampil(&self) -> bool {
        !self.ruang_kertas && !self.sunting.hapus
    }
}

#[derive(Clone, Debug)]
pub struct Lapisan {
    pub nama: String,
    pub warna: [u8; 3],
    pub tampil: bool,
}

#[derive(Default, Debug)]
pub struct Gambar {
    pub objek: Vec<Objek>,
    pub lapisan: Vec<Lapisan>,
    /// Entitas ruang model tingkat atas.
    pub entitas: usize,
    /// Entitas (termasuk di dalam blok) yang jenisnya belum ditampilkan, per jenis.
    pub dilewati: HashMap<String, usize>,
    pub ruang_kertas: usize,
    pub jenis: String,
    /// Entitas tingkat atas, berindeks sama dengan `Objek::entitas`.
    pub info: Vec<InfoEntitas>,
    /// Isi DXF sumber (hasil konversi bila DWG), untuk ditambal saat disimpan.
    pub sumber: Vec<u8>,
    /// $INSUNITS (0 = tanpa satuan, 4 = mm, 5 = cm, 6 = m).
    pub satuan: i32,
    /// Jumlah sisipan (INSERT tingkat atas di ruang model) per nama blok.
    pub sisipan: HashMap<String, usize>,
}

impl Gambar {
    pub fn jumlah_dilewati(&self) -> usize {
        self.dilewati.values().sum()
    }

    /// Batas tampil (min, maks) dari semua objek, atau None bila kosong.
    pub fn batas(&self) -> Option<(Titik, Titik)> {
        let mut b: Option<(Titik, Titik)> = None;
        let mut tambah = |p: Titik| {
            if !(p[0].is_finite() && p[1].is_finite()) {
                return;
            }
            b = Some(match b {
                None => (p, p),
                Some((a, z)) => ([a[0].min(p[0]), a[1].min(p[1])], [z[0].max(p[0]), z[1].max(p[1])]),
            });
        };
        for o in &self.objek {
            match &o.bentuk {
                Bentuk::Garis(a, z) => {
                    tambah(*a);
                    tambah(*z)
                }
                Bentuk::Lintasan { titik, .. } | Bentuk::Isian(titik) => titik.iter().for_each(|p| tambah(*p)),
                Bentuk::Busur { pusat, r, .. } => {
                    tambah([pusat[0] - r, pusat[1] - r]);
                    tambah([pusat[0] + r, pusat[1] + r])
                }
                Bentuk::Teks { pos, .. } | Bentuk::Titik(pos) => tambah(*pos),
            }
        }
        b
    }
}

/// Membaca berkas DXF atau DWG.
pub fn baca(jalur: &Path) -> Result<Gambar, String> {
    let mut kepala = [0u8; 6];
    let dwg = std::fs::File::open(jalur)
        .and_then(|mut f| std::io::Read::read_exact(&mut f, &mut kepala))
        .map(|_| kepala.starts_with(b"AC10"))
        .map_err(|e| format!("Berkas tidak dapat dibuka: {e}"))?;
    if !dwg {
        let mut g = baca_dxf(jalur)?;
        g.jenis = "DXF".into();
        return Ok(g);
    }
    let sementara = std::env::temp_dir().join(format!("telisik-{}-{}.dxf", std::process::id(), waktu_nano()));
    let hasil = Command::new(telisik_dwg())
        .arg(jalur)
        .arg(&sementara)
        .output()
        .map_err(|e| format!("telisik-dwg.exe tidak dapat dijalankan: {e}"))?;
    let g = if hasil.status.success() {
        baca_dxf(&sementara)
    } else {
        let alasan = String::from_utf8_lossy(&hasil.stderr);
        let alasan = alasan.lines().find(|b| !b.starts_with("CATATAN:")).unwrap_or("").trim();
        Err(format!("Berkas DWG {} tidak dapat dibaca. {alasan}", versi_dwg(&kepala)))
    };
    let _ = std::fs::remove_file(&sementara);
    let mut g = g?;
    g.jenis = format!("DWG {}", versi_dwg(&kepala));
    Ok(g)
}

fn waktu_nano() -> u128 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_nanos()).unwrap_or(0)
}

/// telisik-dwg.exe: dari TELISIK_DWG, atau di samping program ini.
fn telisik_dwg() -> PathBuf {
    if let Some(j) = std::env::var_os("TELISIK_DWG") {
        return j.into();
    }
    std::env::current_exe()
        .ok()
        .and_then(|e| e.parent().map(|d| d.join("telisik-dwg.exe")))
        .unwrap_or_else(|| "telisik-dwg.exe".into())
}

fn versi_dwg(kepala: &[u8; 6]) -> &'static str {
    match kepala {
        b"AC1012" => "R13",
        b"AC1014" => "R14",
        b"AC1015" => "2000",
        b"AC1018" => "2004",
        b"AC1021" => "2007",
        b"AC1024" => "2010",
        b"AC1027" => "2013",
        b"AC1032" => "2018",
        _ => "tak dikenal",
    }
}

/// Teks DXF tanpa isi TABLE bernama `nama` (TABLE..ENDTAB tetap ada, kosong).
fn buang_tabel(teks: &str, nama: &str) -> Option<String> {
    let baris: Vec<&str> = teks.lines().collect();
    let mut keluar = Vec::with_capacity(baris.len());
    let (mut i, mut ketemu) = (0, false);
    while i + 1 < baris.len() {
        let (k, v) = (baris[i].trim(), baris[i + 1].trim());
        if k == "0" && v == "TABLE" && baris.get(i + 3).map(|x| x.trim()) == Some(nama) {
            keluar.extend_from_slice(&baris[i..i + 4]);
            i += 4;
            while i + 1 < baris.len() && !(baris[i].trim() == "0" && baris[i + 1].trim() == "ENDTAB") {
                i += 2;
            }
            ketemu = true;
            continue;
        }
        keluar.push(baris[i]);
        keluar.push(baris[i + 1]);
        i += 2;
    }
    ketemu.then(|| keluar.join("\n"))
}

fn baca_dxf(jalur: &Path) -> Result<Gambar, String> {
    let d = match Drawing::load_file(jalur) {
        // Satu teks bukan UTF-8 sah (libdxfrw kadang menulis bita mentah) membuat crate
        // menolak seluruh berkas; muat ulang dengan bita rusak diganti tanda �.
        // shortcut: penggantian anggap UTF-8, jadi DXF lama ber-codepage ANSI kehilangan huruf
        // non-ASCII-nya pada jalur cadangan ini saja.
        Err(dxf::DxfError::MalformedString) => {
            let bita = std::fs::read(jalur).map_err(|e| format!("DXF tidak dapat dibaca: {e}"))?;
            let teks = String::from_utf8_lossy(&bita).into_owned();
            Drawing::load_with_encoding(&mut teks.as_bytes(), encoding_rs::UTF_8)
        }
        // DIMSTYLE R12 memakai kode 5 untuk nama blok panah, sedangkan crate membacanya
        // sebagai handle; tabel DIMSTYLE dibuang (tidak dipakai untuk tampilan) lalu dimuat ulang.
        Err(e @ dxf::DxfError::ParseError(_)) => {
            let bita = std::fs::read(jalur).map_err(|e| format!("DXF tidak dapat dibaca: {e}"))?;
            let teks = String::from_utf8_lossy(&bita);
            match buang_tabel(&teks, "DIMSTYLE") {
                Some(t) => Drawing::load_with_encoding(&mut t.as_bytes(), encoding_rs::UTF_8),
                None => Err(e),
            }
        }
        hasil => hasil,
    }
    .map_err(|e| format!("DXF tidak dapat dibaca: {e}"))?;
    let mut p = Penyusun { g: Gambar::default(), indeks_lapisan: HashMap::new(), blok: HashMap::new(), kini: 0 };
    p.g.sumber = std::fs::read(jalur).map_err(|e| format!("DXF tidak dapat dibaca: {e}"))?;
    p.g.satuan = d.header.default_drawing_units as i32;
    for l in d.layers() {
        let warna = l.color.index().map(aci_ke_rgb).unwrap_or([255, 255, 255]);
        // Warna negatif pada tabel lapisan berarti lapisan dimatikan
        let tampil = l.is_layer_on && !l.color.is_turned_off();
        p.lapisan(&l.name, Some((warna, tampil)));
    }
    p.lapisan("0", None);
    for b in d.blocks() {
        p.blok.insert(b.name.to_uppercase(), b);
    }
    for (urutan, e) in d.entities().enumerate() {
        let mulai = p.g.objek.len();
        p.kini = p.g.info.len() as u32;
        let kertas = e.common.is_in_paper_space;
        if kertas {
            p.g.ruang_kertas += 1;
        } else {
            p.g.entitas += 1;
            if let EntityType::Insert(i) = &e.specific {
                *p.g.sisipan.entry(i.name.clone()).or_default() += 1;
            }
            p.entitas(e, &Ubah::SATUAN, None, 0);
        }
        let objek = mulai..p.g.objek.len();
        // Grip simpul/jari hanya untuk entitas yang tampil sebagai satu bentuk
        let geo = if objek.len() == 1 { geo_dari(e) } else { geo_dari(e).sisip_saja() };
        let lapisan = p.lapisan(&e.common.layer, None);
        p.g.info.push(InfoEntitas {
            handle: e.common.handle.0,
            jenis: nama_jenis(&e.specific).to_string(),
            lapisan,
            urutan,
            objek,
            geo,
            asal: Asal::Berkas,
            sunting: Suntingan::default(),
            ruang_kertas: kertas,
        });
    }
    Ok(p.g)
}

struct Penyusun<'a> {
    g: Gambar,
    indeks_lapisan: HashMap<String, usize>,
    blok: HashMap<String, &'a Block>,
    /// Entitas tingkat atas yang sedang diuraikan.
    kini: u32,
}

const BATAS_SARANG: u32 = 16;

impl<'a> Penyusun<'a> {
    fn lapisan(&mut self, nama: &str, isi: Option<([u8; 3], bool)>) -> usize {
        let kunci = nama.to_uppercase();
        if let Some(&i) = self.indeks_lapisan.get(&kunci) {
            return i;
        }
        let (warna, tampil) = isi.unwrap_or(([255, 255, 255], true));
        self.g.lapisan.push(Lapisan { nama: nama.to_string(), warna, tampil });
        self.indeks_lapisan.insert(kunci, self.g.lapisan.len() - 1);
        self.g.lapisan.len() - 1
    }

    /// `induk`: lapisan dan warna INSERT pembungkus (untuk lapisan "0" dan warna BYBLOCK).
    fn entitas(&mut self, e: &Entity, u: &Ubah, induk: Option<(usize, [u8; 3])>, sarang: u32) {
        let mut lap = self.lapisan(&e.common.layer, None);
        if let Some((li, _)) = induk {
            if e.common.layer == "0" {
                lap = li;
            }
        }
        let warna = if e.common.color.is_by_layer() {
            self.g.lapisan[lap].warna
        } else if e.common.color.is_by_block() {
            induk.map(|(_, w)| w).unwrap_or([255, 255, 255])
        } else {
            e.common.color.index().map(aci_ke_rgb).unwrap_or(self.g.lapisan[lap].warna)
        };
        let kini = self.kini;
        let taruh = |b: Bentuk, g: &mut Gambar| g.objek.push(Objek { bentuk: b, lapisan: lap, warna, entitas: kini });

        match &e.specific {
            EntityType::Line(l) => taruh(Bentuk::Garis(u.titik(xy(&l.p1)), u.titik(xy(&l.p2))), &mut self.g),
            EntityType::Circle(c) => {
                let b = ubah_busur(u, xy(&c.center), c.radius, 0.0, std::f64::consts::TAU);
                taruh(b, &mut self.g)
            }
            EntityType::Arc(a) => {
                let (awal, mut akhir) = (a.start_angle.to_radians(), a.end_angle.to_radians());
                if akhir <= awal {
                    akhir += std::f64::consts::TAU;
                }
                taruh(ubah_busur(u, xy(&a.center), a.radius, awal, akhir), &mut self.g)
            }
            EntityType::LwPolyline(p) => {
                let v: Vec<(Titik, f64)> = p.vertices.iter().map(|v| ([v.x, v.y], v.bulge)).collect();
                taruh(lintasan_bulge(u, &v, p.flags & 1 != 0), &mut self.g)
            }
            EntityType::Polyline(p) => {
                if p.flags & (16 | 64) != 0 {
                    // shortcut: mesh dan polyface 3D dilewati di R0; tampilkan bila dibutuhkan
                    *self.g.dilewati.entry("POLYLINE 3D".into()).or_default() += 1;
                    return;
                }
                let v: Vec<(Titik, f64)> = p.vertices().map(|v| (xy(&v.location), v.bulge)).collect();
                taruh(lintasan_bulge(u, &v, p.flags & 1 != 0), &mut self.g)
            }
            EntityType::Ellipse(el) => {
                let pusat = xy(&el.center);
                let mayor = [el.major_axis.x, el.major_axis.y];
                let minor = [-mayor[1] * el.minor_axis_ratio, mayor[0] * el.minor_axis_ratio];
                let (t0, mut t1) = (el.start_parameter, el.end_parameter);
                if t1 <= t0 {
                    t1 += std::f64::consts::TAU;
                }
                // shortcut: elips dipecah 72 ruas per putaran; ganti dengan bentuk Elips bila perlu tajam saat zoom dekat
                let n = (((t1 - t0) / std::f64::consts::TAU) * 72.0).ceil().max(8.0) as usize;
                let titik = (0..=n)
                    .map(|i| {
                        let t = t0 + (t1 - t0) * i as f64 / n as f64;
                        u.titik([pusat[0] + mayor[0] * t.cos() + minor[0] * t.sin(), pusat[1] + mayor[1] * t.cos() + minor[1] * t.sin()])
                    })
                    .collect();
                taruh(Bentuk::Lintasan { titik, tutup: false }, &mut self.g)
            }
            EntityType::Spline(s) => {
                let titik = spline(s).into_iter().map(|p| u.titik(p)).collect::<Vec<_>>();
                if titik.len() >= 2 {
                    taruh(Bentuk::Lintasan { titik, tutup: false }, &mut self.g)
                }
            }
            EntityType::Text(t) => {
                // shortcut: perataan teks (tengah/kanan) belum dipakai; posisi = titik sisip
                let (pos, tinggi, sudut) = teks_ubah(u, xy(&t.location), t.text_height, t.rotation.to_radians());
                taruh(Bentuk::Teks { pos, tinggi, sudut, isi: kode_persen(&t.value) }, &mut self.g)
            }
            EntityType::MText(t) => {
                let sudut = if t.rotation_angle != 0.0 { t.rotation_angle.to_radians() } else { t.x_axis_direction.y.atan2(t.x_axis_direction.x) };
                let (pos, tinggi, sudut) = teks_ubah(u, xy(&t.insertion_point), t.initial_text_height, sudut);
                let isi = bersihkan_mtext(&format!("{}{}", t.extended_text.concat(), t.text));
                taruh(Bentuk::Teks { pos, tinggi, sudut, isi }, &mut self.g)
            }
            EntityType::Solid(s) => {
                // Urutan sudut SOLID: 1-2-4-3
                let t = [&s.first_corner, &s.second_corner, &s.fourth_corner, &s.third_corner].map(|p| u.titik(xy(p)));
                taruh(Bentuk::Isian(t.to_vec()), &mut self.g)
            }
            EntityType::Face3D(f) => {
                let t = [&f.first_corner, &f.second_corner, &f.third_corner, &f.fourth_corner].map(|p| u.titik(xy(p)));
                taruh(Bentuk::Lintasan { titik: t.to_vec(), tutup: true }, &mut self.g)
            }
            EntityType::ModelPoint(p) => taruh(Bentuk::Titik(u.titik(xy(&p.location))), &mut self.g),
            EntityType::Insert(ins) => {
                if sarang >= BATAS_SARANG {
                    return;
                }
                let Some(&blok) = self.blok.get(&ins.name.to_uppercase()) else { return };
                let (kol, bar) = (ins.column_count.max(1), ins.row_count.max(1));
                let rot = ins.rotation.to_radians();
                for i in 0..kol {
                    for j in 0..bar {
                        // Susunan dihitung dalam sumbu yang sudah diputar
                        let dx = i as f64 * ins.column_spacing;
                        let dy = j as f64 * ins.row_spacing;
                        let (s, c) = rot.sin_cos();
                        let sisip = [ins.location.x + dx * c - dy * s, ins.location.y + dx * s + dy * c];
                        let lokal = ubah_insert(sisip, ins.x_scale_factor, ins.y_scale_factor, rot, xy(&blok.base_point));
                        let u2 = u.gabung(&lokal);
                        for be in &blok.entities {
                            self.entitas(be, &u2, Some((lap, warna)), sarang + 1);
                        }
                    }
                }
                for at in ins.attributes() {
                    let (pos, tinggi, sudut) = teks_ubah(u, xy(&at.location), at.text_height, at.rotation.to_radians());
                    taruh(Bentuk::Teks { pos, tinggi, sudut, isi: kode_persen(&at.value) }, &mut self.g)
                }
            }
            EntityType::RotatedDimension(dm) => self.blok_dimensi(&dm.dimension_base.block_name, u, lap, warna, sarang),
            EntityType::RadialDimension(dm) => self.blok_dimensi(&dm.dimension_base.block_name, u, lap, warna, sarang),
            EntityType::DiameterDimension(dm) => self.blok_dimensi(&dm.dimension_base.block_name, u, lap, warna, sarang),
            EntityType::AngularThreePointDimension(dm) => self.blok_dimensi(&dm.dimension_base.block_name, u, lap, warna, sarang),
            EntityType::OrdinateDimension(dm) => self.blok_dimensi(&dm.dimension_base.block_name, u, lap, warna, sarang),
            // Definisi atribut hanya cetakan di dalam blok; nilainya tampil lewat INSERT
            EntityType::AttributeDefinition(_) => {}
            lain => {
                let nama = format!("{lain:?}").split(['(', ' ', '{']).next().unwrap_or("?").to_uppercase();
                *self.g.dilewati.entry(nama).or_default() += 1;
            }
        }
    }

    /// Dimensi digambar dari blok anonim (*Dn) yang sudah berisi garis, panah, dan teksnya.
    fn blok_dimensi(&mut self, nama: &str, u: &Ubah, lap: usize, warna: [u8; 3], sarang: u32) {
        if let Some(&blok) = self.blok.get(&nama.to_uppercase()) {
            for be in &blok.entities {
                self.entitas(be, u, Some((lap, warna)), sarang + 1);
            }
        } else {
            *self.g.dilewati.entry("DIMENSION".into()).or_default() += 1;
        }
    }
}

impl Geo {
    fn sisip_saja(self) -> Geo {
        match self {
            Geo::Simpul { v, .. } => v.first().map(|p| Geo::Sisip(p.0)).unwrap_or(Geo::Lain),
            Geo::Lingkaran { pusat, .. } => Geo::Sisip(pusat),
            g => g,
        }
    }
}

fn geo_dari(e: &Entity) -> Geo {
    match &e.specific {
        EntityType::Line(l) => Geo::Simpul { v: vec![(xy(&l.p1), 0.0), (xy(&l.p2), 0.0)], tutup: false },
        EntityType::LwPolyline(p) => Geo::Simpul { v: p.vertices.iter().map(|v| ([v.x, v.y], v.bulge)).collect(), tutup: p.flags & 1 != 0 },
        EntityType::Circle(c) => Geo::Lingkaran { pusat: xy(&c.center), r: c.radius, awal: 0.0, akhir: std::f64::consts::TAU },
        EntityType::Arc(a) => {
            let (awal, mut akhir) = (a.start_angle.to_radians(), a.end_angle.to_radians());
            if akhir <= awal {
                akhir += std::f64::consts::TAU;
            }
            Geo::Lingkaran { pusat: xy(&a.center), r: a.radius, awal, akhir }
        }
        EntityType::Text(t) => Geo::Sisip(xy(&t.location)),
        EntityType::MText(t) => Geo::Sisip(xy(&t.insertion_point)),
        EntityType::Insert(i) => Geo::Sisip(xy(&i.location)),
        EntityType::ModelPoint(p) => Geo::Sisip(xy(&p.location)),
        EntityType::Ellipse(el) => Geo::Sisip(xy(&el.center)),
        _ => Geo::Lain,
    }
}

/// Nama jenis DXF untuk penanda tambal.
pub fn nama_jenis(e: &EntityType) -> &'static str {
    match e {
        EntityType::Line(_) => "LINE",
        EntityType::Circle(_) => "CIRCLE",
        EntityType::Arc(_) => "ARC",
        EntityType::LwPolyline(_) => "LWPOLYLINE",
        EntityType::Polyline(_) => "POLYLINE",
        EntityType::Ellipse(_) => "ELLIPSE",
        EntityType::Spline(_) => "SPLINE",
        EntityType::Text(_) => "TEXT",
        EntityType::MText(_) => "MTEXT",
        EntityType::Solid(_) => "SOLID",
        EntityType::Face3D(_) => "3DFACE",
        EntityType::ModelPoint(_) => "POINT",
        EntityType::Insert(_) => "INSERT",
        EntityType::Leader(_) => "LEADER",
        EntityType::Trace(_) => "TRACE",
        EntityType::Image(_) => "IMAGE",
        EntityType::RotatedDimension(_)
        | EntityType::RadialDimension(_)
        | EntityType::DiameterDimension(_)
        | EntityType::AngularThreePointDimension(_)
        | EntityType::OrdinateDimension(_) => "DIMENSION",
        _ => "",
    }
}

fn xy(p: &dxf::Point) -> Titik {
    [p.x, p.y]
}

/// Ubah lokal sebuah INSERT: geser titik dasar blok, skala, putar, lalu ke titik sisip.
fn ubah_insert(sisip: Titik, sx: f64, sy: f64, rot: f64, dasar: Titik) -> Ubah {
    let (s, c) = rot.sin_cos();
    let (a, b, d, e) = (c * sx, -s * sy, s * sx, c * sy);
    Ubah { a, b, c: sisip[0] - a * dasar[0] - b * dasar[1], d, e, f: sisip[1] - d * dasar[0] - e * dasar[1] }
}

/// Polyline dengan bulge: ruas lengkung dipecah menjadi titik (sekitar 5° per ruas).
pub(crate) fn lintasan_bulge(u: &Ubah, v: &[(Titik, f64)], tutup: bool) -> Bentuk {
    let mut titik = Vec::with_capacity(v.len());
    let n = v.len();
    let ruas = if tutup { n } else { n.saturating_sub(1) };
    for i in 0..n {
        let (p, bulge) = v[i];
        titik.push(u.titik(p));
        if i < ruas && bulge.abs() > 1e-9 {
            let q = v[(i + 1) % n].0;
            let theta = 4.0 * bulge.atan(); // sudut pusat, bertanda
            let tali = (q[0] - p[0]).hypot(q[1] - p[1]);
            if tali < 1e-12 {
                continue;
            }
            let r = tali / (2.0 * (theta / 2.0).sin().abs());
            let tengah = [(p[0] + q[0]) / 2.0, (p[1] + q[1]) / 2.0];
            let jarak_pusat = r * (theta / 2.0).cos();
            let arah = [(q[0] - p[0]) / tali, (q[1] - p[1]) / tali];
            let tanda = if theta > 0.0 { 1.0 } else { -1.0 };
            let pusat = [tengah[0] - arah[1] * jarak_pusat * tanda, tengah[1] + arah[0] * jarak_pusat * tanda];
            let a0 = (p[1] - pusat[1]).atan2(p[0] - pusat[0]);
            let m = ((theta.abs() / 5f64.to_radians()).ceil() as usize).max(2);
            for k in 1..m {
                let a = a0 + theta * k as f64 / m as f64;
                titik.push(u.titik([pusat[0] + r * a.cos(), pusat[1] + r * a.sin()]));
            }
        }
    }
    Bentuk::Lintasan { titik, tutup }
}

fn teks_ubah(u: &Ubah, pos: Titik, tinggi: f64, sudut: f64) -> (Titik, f64, f64) {
    let s = u.skala_seragam().unwrap_or_else(|| u.det().abs().sqrt());
    (u.titik(pos), tinggi * s, sudut + u.sudut())
}

/// Titik-titik spline B (algoritme de Boor); tanpa simpul yang sah, pakai titik pas atau titik kendali.
fn spline(s: &dxf::entities::Spline) -> Vec<Titik> {
    let p = s.degree_of_curve.max(1) as usize;
    let kendali: Vec<Titik> = s.control_points.iter().map(xy).collect();
    let simpul = &s.knot_values;
    if kendali.len() <= p || simpul.len() != kendali.len() + p + 1 {
        let pas: Vec<Titik> = s.fit_points.iter().map(xy).collect();
        return if pas.len() >= 2 { pas } else { kendali };
    }
    let bobot: Vec<f64> = if s.weight_values.len() == kendali.len() { s.weight_values.clone() } else { vec![1.0; kendali.len()] };
    let (t0, t1) = (simpul[p], simpul[kendali.len()]);
    let n = (kendali.len() * 8).clamp(16, 2000);
    (0..=n)
        .map(|i| {
            let t = (t0 + (t1 - t0) * i as f64 / n as f64).min(t1 - 1e-12 * (t1 - t0).abs().max(1.0)).max(t0);
            let mut k = p;
            while k + 1 < kendali.len() && simpul[k + 1] <= t {
                k += 1;
            }
            // Titik homogen (x·w, y·w, w)
            let mut d: Vec<[f64; 3]> = (0..=p).map(|j| {
                let c = kendali[j + k - p];
                let w = bobot[j + k - p];
                [c[0] * w, c[1] * w, w]
            }).collect();
            for r in 1..=p {
                for j in (r..=p).rev() {
                    let i = j + k - p;
                    let pembagi = simpul[i + p + 1 - r] - simpul[i];
                    let a = if pembagi.abs() < 1e-14 { 0.0 } else { (t - simpul[i]) / pembagi };
                    for q in 0..3 {
                        d[j][q] = (1.0 - a) * d[j - 1][q] + a * d[j][q];
                    }
                }
            }
            let w = if d[p][2].abs() < 1e-14 { 1.0 } else { d[p][2] };
            [d[p][0] / w, d[p][1] / w]
        })
        .collect()
}

/// Membuang kode format MText (\P, {\fArial;...}, \H2.5x;, dsb.) menjadi teks biasa.
fn bersihkan_mtext(s: &str) -> String {
    let mut hasil = String::with_capacity(s.len());
    let mut it = s.chars().peekable();
    while let Some(c) = it.next() {
        match c {
            '{' | '}' => {}
            '\\' => match it.next() {
                Some('P') | Some('X') => hasil.push('\n'),
                Some('~') => hasil.push(' '),
                Some(k @ ('\\' | '{' | '}')) => hasil.push(k),
                Some('S') => {
                    // Pecahan bertumpuk: a^b atau a/b menjadi a/b
                    for k in it.by_ref() {
                        if k == ';' {
                            break;
                        }
                        hasil.push(if k == '^' || k == '#' { '/' } else { k });
                    }
                }
                Some('A' | 'C' | 'c' | 'F' | 'f' | 'H' | 'Q' | 'T' | 'W' | 'p') => {
                    for k in it.by_ref() {
                        if k == ';' {
                            break;
                        }
                    }
                }
                Some(_) | None => {} // \L, \O, \K, dst.: penanda gaya tanpa isi
            },
            _ => hasil.push(c),
        }
    }
    kode_persen(&hasil)
}

/// Kode kontrol teks AutoCAD: %%d °, %%c ⌀, %%p ±, %%% %; %%u dan %%o (garis bawah/atas) dibuang.
fn kode_persen(s: &str) -> String {
    if !s.contains("%%") {
        return s.to_string();
    }
    let mut hasil = String::with_capacity(s.len());
    let mut it = s.chars().peekable();
    while let Some(c) = it.next() {
        if c != '%' || it.peek() != Some(&'%') {
            hasil.push(c);
            continue;
        }
        it.next();
        match it.next().map(|k| k.to_ascii_lowercase()) {
            Some('d') => hasil.push('°'),
            Some('c') => hasil.push('⌀'),
            Some('p') => hasil.push('±'),
            Some('%') => hasil.push('%'),
            _ => {}
        }
    }
    hasil
}

#[cfg(test)]
mod uji {
    use super::*;

    #[test]
    fn mtext_dibersihkan() {
        assert_eq!(bersihkan_mtext(r"{\fArial|b1;KAMAR}\PTIDUR 3x4"), "KAMAR\nTIDUR 3x4");
        assert_eq!(bersihkan_mtext(r"\H2.5x;%%c12-150"), "⌀12-150");
        assert_eq!(bersihkan_mtext(r"\S1^2;"), "1/2");
        assert_eq!(kode_persen("%%UHYDRANT PILLAR DETAIL"), "HYDRANT PILLAR DETAIL");
        assert_eq!(kode_persen("90%%d, 50%%%"), "90°, 50%");
    }

    #[test]
    fn bulge_setengah_lingkaran() {
        // Bulge 1 = setengah lingkaran dari (0,0) ke (2,0), pusat (1,0), jari-jari 1, melengkung ke bawah (CCW)
        let Bentuk::Lintasan { titik, .. } = lintasan_bulge(&Ubah::SATUAN, &[([0.0, 0.0], 1.0), ([2.0, 0.0], 0.0)], false) else { panic!() };
        for p in &titik {
            assert!(((p[0] - 1.0).hypot(p[1]) - 1.0).abs() < 1e-9);
            assert!(p[1] <= 1e-9);
        }
        assert_eq!(*titik.last().unwrap(), [2.0, 0.0]);
    }

    #[test]
    fn insert_diputar_dan_dicermin() {
        let u = ubah_insert([10.0, 0.0], 1.0, 1.0, std::f64::consts::FRAC_PI_2, [0.0, 0.0]);
        let p = u.titik([1.0, 0.0]);
        assert!((p[0] - 10.0).abs() < 1e-12 && (p[1] - 1.0).abs() < 1e-12);
        // Cermin sumbu X: busur 0..90° menjadi 90..180°
        let m = ubah_insert([0.0, 0.0], -1.0, 1.0, 0.0, [0.0, 0.0]);
        let Bentuk::Busur { awal, akhir, .. } = ubah_busur(&m, [0.0, 0.0], 1.0, 0.0, std::f64::consts::FRAC_PI_2) else { panic!() };
        let tengah = (awal + akhir) / 2.0;
        assert!((tengah.cos() + 0.7071).abs() < 1e-3 && (tengah.sin() - 0.7071).abs() < 1e-3);
    }
}
