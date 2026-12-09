//! Perintah ubah lanjutan (R3): offset, trim, extend, fillet, chamfer, break, array, stretch, join, explode.

use super::{Alat, ArrayTunda, Kanvas};
use crate::Dimuat;
use eframe::egui::{self, Key};
use inti::gambar::Geo;
use inti::geometri::{panjang, Ubah};
use inti::sunting::{geo_kini, Perubahan};
use inti::ubah_lanjut::{bag_bentuk, entitas_dari_bentuk, explode_simpul, join, stretch_simpul, sudut_dua_garis, Bag, Jalur, Perpanjang};
use inti::{satuan, Titik};

impl Kanvas {
    pub(super) fn petunjuk_r3(&self) -> String {
        let n = self.titik.len();
        let pertama = self.pilih_awal.is_none();
        let nilai = |v: f64| satuan::angka(v, 2);
        match self.alat {
            Alat::Offset if self.jarak_offset <= 0.0 => "Offset: ketik jarak lalu Enter.".into(),
            Alat::Offset if pertama => format!("Offset {}: klik garis, polyline, lingkaran, atau busur. Ketik angka untuk mengganti jarak.", nilai(self.jarak_offset)),
            Alat::Offset => "Offset: klik di sisi tujuan.".into(),
            Alat::Trim => "Trim: klik bagian objek yang dibuang. Semua objek tampil menjadi pemotong.".into(),
            Alat::Extend => "Extend: klik objek di dekat ujung yang diperpanjang sampai objek terdekat.".into(),
            Alat::Fillet if pertama => format!("Fillet R {}: klik garis pertama. Ketik angka untuk jari-jari (0 = sudut tajam).", nilai(self.jari_fillet)),
            Alat::Chamfer if pertama => format!("Chamfer {}: klik garis pertama. Ketik angka untuk jarak potong.", nilai(self.jarak_chamfer)),
            Alat::Fillet | Alat::Chamfer => "Klik garis kedua (di sisi yang dipertahankan).".into(),
            Alat::Break if pertama => "Break: klik objek di titik putus pertama.".into(),
            Alat::Break => "Break: klik titik putus kedua.".into(),
            Alat::Array if self.array_polar.is_some() => "Array polar: klik titik pusat.".into(),
            Alat::Array => "Array: klik objek (Shift tidak perlu) lalu Enter.".into(),
            Alat::Stretch => ["Stretch: klik sudut pertama jendela (objek yang tersentuh ikut).", "Stretch: klik sudut seberang jendela.", "Stretch: klik titik dasar.", "Stretch: klik titik tujuan. Ketik jarak atau @dx,dy untuk ukuran tepat."][n.min(3)].into(),
            Alat::Join => "Join: klik garis/polyline yang bersambung ujung ke ujung, lalu Enter.".into(),
            Alat::Explode => "Explode: klik polyline, blok, atau dimensi, lalu Enter.".into(),
            _ => String::new(),
        }
    }

    /// Angka yang diketik pada perintah R3: jarak offset, jari-jari fillet, jarak chamfer.
    pub(super) fn nilai_r3(&mut self, v: f64) {
        let (tempat, nama) = match self.alat {
            Alat::Offset => (&mut self.jarak_offset, "Jarak offset"),
            Alat::Fillet => (&mut self.jari_fillet, "Jari-jari fillet"),
            Alat::Chamfer => (&mut self.jarak_chamfer, "Jarak chamfer"),
            _ => {
                self.pesan = "Angka tidak dipakai pada perintah ini.".into();
                return;
            }
        };
        if v < 0.0 || (v == 0.0 && nama == "Jarak offset") {
            self.pesan = format!("{nama} harus lebih dari 0.");
            return;
        }
        *tempat = v;
        self.pesan = format!("{nama} = {}", satuan::angka(v, 3));
    }

    fn jalur(&self, d: &Dimuat, e: usize) -> Option<Jalur> {
        let info = &d.gambar.info[e];
        Jalur::dari(&info.jenis, &geo_kini(info))
    }

