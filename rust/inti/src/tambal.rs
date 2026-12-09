//! Menyimpan suntingan ke DXF dengan metode tambal teks (sama dengan versi C++):
//! hanya nilai entitas yang diubah yang ditulis ulang, entitas yang dihapus dibuang,
//! salinan dan entitas baru disisipkan sebelum akhir bagian ENTITIES; seluruh isi
//! lain berkas tetap sama persis.

use std::collections::{BTreeMap, HashMap, HashSet};

use crate::gambar::{Gambar, Titik};
use crate::anotasi::{Dimensi, JenisDimensi};
use crate::geometri::Ubah;
use crate::sunting::{Asal, EntitasBaru, Suntingan};

pub struct HasilTambal {
    pub isi: Vec<u8>,
    /// Entitas berkas yang diubah/dihapus.
    pub diterapkan: usize,
    /// Salinan dan entitas baru yang ditulis.
    pub ditambah: usize,
    /// Entitas yang tidak dapat dicocokkan di berkas.
    pub gagal: Vec<String>,
}

/// Menambal `g.sumber` dengan semua suntingan di `g.info`.
pub fn tambal(g: &Gambar) -> Result<HasilTambal, String> {
    if g.sumber.starts_with(b"AutoCAD Binary DXF") {
        return Err("DXF biner belum didukung untuk disimpan. Simpan ulang sebagai DXF ASCII di aplikasi asalnya.".into());
    }
    let mut t = Tambal::baru(&g.sumber).ok_or("Isi DXF tidak dapat diurai.")?;
    if !t.cari_entitas() {
        return Err("Bagian ENTITIES pada DXF tidak dapat dibaca.".into());
    }
    t.baca_kepala();
    t.cari_blok();
    let mut hasil = HasilTambal { isi: Vec::new(), diterapkan: 0, ditambah: 0, gagal: Vec::new() };

    // Teks salinan diambil dari isi asli sebelum entitas asalnya ditambal
    let mut tambahan: Vec<Vec<Vec<u8>>> = Vec::new();
    for info in &g.info {
        if info.sunting.hapus {
            continue;
        }
        match &info.asal {
            Asal::Salinan(sumber) => {
                let asal = &g.info[*sumber];
                match t.cocokkan(asal.handle, &asal.jenis, asal.urutan).and_then(|b| t.tulis_salinan(b, &info.sunting)) {
                    Some(l) => tambahan.push(l),
                    None => hasil.gagal.push(format!("salinan {} (urutan {})", asal.jenis, asal.urutan + 1)),
                }
            }
            Asal::Baru(e) => {
                let lapisan = t.nama_lapisan(&g.lapisan[info.lapisan].nama);
                match t.tulis_baru(e, &lapisan, &info.sunting, g) {
                    Some(l) => tambahan.push(l),
                    None => hasil.gagal.push(format!("{} baru", e.jenis())),
                }
            }
            Asal::Berkas => {}
        }
    }
    for info in &g.info {
        if !matches!(info.asal, Asal::Berkas) || info.sunting.kosong() {
            continue;
        }
        let Some(b) = t.cocokkan(info.handle, &info.jenis, info.urutan) else {
            hasil.gagal.push(format!("{} urutan {}", info.jenis, info.urutan + 1));
            continue;
        };
        let blok = t.blok[b].clone();
        if info.sunting.hapus {
            for p in blok.awal..blok.akhir {
                t.hapus_baris.insert(t.pasangan[p].baris_kode);
                t.hapus_baris.insert(t.pasangan[p].baris_nilai);
            }
        } else {
            t.ubah_blok(blok.awal, blok.akhir, &blok.jenis, &info.sunting);
        }
        hasil.diterapkan += 1;
    }
    let akhir = t.pasangan[t.akhir_seksi].baris_kode;
    for l in tambahan {
        t.sebelum_baris.entry(akhir).or_default().extend(l);
        hasil.ditambah += 1;
    }
    t.tutup_blok();
    t.perbarui_handseed();
    hasil.isi = t.hasil();
    Ok(hasil)
}

#[derive(Clone, Copy)]
struct Pasangan {
    kode: i32,
    baris_kode: usize,
    baris_nilai: usize,
}

#[derive(Clone)]
struct Blok {
    awal: usize,
    akhir: usize,
    jenis: String,
    handle: u64,
    urutan: usize,
}

struct Tambal {
    baris: Vec<Vec<u8>>,
    pasangan: Vec<Pasangan>,
    blok: Vec<Blok>,
    hapus_baris: HashSet<usize>,
    sebelum_baris: BTreeMap<usize, Vec<Vec<u8>>>,
    setelah_baris: BTreeMap<usize, Vec<Vec<u8>>>,
    akhir_seksi: usize,
    akhiran_baris_baru: bool,
    crlf: bool,
    versi: String,
    pasangan_handseed: Option<usize>,
    handle_berikut: u64,
    handle_awal: u64,
    ada_handle: bool,
    pemilik: String,
    /// Pasangan ENDSEC bagian BLOCKS, dan "0 SECTION" bagian ENTITIES.
    akhir_blok: Option<usize>,
    seksi_entitas: usize,
    /// Pasangan ENDTAB tabel BLOCK_RECORD, handle tabelnya, dan pasangan kode 70 jumlahnya.
    akhir_brec: Option<usize>,
    tabel_brec: String,
    jumlah_brec: Option<usize>,
    nama_blok: HashSet<String>,
    blok_ditulis: HashSet<String>,
    nomor_d: u64,
    def_blok: Vec<Vec<u8>>,
    rec_blok: Vec<Vec<u8>>,
    rec_baru: usize,
}

fn bersih(b: &[u8]) -> &[u8] {
    let awal = b.iter().position(|c| !c.is_ascii_whitespace()).unwrap_or(b.len());
    let akhir = b.iter().rposition(|c| !c.is_ascii_whitespace()).map_or(awal, |i| i + 1);
    &b[awal..akhir.max(awal)]
}

fn besar(b: &[u8]) -> String {
    String::from_utf8_lossy(bersih(b)).to_uppercase()
}

/// Angka DXF: paling banyak 10 desimal, tanpa nol di belakang.
pub fn angka_dxf(v: f64) -> Vec<u8> {
    let v = if v.abs() < 1e-12 { 0.0 } else { v };
    let mut s = format!("{v:.10}");
    if s.contains('.') {
        while s.ends_with('0') {
            s.pop();
        }
        if s.ends_with('.') {
            s.pop();
        }
    }
    if s == "-0" {
        s = "0".into();
    }
    s.into_bytes()
}

fn derajat_normal(mut a: f64) -> f64 {
    a %= 360.0;
    if a < 0.0 {
        a += 360.0;
    }
    if a >= 360.0 - 1e-10 {
        0.0
    } else {
        a
    }
}

/// Kode X titik yang ikut diubah untuk tiap jenis (Y = X + 10).
fn kode_titik(jenis: &str, sub: &str, kode: i32) -> bool {
    if !(10..=18).contains(&kode) {
        return false;
    }
    match (sub, jenis) {
        ("VERTEX", _) => kode == 10,
        ("ATTRIB", _) => kode == 10 || kode == 11,
        (_, "POLYLINE") => false, // titik 10 POLYLINE = titik elevasi semu
        (_, "MTEXT" | "ELLIPSE" | "RAY" | "XLINE") => kode == 10, // 11 = vektor arah
        (_, "SPLINE") => kode == 10 || kode == 11,                // 12/13 = vektor singgung
        _ => true,
    }
}