    /// Bagian semua objek tampil selain entitas `kecuali`, opsional hanya di sekitar kotak `dekat`.
    fn pemotong(&self, d: &Dimuat, kecuali: usize, dekat: Option<(Titik, Titik)>) -> Vec<Bag> {
        let mut v = Vec::new();
        for (i, (a, z)) in d.kotak.iter().enumerate() {
            if d.gambar.objek[i].entitas as usize == kecuali || !self.objek_tampil(d, i) {
                continue;
            }
            if let Some((p, q)) = dekat {
                if z[0] < p[0] || a[0] > q[0] || z[1] < p[1] || a[1] > q[1] {
                    continue;
                }
            }
            bag_bentuk(&d.gambar.objek[i].bentuk, &mut v);
        }
        v
    }

    fn kotak_entitas(d: &Dimuat, e: usize) -> (Titik, Titik) {
        d.kotak[d.gambar.info[e].objek.clone()].iter().fold(([f64::INFINITY; 2], [f64::NEG_INFINITY; 2]), |(a, z), (p, q)| {
            ([a[0].min(p[0]), a[1].min(p[1])], [z[0].max(q[0]), z[1].max(q[1])])
        })
    }

    fn terapkan_r3(&mut self, d: &mut Dimuat, p: Perubahan) -> Vec<usize> {
        let nama = self.alat.nama();
        let mut baru = Vec::new();
        self.jalankan(d, |r, g| baru = r.terapkan(g, nama, p));
        self.pilihan.retain(|&e| e < d.gambar.info.len() && d.gambar.info[e].tampil());
        baru
    }

    /// Garis lurus (LINE) dari entitas, untuk fillet/chamfer.
    fn garis_dari(&self, d: &Dimuat, e: usize) -> Option<[Titik; 2]> {
        let info = &d.gambar.info[e];
        match geo_kini(info) {
            Geo::Simpul { v, .. } if info.jenis == "LINE" && v.len() == 2 => Some([v[0].0, v[1].0]),
            _ => None,
        }
    }

    fn pilih_tambah(&mut self, d: &Dimuat, p: Titik) {
        if let Some(e) = self.entitas_di(d, p) {
            match self.pilihan.iter().position(|&x| x == e) {
                Some(i) => {
                    self.pilihan.remove(i);
                }
                None => self.pilihan.push(e),
            }
        }
    }

    pub(super) fn klik_r3(&mut self, d: &mut Dimuat, mentah: Titik, q: Titik, _shift: bool) {
        self.pesan.clear();
        match self.alat {
            Alat::Offset => {
                if self.jarak_offset <= 0.0 {
                    self.pesan = "Offset: ketik jarak lalu Enter dulu.".into();
                    return;
                }
                match self.pilih_awal.take() {
                    None => {
                        let Some(e) = self.entitas_di(d, mentah) else { return };
                        if self.jalur(d, e).is_none() {
                            self.pesan = "Offset: hanya garis, polyline lurus, lingkaran, dan busur.".into();
                            return;
                        }
                        self.pilih_awal = Some((e, mentah));
                        self.pilihan = vec![e];
                    }
                    Some((e, _)) => {
                        let lap = d.gambar.info[e].lapisan;
                        match self.jalur(d, e).and_then(|j| j.offset(self.jarak_offset, mentah)) {
                            Some(baru) => {
                                self.terapkan_r3(d, Perubahan { baru: vec![(baru, lap)], ..Default::default() });
                            }
                            None => self.pesan = "Offset gagal: jarak lebih besar dari jari-jari.".into(),
                        }
                        self.pilihan.clear();
                    }
                }
            }
            Alat::Trim | Alat::Extend | Alat::Break if self.pilih_awal.is_none() => {
                let Some(e) = self.entitas_di(d, mentah) else { return };
                let Some(j) = self.jalur(d, e) else {
                    self.pesan = format!("{}: hanya garis, polyline lurus, lingkaran, dan busur.", self.alat.nama());
                    return;
                };
                let s = j.param(mentah);
                let hasil = match self.alat {
                    Alat::Trim => {
                        let (a, z) = Self::kotak_entitas(d, e);
                        let pot = j.potong_dengan(&self.pemotong(d, e, Some((a, z))));
                        j.trim(s, &pot).map(|daftar| Perubahan { ganti: vec![(e, daftar)], ..Default::default() })
                    }
                    Alat::Extend => {
                        let (a, z) = d.kotak.iter().fold(([f64::INFINITY; 2], [f64::NEG_INFINITY; 2]), |(a, z), (p, q)| {
                            ([a[0].min(p[0]), a[1].min(p[1])], [z[0].max(q[0]), z[1].max(q[1])])
                        });
                        let jauh = 2.0 * panjang(a, z).max(1.0);
                        j.extend(s, &self.pemotong(d, e, None), jauh).map(|h| match h {
                            Perpanjang::Simpul(v) => Perubahan { simpul: vec![(e, v)], ..Default::default() },
                            Perpanjang::Ganti(b) => Perubahan { ganti: vec![(e, vec![b])], ..Default::default() },
                        })
                    }
                    _ => {
                        // Break: titik pertama dicatat, menunggu titik kedua
                        self.pilih_awal = Some((e, q));
                        self.pilihan = vec![e];
                        return;
                    }
                };
                match hasil {
                    Ok(p) => {
                        self.terapkan_r3(d, p);
                    }
                    Err(m) => self.pesan = m.into(),
                }
            }
            Alat::Break => {
                let Some((e, p1)) = self.pilih_awal.take() else { return };
                if let Some(j) = self.jalur(d, e) {
                    let daftar = j.putus(j.param(p1), j.param(q));
                    self.terapkan_r3(d, Perubahan { ganti: vec![(e, daftar)], ..Default::default() });
                }
                self.atur_alat(Alat::Pilih);
            }
            Alat::Fillet | Alat::Chamfer => {
                let Some(e) = self.entitas_di(d, mentah) else { return };
                let Some(g) = self.garis_dari(d, e) else {
                    self.pesan = format!("{}: klik garis (LINE). Polyline: uraikan dulu dengan Explode (X).", self.alat.nama());
                    return;
                };
                let Some((e1, k1)) = self.pilih_awal.take() else {
                    self.pilih_awal = Some((e, mentah));
                    self.pilihan = vec![e];
                    return;
                };
                if e1 == e {
                    self.pilih_awal = Some((e1, k1));
                    self.pesan = "Klik garis yang lain.".into();
                    return;
                }
                let g1 = self.garis_dari(d, e1).unwrap_or(g);
                let chamfer = self.alat == Alat::Chamfer;
                let nilai = if chamfer { self.jarak_chamfer } else { self.jari_fillet };
                match sudut_dua_garis(g1, k1, g, mentah, nilai, chamfer) {
                    Ok(h) => {
                        let lap = d.gambar.info[e1].lapisan;
                        let p = Perubahan { simpul: vec![(e1, h.garis1.to_vec()), (e, h.garis2.to_vec())], baru: h.sambung.into_iter().map(|b| (b, lap)).collect(), ..Default::default() };
                        self.terapkan_r3(d, p);
                        self.pilihan.clear();
                        self.atur_alat(Alat::Pilih);
                    }
                    Err(m) => {
                        self.pesan = m.into();
                        self.pilihan.clear();
                    }
                }
            }
            Alat::Stretch => {
                self.titik.push(q);
                if let [a, b, dasar, tuju] = self.titik[..] {
                    self.titik.clear();
                    self.stretch(d, a, b, [tuju[0] - dasar[0], tuju[1] - dasar[1]]);
                    self.atur_alat(Alat::Pilih);
                }
            }
            Alat::Array if self.array_polar.is_some() => {
                let (n, isi) = self.array_polar.take().unwrap();
                let langkah = if (isi.abs() - 360.0).abs() < 1e-9 { isi / n as f64 } else { isi / (n as f64 - 1.0).max(1.0) };
                let ubah: Vec<Ubah> = (1..n).map(|k| Ubah::putar(q, (langkah * k as f64).to_radians())).collect();
                self.array(d, &ubah);
            }
            Alat::Array | Alat::Join | Alat::Explode => self.pilih_tambah(d, mentah),
            _ => {}
        }
    }