fn kv(l: &mut Vec<Vec<u8>>, kode: i32, nilai: &[u8]) {
    l.push(format!("{kode:>3}").into_bytes());
    l.push(nilai.to_vec());
}

impl Tambal {
    fn baru(isi: &[u8]) -> Option<Tambal> {
        let crlf = isi.windows(2).any(|w| w == b"\r\n");
        let mut baris: Vec<Vec<u8>> = isi.split(|&c| c == b'\n').map(|l| l.to_vec()).collect();
        let akhiran_baris_baru = baris.last().is_some_and(|l| l.is_empty());
        if akhiran_baris_baru {
            baris.pop();
        }
        let mut pasangan = Vec::with_capacity(baris.len() / 2);
        let mut i = 0;
        while i + 1 < baris.len() {
            let kode: i32 = std::str::from_utf8(bersih(&baris[i])).ok()?.parse().ok()?;
            pasangan.push(Pasangan { kode, baris_kode: i, baris_nilai: i + 1 });
            i += 2;
        }
        Some(Tambal {
            baris,
            pasangan,
            blok: Vec::new(),
            hapus_baris: HashSet::new(),
            sebelum_baris: BTreeMap::new(),
            setelah_baris: BTreeMap::new(),
            akhir_seksi: 0,
            akhiran_baris_baru,
            crlf,
            versi: String::new(),
            pasangan_handseed: None,
            handle_berikut: 1,
            handle_awal: 1,
            ada_handle: false,
            pemilik: String::new(),
            akhir_blok: None,
            seksi_entitas: 0,
            akhir_brec: None,
            tabel_brec: String::new(),
            jumlah_brec: None,
            nama_blok: HashSet::new(),
            blok_ditulis: HashSet::new(),
            nomor_d: 1,
            def_blok: Vec::new(),
            rec_blok: Vec::new(),
            rec_baru: 0,
        })
    }

    fn nilai(&self, p: usize) -> &[u8] {
        bersih(&self.baris[self.pasangan[p].baris_nilai])
    }
    fn angka(&self, p: usize) -> f64 {
        std::str::from_utf8(self.nilai(p)).ok().and_then(|s| s.parse().ok()).unwrap_or(0.0)
    }
    fn atur_nilai(&mut self, p: usize, v: &[u8]) {
        let b = &mut self.baris[self.pasangan[p].baris_nilai];
        let cr = b.ends_with(b"\r");
        *b = v.to_vec();
        if cr {
            b.push(b'\r');
        }
    }
    /// Menulis angka; teks asli dipertahankan bila nilainya tidak berubah.
    fn atur_angka(&mut self, p: usize, v: f64) {
        if (self.angka(p) - v).abs() <= 1e-9 * v.abs().max(1.0) {
            return;
        }
        let s = angka_dxf(v);
        self.atur_nilai(p, &s);
    }
    fn sisip_setelah(&mut self, baris: usize, kode: i32, v: f64) {
        let l = self.setelah_baris.entry(baris).or_default();
        kv(l, kode, &angka_dxf(v));
    }

    /// Mencari bagian BLOCKS, tabel BLOCK_RECORD, dan nama blok yang sudah ada.
    fn cari_blok(&mut self) {
        let n = self.pasangan.len();
        let mut seksi = String::new();
        let mut tabel = String::new();
        let mut p = 0;
        while p + 1 < n {
            let kode = self.pasangan[p].kode;
            if kode != 0 {
                p += 1;
                continue;
            }
            let j = besar(self.nilai(p));
            match j.as_str() {
                "SECTION" if self.pasangan[p + 1].kode == 2 => {
                    seksi = besar(self.nilai(p + 1));
                    if seksi == "ENTITIES" {
                        self.seksi_entitas = p;
                    }
                }
                "ENDSEC" => {
                    if seksi == "BLOCKS" {
                        self.akhir_blok = Some(p);
                    }
                    seksi.clear();
                }
                "TABLE" if self.pasangan[p + 1].kode == 2 => {
                    tabel = besar(self.nilai(p + 1));
                    if tabel == "BLOCK_RECORD" {
                        let mut q = p + 2;
                        while q < n && self.pasangan[q].kode != 0 {
                            match self.pasangan[q].kode {
                                5 => self.tabel_brec = String::from_utf8_lossy(self.nilai(q)).into_owned(),
                                70 => self.jumlah_brec = Some(q),
                                _ => {}
                            }
                            q += 1;
                        }
                    }
                }
                "ENDTAB" => {
                    if tabel == "BLOCK_RECORD" {
                        self.akhir_brec = Some(p);
                    }
                    tabel.clear();
                }
                "BLOCK" | "BLOCK_RECORD" => {
                    let mut q = p + 1;
                    while q < n && self.pasangan[q].kode != 0 {
                        if self.pasangan[q].kode == 2 {
                            let nama = besar(self.nilai(q));
                            if let Some(k) = nama.strip_prefix("*D").and_then(|k| k.parse::<u64>().ok()) {
                                self.nomor_d = self.nomor_d.max(k + 1);
                            }
                            self.nama_blok.insert(nama);
                            break;
                        }
                        q += 1;
                    }
                }
                _ => {}
            }
            p += 1;
        }
    }

    /// Menambah definisi blok (dan rekamannya untuk R2000+); `isi` ditulis dengan pemilik rekaman itu.
    fn tambah_blok(&mut self, nama: &str, anonim: bool, isi: impl FnOnce(&mut Tambal) -> Option<Vec<Vec<u8>>>) -> Option<()> {
        let r12 = self.r12();
        if !r12 && (self.akhir_brec.is_none() || self.tabel_brec.is_empty()) {
            return None;
        }
        let rec = if r12 { String::new() } else { String::from_utf8_lossy(&self.handle_baru()).into_owned() };
        let model = std::mem::replace(&mut self.pemilik, rec.clone());
        let isi = isi(self);
        self.pemilik = model.clone();
        let mut isi = isi?;
        if !r12 && !model.is_empty() {
            // Salinan entitas berkas masih menunjuk ruang model sebagai pemilik
            for k in (0..isi.len().saturating_sub(1)).step_by(2) {
                if bersih(&isi[k]) == b"330" && isi[k + 1] == model.as_bytes() {
                    isi[k + 1] = rec.as_bytes().to_vec();
                }
            }
        }
        let flag: &[u8] = if anonim { b"1" } else { b"0" };
        let mut l = Vec::new();
        kv(&mut l, 0, b"BLOCK");
        if self.ada_handle {
            let h = self.handle_baru();
            kv(&mut l, 5, &h);
        }
        if !r12 {
            kv(&mut l, 330, rec.as_bytes());
            kv(&mut l, 100, b"AcDbEntity");
        }
        kv(&mut l, 8, b"0");
        if !r12 {
            kv(&mut l, 100, b"AcDbBlockBegin");
        }
        kv(&mut l, 2, nama.as_bytes());
        kv(&mut l, 70, flag);
        for k in [10, 20, 30] {
            kv(&mut l, k, b"0.0");
        }
        kv(&mut l, 3, nama.as_bytes());
        kv(&mut l, 1, b"");
        l.extend(isi);
        kv(&mut l, 0, b"ENDBLK");
        if self.ada_handle {
            let h = self.handle_baru();
            kv(&mut l, 5, &h);
        }
        if !r12 {
            kv(&mut l, 330, rec.as_bytes());
            kv(&mut l, 100, b"AcDbEntity");
        }
        kv(&mut l, 8, b"0");
        if !r12 {
            kv(&mut l, 100, b"AcDbBlockEnd");
            let mut r = Vec::new();
            kv(&mut r, 0, b"BLOCK_RECORD");
            kv(&mut r, 5, rec.as_bytes());
            kv(&mut r, 330, self.tabel_brec.clone().as_bytes());
            kv(&mut r, 100, b"AcDbSymbolTableRecord");
            kv(&mut r, 100, b"AcDbBlockTableRecord");
            kv(&mut r, 2, nama.as_bytes());
            kv(&mut r, 340, b"0");
            if self.versi.as_str() >= "AC1021" {
                kv(&mut r, 70, b"0");
                kv(&mut r, 280, b"1");
                kv(&mut r, 281, b"0");
            }
            self.rec_blok.extend(r);
            self.rec_baru += 1;
        }
        self.def_blok.extend(l);
        self.nama_blok.insert(nama.to_uppercase());
        Some(())
    }

    /// Menaruh definisi dan rekaman blok baru di tempatnya.
    fn tutup_blok(&mut self) {
        if self.def_blok.is_empty() {
            return;
        }
        let def = std::mem::take(&mut self.def_blok);
        match self.akhir_blok {
            Some(p) => {
                let b = self.pasangan[p].baris_kode;
                self.sebelum_baris.entry(b).or_default().extend(def);
            }
            None => {
                let mut l = Vec::new();
                kv(&mut l, 0, b"SECTION");
                kv(&mut l, 2, b"BLOCKS");
                l.extend(def);
                kv(&mut l, 0, b"ENDSEC");
                let b = self.pasangan[self.seksi_entitas].baris_kode;
                self.sebelum_baris.entry(b).or_default().extend(l);
            }
        }
        if let Some(p) = self.akhir_brec {
            let rec = std::mem::take(&mut self.rec_blok);
            let b = self.pasangan[p].baris_kode;
            self.sebelum_baris.entry(b).or_default().extend(rec);
            if let Some(q) = self.jumlah_brec {
                let v = self.angka(q) as usize + self.rec_baru;
                self.atur_nilai(q, v.to_string().as_bytes());
            }
        }
    }

    fn cari_entitas(&mut self) -> bool {
        let n = self.pasangan.len();
        let Some(mulai) = (0..n.saturating_sub(1)).find(|&p| {
            self.pasangan[p].kode == 0 && besar(self.nilai(p)) == "SECTION" && self.pasangan[p + 1].kode == 2 && besar(self.nilai(p + 1)) == "ENTITIES"
        }) else {
            return false;
        };
        let mut dalam_sub = false;
        for p in mulai + 2..n {
            if self.pasangan[p].kode == 0 {
                let j = besar(self.nilai(p));
                if j == "ENDSEC" {
                    if let Some(b) = self.blok.last_mut() {
                        b.akhir = p;
                    }
                    self.akhir_seksi = p;
                    return true;
                }
                if matches!(j.as_str(), "VERTEX" | "SEQEND" | "ATTRIB") {
                    dalam_sub = true;
                    continue;
                }
                if let Some(b) = self.blok.last_mut() {
                    b.akhir = p;
                }
                let urutan = self.blok.len();
                self.blok.push(Blok { awal: p, akhir: p, jenis: j, handle: 0, urutan });
                dalam_sub = false;
            } else if !dalam_sub && self.pasangan[p].kode == 5 {
                let h = u64::from_str_radix(std::str::from_utf8(self.nilai(p)).unwrap_or(""), 16).unwrap_or(0);
                if let Some(b) = self.blok.last_mut() {
                    if b.handle == 0 {
                        b.handle = h;
                    }
                }
            }
        }
        false
    }

    /// Blok entitas berkas: lewat handle bila ada, atau urutan terdekat dengan jenis sama.
    fn cocokkan(&self, handle: u64, jenis: &str, urutan: usize) -> Option<usize> {
        if handle != 0 {
            if let Some(i) = self.blok.iter().position(|b| b.handle == handle) {
                return (jenis.is_empty() || self.blok[i].jenis == jenis).then_some(i);
            }
        }
        // shortcut: tanpa handle (DXF R12) dicocokkan lewat jenis + urutan terdekat, tanpa titik pertama
        self.blok
            .iter()
            .enumerate()
            .filter(|(_, b)| jenis.is_empty() || b.jenis == jenis)
            .min_by_key(|(_, b)| b.urutan.abs_diff(urutan))
            .map(|(i, _)| i)
    }

    fn r12(&self) -> bool {
        self.versi.is_empty() || self.versi.as_str() <= "AC1009"
    }

    fn baca_kepala(&mut self) {
        let mut maks = 0u64;
        let n = self.pasangan.len();
        for p in 0..n.saturating_sub(1) {
            let kode = self.pasangan[p].kode;
            if kode == 9 {
                let v = self.nilai(p).to_vec();
                if v == b"$ACADVER" && self.pasangan[p + 1].kode == 1 {
                    self.versi = besar(self.nilai(p + 1));
                } else if v == b"$HANDSEED" && self.pasangan[p + 1].kode == 5 {
                    self.pasangan_handseed = Some(p + 1);
                }
            } else if (kode == 5 || kode == 105) && Some(p) != self.pasangan_handseed && !(p > 0 && self.nilai(p - 1) == b"$HANDSEED") {
                if let Ok(h) = u64::from_str_radix(std::str::from_utf8(self.nilai(p)).unwrap_or(""), 16) {
                    maks = maks.max(h);
                }
            } else if kode == 0 && self.pemilik.is_empty() && besar(self.nilai(p)) == "BLOCK_RECORD" {
                let (mut h, mut nama) = (String::new(), String::new());
                let mut q = p + 1;
                while q < n && self.pasangan[q].kode != 0 {
                    match self.pasangan[q].kode {
                        5 => h = String::from_utf8_lossy(self.nilai(q)).into_owned(),
                        2 => nama = besar(self.nilai(q)),
                        _ => {}
                    }
                    q += 1;
                }
                if nama == "*MODEL_SPACE" {
                    self.pemilik = h;
                }
            }
        }
        let benih = self
            .pasangan_handseed
            .and_then(|p| u64::from_str_radix(std::str::from_utf8(self.nilai(p)).unwrap_or(""), 16).ok())
            .unwrap_or(0);
        self.handle_berikut = benih.max(maks + 1).max(1);
        self.handle_awal = self.handle_berikut;
        self.ada_handle = self.pasangan_handseed.is_some() || !self.r12();
    }

    fn handle_baru(&mut self) -> Vec<u8> {
        let h = format!("{:X}", self.handle_berikut);
        self.handle_berikut += 1;
        h.into_bytes()
    }

    fn perbarui_handseed(&mut self) {
        if let (Some(p), true) = (self.pasangan_handseed, self.handle_berikut != self.handle_awal) {
            let h = format!("{:X}", self.handle_berikut).into_bytes();
            self.atur_nilai(p, &h);
        }
    }

    /// Teks DXF: huruf non-ASCII ditulis \U+XXXX (sah untuk semua versi DXF).
    fn teks_dxf(t: &str) -> Vec<u8> {
        let mut out = Vec::new();
        for c in t.chars() {
            match c as u32 {
                0x20..=0x7E => out.push(c as u8),
                u if u >= 0x80 => out.extend(format!("\\U+{u:04X}").bytes()),
                _ => {}
            }
        }
        out
    }