    fn stretch(&mut self, d: &mut Dimuat, a: Titik, b: Titik, g: Titik) {
        let (lo, hi) = ([a[0].min(b[0]), a[1].min(b[1])], [a[0].max(b[0]), a[1].max(b[1])]);
        let di = |k: &(Titik, Titik)| k.0[0] >= lo[0] && k.0[1] >= lo[1] && k.1[0] <= hi[0] && k.1[1] <= hi[1];
        let sentuh = |k: &(Titik, Titik)| k.0[0] <= hi[0] && k.1[0] >= lo[0] && k.0[1] <= hi[1] && k.1[1] >= lo[1];
        let mut p = Perubahan::default();
        for e in 0..d.gambar.info.len() {
            let info = &d.gambar.info[e];
            let kotak = &d.kotak[info.objek.clone()];
            if info.objek.is_empty() || !info.objek.clone().any(|i| self.objek_tampil(d, i)) || !kotak.iter().any(sentuh) {
                continue;
            }
            match geo_kini(info) {
                Geo::Simpul { v, .. } => {
                    let t: Vec<Titik> = v.iter().map(|x| x.0).collect();
                    if let Some(baru) = stretch_simpul(&t, lo, hi, g) {
                        p.simpul.push((e, baru));
                    }
                }
                // Lingkaran, teks, blok, dan lainnya: ikut pindah bila seluruhnya di dalam jendela
                _ if kotak.iter().all(di) => p.ubah.push((e, Ubah::geser(g[0], g[1]))),
                _ => {}
            }
        }
        if p.simpul.is_empty() && p.ubah.is_empty() {
            self.pesan = "Stretch: tidak ada simpul di dalam jendela.".into();
            return;
        }
        self.terapkan_r3(d, p);
    }

    fn array(&mut self, d: &mut Dimuat, ubah: &[Ubah]) {
        let pilihan = self.pilihan.clone();
        if ubah.is_empty() || pilihan.is_empty() {
            return;
        }
        self.jalankan(d, |r, g| {
            r.salin_banyak(g, "Array", &pilihan, ubah);
        });
        self.atur_alat(Alat::Pilih);
    }

    /// Join/Explode/Array atas pilihan yang sudah ada.
    pub(super) fn jalankan_pilihan_r3(&mut self, d: &mut Dimuat) {
        if !self.lisensi {
            return;
        }
        let pilihan = self.pilihan.clone();
        match self.alat {
            Alat::Join => {
                let mut daftar = Vec::new();
                for &e in &pilihan {
                    match geo_kini(&d.gambar.info[e]) {
                        Geo::Simpul { v, tutup } if v.iter().all(|x| x.1.abs() < 1e-12) => {
                            let mut t: Vec<Titik> = v.iter().map(|x| x.0).collect();
                            if tutup {
                                t.push(t[0]);
                            }
                            daftar.push(t);
                        }
                        _ => {
                            self.pesan = "Join: hanya garis dan polyline lurus.".into();
                            return;
                        }
                    }
                }
                let semua_garis = pilihan.iter().all(|&e| d.gambar.info[e].jenis == "LINE");
                match join(&daftar, semua_garis) {
                    Ok(baru) => {
                        let lap = d.gambar.info[pilihan[0]].lapisan;
                        let b = self.terapkan_r3(d, Perubahan { hapus: pilihan, baru: vec![(baru, lap)], ..Default::default() });
                        self.pilihan = b;
                        self.atur_alat(Alat::Pilih);
                    }
                    Err(m) => self.pesan = m.into(),
                }
            }
            Alat::Explode => {
                let mut p = Perubahan::default();
                for &e in &pilihan {
                    let info = &d.gambar.info[e];
                    match (info.jenis.as_str(), geo_kini(info)) {
                        ("LWPOLYLINE" | "POLYLINE", Geo::Simpul { v, tutup }) => p.ganti.push((e, explode_simpul(&v, tutup))),
                        ("INSERT" | "DIMENSION" | "MTEXT" | "HATCH" | "POLYLINE", _) => {
                            p.hapus.push(e);
                            for o in &d.gambar.objek[info.objek.clone()] {
                                p.baru.extend(entitas_dari_bentuk(&o.bentuk).map(|b| (b, o.lapisan)));
                            }
                        }
                        _ => {}
                    }
                }
                if p.ganti.is_empty() && p.hapus.is_empty() {
                    self.pesan = "Explode: tidak ada polyline, blok, atau dimensi yang dipilih.".into();
                    return;
                }
                self.terapkan_r3(d, p);
                self.pilihan.clear();
                self.atur_alat(Alat::Pilih);
            }
            Alat::Array => {
                self.array_tunda = Some(ArrayTunda {
                    polar: false,
                    baris: "1".into(),
                    kolom: "3".into(),
                    jarak_baris: "1000".into(),
                    jarak_kolom: "1000".into(),
                    jumlah: "6".into(),
                    sudut: "360".into(),
                });
            }
            _ => {}
        }
    }