    fn nama_lapisan(&self, nama: &str) -> Vec<u8> {
        if nama.is_ascii() {
            nama.as_bytes().to_vec()
        } else if self.versi.as_str() >= "AC1021" {
            nama.as_bytes().to_vec() // DXF 2007+ berkodekan UTF-8
        } else {
            Self::teks_dxf(nama)
        }
    }

    fn akhir_baris(&self) -> &'static [u8] {
        if self.crlf {
            b"\r\n"
        } else {
            b"\n"
        }
    }

    fn hasil(&self) -> Vec<u8> {
        let mut out = Vec::with_capacity(self.baris.iter().map(|b| b.len() + 1).sum::<usize>() + 1024);
        let ab = self.akhir_baris();
        for (i, b) in self.baris.iter().enumerate() {
            if let Some(l) = self.sebelum_baris.get(&i) {
                for x in l {
                    out.extend_from_slice(x);
                    out.extend_from_slice(ab);
                }
            }
            if !self.hapus_baris.contains(&i) {
                out.extend_from_slice(b);
                out.push(b'\n');
            }
            if let Some(l) = self.setelah_baris.get(&i) {
                for x in l {
                    out.extend_from_slice(x);
                    out.extend_from_slice(ab);
                }
            }
        }
        if !self.akhiran_baris_baru && out.ends_with(b"\n") {
            out.pop();
        }
        out
    }

    /// Menerapkan suntingan (ubah afin, simpul akhir, jari-jari akhir) pada pasangan awal..akhir.
    fn ubah_blok(&mut self, awal: usize, akhir: usize, jenis: &str, s: &Suntingan) {
        let u = s.ubah;
        let cermin = u.cermin_kah();
        let sk = u.faktor();
        let arah = |deg: f64| derajat_normal(u.arah(deg.to_radians()).to_degrees());

        #[derive(Default)]
        struct Bagian {
            jenis: String,
            p: HashMap<i32, usize>,     // kemunculan pertama kode skalar
            ulang: Vec<(i32, usize)>,   // 40/41/42 berulang (LWPOLYLINE)
            p11: Option<usize>,         // vektor arah MTEXT/ELLIPSE
            baris_titik: Option<usize>, // baris nilai titik dasar terakhir (untuk sisipan)
        }
        let selesaikan = |t: &mut Tambal, g: &Bagian| {
            let ambil = |k: i32| g.p.get(&k).copied();
            let setelah = ambil(40).map(|p| t.pasangan[p].baris_nilai).or(g.baris_titik);
            let atur_atau_sisip = |t: &mut Tambal, k: i32, v: f64, setelah: Option<usize>| match ambil(k) {
                Some(p) => t.atur_angka(p, v),
                None => {
                    if let Some(b) = setelah {
                        t.sisip_setelah(b, k, v)
                    }
                }
            };
            let kali = |t: &mut Tambal, k: i32| {
                if let Some(p) = ambil(k) {
                    let v = t.angka(p) * sk;
                    t.atur_angka(p, v);
                }
            };
            match g.jenis.as_str() {
                "LWPOLYLINE" | "VERTEX" | "POLYLINE" => {
                    for &(k, p) in &g.ulang {
                        let v = t.angka(p);
                        match k {
                            42 if cermin => t.atur_angka(p, -v),
                            40 | 41 | 43 => t.atur_angka(p, v * sk),
                            _ => {}
                        }
                    }
                }
                "CIRCLE" | "ARC" => {
                    if let Some(p) = ambil(40) {
                        let v = s.jari.unwrap_or(t.angka(p) * sk);
                        t.atur_angka(p, v);
                    }
                    if g.jenis == "ARC" {
                        if let (Some(p50), Some(p51)) = (ambil(50), ambil(51)) {
                            let (a, z) = (t.angka(p50), t.angka(p51));
                            let (a2, z2) = if cermin { (arah(z), arah(a)) } else { (arah(a), arah(z)) };
                            t.atur_angka(p50, a2);
                            t.atur_angka(p51, z2);
                        }
                    }
                }
                "TEXT" | "ATTRIB" | "ATTDEF" => {
                    kali(t, 40);
                    if !cermin {
                        let r = ambil(50).map(|p| t.angka(p)).unwrap_or(0.0);
                        if (arah(r) - derajat_normal(r)).abs() > 1e-9 {
                            atur_atau_sisip(t, 50, arah(r), setelah);
                        }
                    }
                }
                "MTEXT" => {
                    kali(t, 40);
                    kali(t, 41);
                    kali(t, 46);
                    if !cermin {
                        if let Some(p) = g.p11 {
                            let v = u.vektor([t.angka(p), t.angka(p + 1)]);
                            let l = v[0].hypot(v[1]).max(1e-300);
                            t.atur_angka(p, v[0] / l);
                            t.atur_angka(p + 1, v[1] / l);
                        } else {
                            // MTEXT kode 50 dibaca dalam derajat oleh AutoCAD, ezdxf, dan libdxfrw
                            let r = ambil(50).map(|p| t.angka(p)).unwrap_or(0.0);
                            if (arah(r) - derajat_normal(r)).abs() > 1e-9 {
                                atur_atau_sisip(t, 50, arah(r), setelah);
                            }
                        }
                    }
                }
                "ELLIPSE" => {
                    if let Some(p) = g.p11 {
                        let v = u.vektor([t.angka(p), t.angka(p + 1)]);
                        t.atur_angka(p, v[0]);
                        t.atur_angka(p + 1, v[1]);
                    }
                    if let (true, Some(p41), Some(p42)) = (cermin, ambil(41), ambil(42)) {
                        let (a, z) = (t.angka(p41), t.angka(p42));
                        if ((z - a).abs() - std::f64::consts::TAU).abs() > 1e-9 {
                            let tau = std::f64::consts::TAU;
                            t.atur_angka(p41, (-z).rem_euclid(tau));
                            t.atur_angka(p42, (-a).rem_euclid(tau));
                        }
                    }
                }
                "INSERT" => {
                    let sx = ambil(41).map(|p| t.angka(p)).unwrap_or(1.0);
                    let sy = ambil(42).map(|p| t.angka(p)).unwrap_or(1.0);
                    let r = ambil(50).map(|p| t.angka(p)).unwrap_or(0.0).to_radians();
                    let x = u.vektor([r.cos() * sx, r.sin() * sx]);
                    let y = u.vektor([-r.sin() * sy, r.cos() * sy]);
                    let r2 = x[1].atan2(x[0]);
                    let sx2 = x[0].hypot(x[1]);
                    let silang = x[0] * y[1] - x[1] * y[0];
                    let sy2 = if silang < 0.0 { -1.0 } else { 1.0 } * y[0].hypot(y[1]);
                    if (sx2 - sx).abs() > 1e-12 {
                        atur_atau_sisip(t, 41, sx2, g.baris_titik);
                    }
                    if (sy2 - sy).abs() > 1e-12 {
                        atur_atau_sisip(t, 42, sy2, g.baris_titik);
                    }
                    kali(t, 43);
                    if (r2 - r).abs() > 1e-12 {
                        atur_atau_sisip(t, 50, derajat_normal(r2.to_degrees()), g.baris_titik);
                    }
                    kali(t, 44);
                    kali(t, 45);
                }
                "DIMENSION" if !cermin => {
                    if let Some(p) = ambil(50) {
                        let v = arah(t.angka(p));
                        t.atur_angka(p, v);
                    }
                }
                _ => {}
            }
        };

        let mut sub = String::new();
        let mut g = Bagian { jenis: jenis.to_string(), ..Default::default() };
        let mut k_simpul = 0usize;
        let (mut ada6, mut baris8, mut elevasi) = (false, None, false);
        let mut p = awal + 1;
        while p < akhir {
            let kode = self.pasangan[p].kode;
            if sub.is_empty() {
                if let (6, Some(nama)) = (kode, &s.jenis_garis) {
                    self.atur_nilai(p, nama.as_bytes());
                    ada6 = true;
                } else if kode == 8 {
                    baris8 = Some(self.pasangan[p].baris_nilai);
                }
            }
            if jenis == "HATCH" && sub.is_empty() {
                match kode {
                    // Titik elevasi (x, y selalu 0)
                    10 if !elevasi => {
                        elevasi = true;
                        p += 1;
                        continue;
                    }
                    52 | 53 => {
                        let v = arah(self.angka(p));
                        self.atur_angka(p, v);
                    }
                    41 | 49 => {
                        let v = self.angka(p) * sk;
                        self.atur_angka(p, v);
                    }
                    43 | 45 if p + 1 < akhir && self.pasangan[p + 1].kode == kode + 1 => {
                        let v = [self.angka(p), self.angka(p + 1)];
                        let q = if kode == 43 { u.titik(v) } else { u.vektor(v) };
                        self.atur_angka(p, q[0]);
                        self.atur_angka(p + 1, q[1]);
                        p += 2;
                        continue;
                    }
                    _ => {}
                }
            }
            if kode == 0 {
                selesaikan(self, &g);
                sub = besar(self.nilai(p));
                g = Bagian { jenis: sub.clone(), ..Default::default() };
                p += 1;
                continue;
            }
            let ada_y = p + 1 < akhir && self.pasangan[p + 1].kode == kode + 10;
            if ada_y && kode_titik(jenis, &sub, kode) {
                let pengganti: Option<Titik> = match (&s.simpul, sub.is_empty(), jenis, kode) {
                    (Some(v), true, "LINE", 10 | 11) => v.get((kode - 10) as usize).copied(),
                    (Some(v), true, "LWPOLYLINE", 10) => {
                        k_simpul += 1;
                        v.get(k_simpul - 1).copied()
                    }
                    _ => None,
                };
                let q = pengganti.unwrap_or_else(|| u.titik([self.angka(p), self.angka(p + 1)]));
                self.atur_angka(p, q[0]);
                self.atur_angka(p + 1, q[1]);
                g.baris_titik = Some(self.pasangan[p + 1].baris_nilai);
                if p + 2 < akhir && self.pasangan[p + 2].kode == kode + 20 {
                    g.baris_titik = Some(self.pasangan[p + 2].baris_nilai);
                }
                p += 2;
                continue;
            }
            if ada_y && kode == 11 && matches!(g.jenis.as_str(), "MTEXT" | "ELLIPSE") {
                g.p11 = Some(p);
                p += 2;
                continue;
            }
            if ada_y && (kode == 12 || kode == 13) && g.jenis == "SPLINE" {
                let v = u.vektor([self.angka(p), self.angka(p + 1)]);
                self.atur_angka(p, v[0]);
                self.atur_angka(p + 1, v[1]);
                p += 2;
                continue;
            }
            if matches!(g.jenis.as_str(), "LWPOLYLINE" | "VERTEX" | "POLYLINE") && matches!(kode, 40..=43) {
                g.ulang.push((kode, p));
            } else if matches!(kode, 40..=46 | 50 | 51) {
                g.p.entry(kode).or_insert(p);
            }
            p += 1;
        }
        selesaikan(self, &g);
        if let (Some(nama), false, Some(b)) = (&s.jenis_garis, ada6, baris8) {
            kv(self.setelah_baris.entry(b).or_default(), 6, nama.as_bytes());
        }
    }

    /// Teks salinan entitas berkas (handle baru, tanpa reaktor), lalu diterapkan suntingannya.
    fn tulis_salinan(&mut self, b: usize, s: &Suntingan) -> Option<Vec<Vec<u8>>> {
        let blok = self.blok[b].clone();
        let ps: Vec<(i32, Vec<u8>)> = (blok.awal..blok.akhir).map(|p| (self.pasangan[p].kode, self.nilai(p).to_vec())).collect();
        let mut keluar: Vec<(i32, Vec<u8>)> = Vec::new();
        let mut peta: HashMap<Vec<u8>, Vec<u8>> = HashMap::new();
        let mut dalam_sub = false;
        let hatch = blok.jenis == "HATCH";
        let (mut sudah71, mut lewati330) = (false, 0i64);
        let mut i = 0;
        while i < ps.len() {
            let (kode, mut nilai) = ps[i].clone();
            if kode == 102 && nilai.starts_with(b"{") {
                // Reaktor & kamus tambahan milik entitas asal
                while i < ps.len() && !(ps[i].0 == 102 && ps[i].1.starts_with(b"}")) {
                    i += 1;
                }
                i += 1;
                continue;
            }
            i += 1;
            if kode == 360 && !dalam_sub {
                continue;
            }
            if kode == 0 && i > 1 {
                dalam_sub = true;
            }
            match kode {
                5 => {
                    if !self.ada_handle {
                        continue;
                    }
                    let h = self.handle_baru();
                    peta.insert(nilai.to_ascii_uppercase(), h.clone());
                    nilai = h;
                }
                330 => {
                    if lewati330 > 0 {
                        lewati330 -= 1;
                        continue;
                    }
                    if dalam_sub {
                        if let Some(h) = peta.get(&nilai.to_ascii_uppercase()) {
                            nilai = h.clone();
                        }
                    }
                }
                71 if hatch && !dalam_sub && !sudah71 => {
                    nilai = b"0".to_vec(); // salinan arsir tidak asosiatif
                    sudah71 = true;
                }
                97 if hatch => {
                    lewati330 = std::str::from_utf8(&nilai).ok().and_then(|v| v.trim().parse().ok()).unwrap_or(0);
                    nilai = b"0".to_vec();
                }
                _ => {}
            }
            keluar.push((kode, nilai));
        }
        let mut l = Vec::new();
        for (k, v) in &keluar {
            kv(&mut l, *k, v);
        }
        Some(self.terapkan_pada_baris(l, &blok.jenis, s))
    }

    /// Entitas baru dari data, lalu diterapkan suntingannya (pindah/putar/grip setelah dibuat).
    fn tulis_baru(&mut self, e: &EntitasBaru, lapisan: &[u8], s: &Suntingan, g: &Gambar) -> Option<Vec<Vec<u8>>> {
        if !e.sederhana() {
            // Entitas majemuk: suntingan afin diterapkan ke datanya, lalu ditulis apa adanya
            let e2 = if s.ubah.satuan_kah() { e.clone() } else { e.diubah(&s.ubah) };
            let s2 = Suntingan { jenis_garis: s.jenis_garis.clone(), ..Default::default() };
            // shortcut: dimensi R12 ditulis sebagai bentuk dasarnya karena pembaca (crate `dxf`) tidak mengenal DIMENSION R12
            if self.r12() && matches!(e2, EntitasBaru::Elips { .. } | EntitasBaru::Spline { .. } | EntitasBaru::MTeks { .. } | EntitasBaru::Arsir { .. } | EntitasBaru::Leader { .. } | EntitasBaru::Dimensi(_)) {
                // DXF R12 tidak mengenal jenis ini: ditulis sebagai bentuk dasarnya
                let mut l = Vec::new();
                for b in e2.bentuk() {
                    if let Some(d) = crate::ubah_lanjut::entitas_dari_bentuk(&b) {
                        l.extend(self.tulis_baru(&d, lapisan, &s2, g)?);
                    }
                }
                return (!l.is_empty()).then_some(l);
            }
            let l = self.tulis_majemuk(&e2, lapisan, g)?;
            return Some(self.terapkan_pada_baris(l, e2.jenis(), &s2));
        }
        let mut l: Vec<Vec<u8>> = Vec::new();
        let a = |l: &mut Vec<Vec<u8>>, k: i32, v: f64| kv(l, k, &angka_dxf(v));
        let r12 = self.r12();
        let kepala = |t: &mut Tambal, l: &mut Vec<Vec<u8>>, jenis: &str, subkelas: Option<&str>| {
            kv(l, 0, jenis.as_bytes());
            if t.ada_handle {
                let h = t.handle_baru();
                kv(l, 5, &h);
            }
            if !r12 {
                if !t.pemilik.is_empty() {
                    kv(l, 330, t.pemilik.as_bytes());
                }
                kv(l, 100, b"AcDbEntity");
            }
            kv(l, 8, lapisan);
            if let (false, Some(sk)) = (r12, subkelas) {
                kv(l, 100, sk.as_bytes());
            }
        };
        match e {
            EntitasBaru::Garis(p, q) => {
                kepala(self, &mut l, "LINE", Some("AcDbLine"));
                a(&mut l, 10, p[0]);
                a(&mut l, 20, p[1]);
                a(&mut l, 30, 0.0);
                a(&mut l, 11, q[0]);
                a(&mut l, 21, q[1]);
                a(&mut l, 31, 0.0);
            }
            EntitasBaru::Polyline { simpul, tutup } if simpul.len() >= 2 => {
                if r12 {
                    kepala(self, &mut l, "POLYLINE", None);
                    kv(&mut l, 66, b"1");
                    a(&mut l, 10, 0.0);
                    a(&mut l, 20, 0.0);
                    a(&mut l, 30, 0.0);
                    kv(&mut l, 70, if *tutup { b"1" } else { b"0" });
                    for p in simpul {
                        kv(&mut l, 0, b"VERTEX");
                        if self.ada_handle {
                            let h = self.handle_baru();
                            kv(&mut l, 5, &h);
                        }
                        kv(&mut l, 8, lapisan);
                        a(&mut l, 10, p[0]);
                        a(&mut l, 20, p[1]);
                        a(&mut l, 30, 0.0);
                    }
                    kv(&mut l, 0, b"SEQEND");
                    if self.ada_handle {
                        let h = self.handle_baru();
                        kv(&mut l, 5, &h);
                    }
                    kv(&mut l, 8, lapisan);
                } else {
                    kepala(self, &mut l, "LWPOLYLINE", Some("AcDbPolyline"));
                    kv(&mut l, 90, simpul.len().to_string().as_bytes());
                    kv(&mut l, 70, if *tutup { b"1" } else { b"0" });
                    a(&mut l, 43, 0.0);
                    for p in simpul {
                        a(&mut l, 10, p[0]);
                        a(&mut l, 20, p[1]);
                    }
                }
            }
            EntitasBaru::Lingkaran { pusat, r } => {
                kepala(self, &mut l, "CIRCLE", Some("AcDbCircle"));
                a(&mut l, 10, pusat[0]);
                a(&mut l, 20, pusat[1]);
                a(&mut l, 30, 0.0);
                a(&mut l, 40, *r);
            }
            EntitasBaru::Busur { pusat, r, awal, akhir } => {
                kepala(self, &mut l, "ARC", Some("AcDbCircle"));
                a(&mut l, 10, pusat[0]);
                a(&mut l, 20, pusat[1]);
                a(&mut l, 30, 0.0);
                a(&mut l, 40, *r);
                if !r12 {
                    kv(&mut l, 100, b"AcDbArc");
                }
                a(&mut l, 50, derajat_normal(awal.to_degrees()));
                a(&mut l, 51, derajat_normal(akhir.to_degrees()));
            }
            EntitasBaru::Teks { pos, tinggi, sudut, isi } if !isi.is_empty() => {
                kepala(self, &mut l, "TEXT", Some("AcDbText"));
                a(&mut l, 10, pos[0]);
                a(&mut l, 20, pos[1]);
                a(&mut l, 30, 0.0);
                a(&mut l, 40, *tinggi);
                kv(&mut l, 1, &Self::teks_dxf(isi));
                if sudut.abs() > 1e-12 {
                    a(&mut l, 50, derajat_normal(sudut.to_degrees()));
                }
                if !r12 {
                    kv(&mut l, 100, b"AcDbText");
                }
            }
            _ => return None,
        }
        let jenis = if r12 && e.jenis() == "LWPOLYLINE" { "POLYLINE" } else { e.jenis() };
        Some(self.terapkan_pada_baris(l, jenis, s))
    }

    /// Kepala entitas: jenis, handle, pemilik, lapisan, subkelas.
    fn kepala(&mut self, l: &mut Vec<Vec<u8>>, jenis: &str, lapisan: &[u8], subkelas: &str) {
        let r12 = self.r12();
        kv(l, 0, jenis.as_bytes());
        if self.ada_handle {
            let h = self.handle_baru();
            kv(l, 5, &h);
        }
        if !r12 {
            if !self.pemilik.is_empty() {
                kv(l, 330, self.pemilik.as_bytes());
            }
            kv(l, 100, b"AcDbEntity");
        }
        kv(l, 8, lapisan);
        if !r12 && !subkelas.is_empty() {
            kv(l, 100, subkelas.as_bytes());
        }
    }

    fn titik3(l: &mut Vec<Vec<u8>>, kode: i32, p: Titik) {
        kv(l, kode, &angka_dxf(p[0]));
        kv(l, kode + 10, &angka_dxf(p[1]));
        kv(l, kode + 20, b"0.0");
    }

    /// Entitas R4 (elips, spline, mtext, teks tengah, solid, arsir, dimensi, leader, sisip).
    fn tulis_majemuk(&mut self, e: &EntitasBaru, lapisan: &[u8], g: &Gambar) -> Option<Vec<Vec<u8>>> {
        let r12 = self.r12();
        let mut l = Vec::new();
        let a = |l: &mut Vec<Vec<u8>>, k: i32, v: f64| kv(l, k, &angka_dxf(v));
        let normal = |l: &mut Vec<Vec<u8>>| {
            kv(l, 210, b"0.0");
            kv(l, 220, b"0.0");
            kv(l, 230, b"1.0");
        };
        match e {
            EntitasBaru::Elips { pusat, mayor, rasio, awal, akhir } => {
                self.kepala(&mut l, "ELLIPSE", lapisan, "AcDbEllipse");
                Self::titik3(&mut l, 10, *pusat);
                Self::titik3(&mut l, 11, *mayor);
                normal(&mut l);
                a(&mut l, 40, rasio.clamp(1e-6, 1.0));
                a(&mut l, 41, *awal);
                a(&mut l, 42, *akhir);
            }
            EntitasBaru::Spline { kendali } if kendali.len() >= 2 => {
                let (p, simpul) = crate::sunting::spline_simpul(kendali.len());
                self.kepala(&mut l, "SPLINE", lapisan, "AcDbSpline");
                normal(&mut l);
                kv(&mut l, 70, b"8");
                kv(&mut l, 71, p.to_string().as_bytes());
                kv(&mut l, 72, simpul.len().to_string().as_bytes());
                kv(&mut l, 73, kendali.len().to_string().as_bytes());
                kv(&mut l, 74, b"0");
                a(&mut l, 42, 1e-10);
                a(&mut l, 43, 1e-10);
                for k in &simpul {
                    a(&mut l, 40, *k);
                }
                for c in kendali {
                    Self::titik3(&mut l, 10, *c);
                }
            }
            EntitasBaru::MTeks { pos, tinggi, lebar, sudut, isi } if !isi.is_empty() => {
                self.kepala(&mut l, "MTEXT", lapisan, "AcDbMText");
                Self::titik3(&mut l, 10, *pos);
                a(&mut l, 40, *tinggi);
                a(&mut l, 41, *lebar);
                kv(&mut l, 71, b"1");
                kv(&mut l, 72, b"1");
                // Baris baru MTEXT = \P
                let teks = isi.lines().map(Self::teks_dxf).collect::<Vec<_>>().join(&b"\\P"[..]);
                let mut potong = teks.chunks(250).collect::<Vec<_>>();
                let akhir = potong.pop().unwrap_or(&[]);
                for c in potong {
                    kv(&mut l, 3, c);
                }
                kv(&mut l, 1, akhir);
                Self::titik3(&mut l, 11, [sudut.cos(), sudut.sin()]);
            }
            EntitasBaru::TeksTengah { tengah, tinggi, sudut, isi } if !isi.is_empty() => {
                self.kepala(&mut l, "TEXT", lapisan, "AcDbText");
                Self::titik3(&mut l, 10, e.kiri_teks());
                a(&mut l, 40, *tinggi);
                kv(&mut l, 1, &Self::teks_dxf(isi));
                if sudut.abs() > 1e-12 {
                    a(&mut l, 50, derajat_normal(sudut.to_degrees()));
                }
                kv(&mut l, 72, b"1");
                Self::titik3(&mut l, 11, *tengah);
                if !r12 {
                    kv(&mut l, 100, b"AcDbText");
                }
                kv(&mut l, 73, b"2");
            }
            EntitasBaru::Isian(v) if v.len() >= 3 => {
                self.kepala(&mut l, "SOLID", lapisan, "AcDbTrace");
                // Urutan sudut SOLID 1-2-4-3
                let (p3, p4) = if v.len() >= 4 { (v[3], v[2]) } else { (v[2], v[2]) };
                for (k, p) in [(10, v[0]), (11, v[1]), (12, p3), (13, p4)] {
                    Self::titik3(&mut l, k, p);
                }
            }
            EntitasBaru::Arsir { batas, pola, skala, sudut } => {
                let def = crate::arsir::pola_bawaan(pola)?;
                let padat = def.is_empty();
                self.kepala(&mut l, "HATCH", lapisan, "AcDbHatch");
                Self::titik3(&mut l, 10, [0.0, 0.0]);
                normal(&mut l);
                kv(&mut l, 2, pola.to_uppercase().as_bytes());
                kv(&mut l, 70, if padat { b"1" } else { b"0" });
                kv(&mut l, 71, b"0");
                let jalur: Vec<&Vec<Titik>> = batas.iter().filter(|j| j.len() >= 3).collect();
                if jalur.is_empty() {
                    return None;
                }
                kv(&mut l, 91, jalur.len().to_string().as_bytes());
                for j in jalur {
                    kv(&mut l, 92, b"2");
                    kv(&mut l, 72, b"0");
                    kv(&mut l, 73, b"1");
                    kv(&mut l, 93, j.len().to_string().as_bytes());
                    for p in j {
                        a(&mut l, 10, p[0]);
                        a(&mut l, 20, p[1]);
                    }
                    kv(&mut l, 97, b"0");
                }
                kv(&mut l, 75, b"0");
                kv(&mut l, 76, b"1");
                if !padat {
                    a(&mut l, 52, derajat_normal(sudut.to_degrees()));
                    a(&mut l, 41, *skala);
                    kv(&mut l, 77, b"0");
                    let garis = crate::arsir::pola_diatur(&def, *skala, *sudut);
                    kv(&mut l, 78, garis.len().to_string().as_bytes());
                    for gp in garis {
                        a(&mut l, 53, derajat_normal(gp.sudut));
                        a(&mut l, 43, gp.dasar[0]);
                        a(&mut l, 44, gp.dasar[1]);
                        a(&mut l, 45, gp.geser[0]);
                        a(&mut l, 46, gp.geser[1]);
                        kv(&mut l, 79, gp.putus.len().to_string().as_bytes());
                        for d in &gp.putus {
                            a(&mut l, 49, *d);
                        }
                    }
                }
                kv(&mut l, 98, b"0");
            }
            EntitasBaru::Dimensi(d) => return self.tulis_dimensi(d, lapisan, g),
            EntitasBaru::Leader { simpul, gaya, .. } if simpul.len() >= 2 => {
                self.kepala(&mut l, "LEADER", lapisan, "AcDbLeader");
                kv(&mut l, 3, gaya.as_bytes());
                kv(&mut l, 71, b"1");
                kv(&mut l, 72, b"0");
                kv(&mut l, 73, b"3");
                kv(&mut l, 74, b"0");
                kv(&mut l, 75, b"0");
                a(&mut l, 40, 0.0);
                a(&mut l, 41, 0.0);
                kv(&mut l, 76, simpul.len().to_string().as_bytes());
                for p in simpul {
                    Self::titik3(&mut l, 10, *p);
                }
            }
            EntitasBaru::Sisip { nama, pos, skala, sudut, anggota } => {
                let kunci = nama.to_uppercase();
                if !anggota.is_empty() && !self.blok_ditulis.contains(&kunci) {
                    self.blok_ditulis.insert(kunci.clone());
                    let dasar = *pos;
                    self.tambah_blok(nama, false, |t| {
                        let geser = Ubah::geser(-dasar[0], -dasar[1]);
                        let mut isi = Vec::new();
                        for &m in anggota {
                            let mi = g.info.get(m)?;
                            let mut s2 = mi.sunting.clone();
                            s2.hapus = false;
                            s2.tambah_ubah(&geser);
                            let lap = t.nama_lapisan(&g.lapisan[mi.lapisan].nama);
                            let bagian = match &mi.asal {
                                Asal::Berkas => t.cocokkan(mi.handle, &mi.jenis, mi.urutan).and_then(|b| t.tulis_salinan(b, &s2)),
                                Asal::Salinan(src) => {
                                    let a = &g.info[*src];
                                    t.cocokkan(a.handle, &a.jenis, a.urutan).and_then(|b| t.tulis_salinan(b, &s2))
                                }
                                Asal::Baru(e) => t.tulis_baru(e, &lap, &s2, g),
                            };
                            isi.extend(bagian?);
                        }
                        Some(isi)
                    })?;
                } else if !self.nama_blok.contains(&kunci) {
                    return None; // blok tidak terdefinisi di berkas
                }
                self.kepala(&mut l, "INSERT", lapisan, "AcDbBlockReference");
                kv(&mut l, 2, nama.as_bytes());
                Self::titik3(&mut l, 10, *pos);
                a(&mut l, 41, skala[0]);
                a(&mut l, 42, skala[1]);
                a(&mut l, 43, 1.0);
                if sudut.abs() > 1e-12 {
                    a(&mut l, 50, derajat_normal(sudut.to_degrees()));
                }
            }
            _ => return None,
        }
        Some(l)
    }

    /// DIMENSION beserta blok anonim *D berisi geometrinya.
    fn tulis_dimensi(&mut self, d: &Dimensi, lapisan: &[u8], g: &Gambar) -> Option<Vec<Vec<u8>>> {
        let r12 = self.r12();
        let nama = loop {
            let n = format!("*D{}", self.nomor_d);
            self.nomor_d += 1;
            if !self.nama_blok.contains(&n) {
                break n;
            }
        };
        self.tambah_blok(&nama, true, |t| {
            let mut isi = Vec::new();
            for e in &d.isi {
                isi.extend(t.tulis_baru(e, b"0", &Suntingan::default(), g)?);
            }
            Some(isi)
        })?;
        let mut l = Vec::new();
        let a = |l: &mut Vec<Vec<u8>>, k: i32, v: f64| kv(l, k, &angka_dxf(v));
        self.kepala(&mut l, "DIMENSION", lapisan, "AcDbDimension");
        kv(&mut l, 2, nama.as_bytes());
        Self::titik3(&mut l, 10, d.p10);
        Self::titik3(&mut l, 11, d.p11);
        kv(&mut l, 70, (d.jenis as i32 | 32).to_string().as_bytes());
        kv(&mut l, 3, d.gaya.as_bytes());
        let sub = |l: &mut Vec<Vec<u8>>, s: &[u8]| {
            if !r12 {
                kv(l, 100, s);
            }
        };
        match d.jenis {
            JenisDimensi::Linear | JenisDimensi::Aligned => {
                sub(&mut l, b"AcDbAlignedDimension");
                Self::titik3(&mut l, 13, d.p13);
                Self::titik3(&mut l, 14, d.p14);
                if d.jenis == JenisDimensi::Linear {
                    a(&mut l, 50, derajat_normal(d.sudut.to_degrees()));
                    sub(&mut l, b"AcDbRotatedDimension");
                }
            }
            JenisDimensi::Diameter | JenisDimensi::JariJari => {
                sub(&mut l, if d.jenis == JenisDimensi::Diameter { b"AcDbDiametricDimension" } else { b"AcDbRadialDimension" });
                Self::titik3(&mut l, 15, d.p15);
                a(&mut l, 40, 0.0);
            }
            JenisDimensi::Sudut => {
                sub(&mut l, b"AcDb3PointAngularDimension");
                Self::titik3(&mut l, 13, d.p13);
                Self::titik3(&mut l, 14, d.p14);
                Self::titik3(&mut l, 15, d.p15);
            }
        }
        Some(l)
    }

    /// Menerapkan suntingan pada potongan baris satu entitas (salinan/baru).
    fn terapkan_pada_baris(&self, l: Vec<Vec<u8>>, jenis: &str, s: &Suntingan) -> Vec<Vec<u8>> {
        if s.kosong() {
            return l;
        }
        let mut isi = l.join(&b"\n"[..]);
        isi.push(b'\n');
        let Some(mut t) = Tambal::baru(&isi) else { return l };
        t.versi = self.versi.clone();
        let n = t.pasangan.len();
        t.ubah_blok(0, n, jenis, s);
        let mut keluar: Vec<Vec<u8>> = t.hasil().split(|&c| c == b'\n').map(|x| x.strip_suffix(b"\r").unwrap_or(x).to_vec()).collect();
        if keluar.last().is_some_and(|x| x.is_empty()) {
            keluar.pop();
        }
        keluar
    }
}

#[cfg(test)]
mod uji {
    use super::*;
    use crate::geometri::Ubah;
    use crate::gambar::{Geo, InfoEntitas, Lapisan};

    const DXF: &str = "  0\nSECTION\n  2\nHEADER\n  9\n$ACADVER\n  1\nAC1015\n  9\n$HANDSEED\n  5\n100\n  0\nENDSEC\n  0\nSECTION\n  2\nENTITIES\n  0\nLINE\n  5\n2A\n  8\n0\n 10\n0.0\n 20\n0.0\n 30\n0.0\n 11\n10.0\n 21\n0.0\n 31\n0.0\n  0\nCIRCLE\n  5\n2B\n  8\n0\n 10\n5.0\n 20\n5.0\n 30\n0.0\n 40\n2.0\n  0\nENDSEC\n  0\nEOF\n";

    fn gambar() -> Gambar {
        let mut g = Gambar { sumber: DXF.as_bytes().to_vec(), ..Default::default() };
        g.lapisan.push(Lapisan { nama: "0".into(), warna: [255; 3], tampil: true, pola: 0 });
        for (i, (h, j, geo)) in [
            (0x2A, "LINE", Geo::Simpul { v: vec![([0.0, 0.0], 0.0), ([10.0, 0.0], 0.0)], tutup: false }),
            (0x2B, "CIRCLE", Geo::Lingkaran { pusat: [5.0, 5.0], r: 2.0, awal: 0.0, akhir: std::f64::consts::TAU }),
        ]
        .into_iter()
        .enumerate()
        {
            g.info.push(InfoEntitas {
                handle: h,
                jenis: j.into(),
                lapisan: 0,
                urutan: i,
                objek: 0..0,
                geo,
                asal: Asal::Berkas,
                sunting: Suntingan::default(),
                ruang_kertas: false,
            });
        }
        g
    }