    /// Dialog Array (persegi atau polar), seperti kotak dialog ARRAY AutoCAD 2007.
    pub fn dialog_array(&mut self, ctx: &egui::Context, d: &mut Dimuat) {
        let Some(t) = &mut self.array_tunda else { return };
        let (mut ok, mut batal) = (false, false);
        egui::Window::new("Array").collapsible(false).resizable(false).show(ctx, |ui| {
            ui.horizontal(|ui| {
                ui.radio_value(&mut t.polar, false, "Persegi");
                ui.radio_value(&mut t.polar, true, "Polar");
            });
            egui::Grid::new("isi_array").show(ui, |ui| {
                let isian = |ui: &mut egui::Ui, nama: &str, v: &mut String| {
                    ui.label(nama);
                    ui.text_edit_singleline(v);
                    ui.end_row();
                };
                if t.polar {
                    isian(ui, "Jumlah objek", &mut t.jumlah);
                    isian(ui, "Sudut isi (°)", &mut t.sudut);
                } else {
                    isian(ui, "Baris", &mut t.baris);
                    isian(ui, "Kolom", &mut t.kolom);
                    isian(ui, "Jarak baris (Y)", &mut t.jarak_baris);
                    isian(ui, "Jarak kolom (X)", &mut t.jarak_kolom);
                }
            });
            if t.polar {
                ui.label("Setelah OK, klik titik pusat.");
            }
            ui.horizontal(|ui| {
                ok = ui.button("OK").clicked() || ui.input(|i| i.key_pressed(Key::Enter));
                batal = ui.button("Batal").clicked() || ui.input(|i| i.key_pressed(Key::Escape));
            });
        });
        if batal {
            self.array_tunda = None;
            return;
        }
        if !ok {
            return;
        }
        let t = self.array_tunda.take().unwrap();
        let angka = |s: &str| s.trim().parse::<f64>().ok();
        if t.polar {
            match (angka(&t.jumlah), angka(&t.sudut)) {
                (Some(n), Some(s)) if n >= 2.0 => self.array_polar = Some((n as usize, s)),
                _ => self.pesan = "Array: jumlah minimal 2 dan sudut harus angka.".into(),
            }
            return;
        }
        match (angka(&t.baris), angka(&t.kolom), angka(&t.jarak_baris), angka(&t.jarak_kolom)) {
            (Some(b), Some(k), Some(dy), Some(dx)) if b >= 1.0 && k >= 1.0 && b * k <= 10_000.0 => {
                let ubah: Vec<Ubah> = (0..b as usize)
                    .flat_map(|i| (0..k as usize).map(move |j| (i, j)))
                    .filter(|&(i, j)| i + j > 0)
                    .map(|(i, j)| Ubah::geser(j as f64 * dx, i as f64 * dy))
                    .collect();
                self.array(d, &ubah);
            }
            _ => self.pesan = "Array: isi baris, kolom (paling banyak 10.000 salinan), dan jarak dengan angka.".into(),
        }
    }
}