    #[test]
    fn tanpa_suntingan_berkas_sama_persis() {
        let h = tambal(&gambar()).unwrap();
        assert_eq!(String::from_utf8(h.isi).unwrap(), DXF);
    }

    #[test]
    fn pindah_hapus_salin_baru() {
        let mut g = gambar();
        g.info[0].sunting.ubah = Ubah::geser(1.0, 2.0);
        g.info[1].sunting.hapus = true;
        let mut salin = g.info[0].clone();
        salin.asal = Asal::Salinan(0);
        salin.sunting.ubah = Ubah::geser(0.0, 5.0);
        g.info.push(salin);
        let mut baru = g.info[0].clone();
        baru.asal = Asal::Baru(EntitasBaru::Lingkaran { pusat: [1.0, 1.0], r: 3.0 });
        baru.sunting = Suntingan::default();
        g.info.push(baru);
        let h = tambal(&g).unwrap();
        let s = String::from_utf8(h.isi).unwrap();
        assert_eq!((h.diterapkan, h.ditambah, h.gagal.len()), (2, 2, 0));
        assert!(s.contains(" 10\n1\n 20\n2\n"), "garis dipindah:\n{s}");
        assert!(!s.contains("2B"), "lingkaran dihapus");
        assert!(s.contains("  5\n100\n") && s.contains(" 11\n10.0\n 21\n5\n"), "salinan berhandle baru dan bergeser:\n{s}");
        assert!(s.contains("CIRCLE\n  5\n101\n") && s.contains("$HANDSEED\n  5\n102\n"), "baru + handseed:\n{s}");
        // hasilnya tetap bisa dibaca crate dxf
        dxf::Drawing::load(&mut s.as_bytes()).unwrap();
    }

    #[test]
    fn busur_dicermin_dan_jari() {
        let dxf = DXF.replace("CIRCLE\n  5\n2B\n  8\n0\n 10\n5.0\n 20\n5.0\n 30\n0.0\n 40\n2.0\n", "ARC\n  5\n2B\n  8\n0\n 10\n0\n 20\n0\n 30\n0.0\n 40\n1\n 50\n0\n 51\n90\n");
        let mut g = gambar();
        g.sumber = dxf.into_bytes();
        g.info[1].jenis = "ARC".into();
        g.info[1].sunting.ubah = Ubah::cermin([0.0, 0.0], [0.0, 1.0]);
        g.info[1].sunting.jari = Some(4.0);
        let s = String::from_utf8(tambal(&g).unwrap().isi).unwrap();
        assert!(s.contains(" 40\n4\n 50\n90\n 51\n180\n"), "{s}");
    }
}
