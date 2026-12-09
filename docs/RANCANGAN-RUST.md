# Rancangan: TELISIK ditulis ulang dalam Rust

Status: **rancangan, belum ada kode**. Disusun 9 Des 2026 atas keputusan Pak Fir
("tetap ke Rust"). Kode C++ yang sekarang tetap menjadi produk yang dirilis sampai
versi Rust mencapai kesetaraan (tahap R1).

## 1. Tujuan

1. Seluruh TELISIK ditulis ulang dalam Rust: penampil, ukur, sunting, cetak, serial, server MCP.
2. Alat gambar dan ubah dilengkapi setara **alat dasar AutoCAD 2007** (daftar di bagian 5).
3. `telisik.exe` tetap **bebas GPL**, sehingga bisa dijual dengan serial.
4. Pembeli lama **tidak perlu aktivasi ulang**: nomor mesin dan serial harus sama persis.

Yang **bukan** tujuan: 3D (solid, mesh, render), tata letak *paper space* lengkap, xref,
blok dinamis, skrip LISP/VBA, membaca SHX secara akurat sejak awal.

## 2. Keputusan teknis

| Bagian | Pilihan | Alasan | Lisensi |
|---|---|---|---|
| Bahasa | Rust stable, target `x86_64-pc-windows-gnu` | Sudah terpasang (1.100.1), satu toolchain dengan MSYS2 | — |
| Antarmuka | **egui / eframe** | Rust murni, kanvas gambar sendiri mudah, exe tunggal tanpa DLL Qt | MIT/Apache-2.0 |
| Gambar kanvas | `egui::Painter` dulu; pindah ke `wgpu` *callback* bila gambar besar lambat | Mulai sederhana, ada jalan naik kelas | MIT/Apache-2.0 |
| Baca/tulis DXF | crate **`dxf`** | R12–2018, baca dan tulis, sudah matang | MIT |
| Baca DWG | **`telisik-dwg.exe` dari Fase P, dipakai apa adanya** | Rust tidak punya pembaca DWG yang matang; program terpisah menjaga GPL di luar `telisik.exe` | GPL v2 (terpisah) |
| Indeks ruang (pilih, snap) | `rstar` | R-tree siap pakai | MIT/Apache-2.0 |
| Offset, trim, fillet polyline bertumpu busur | `cavalier_contours` | Offset polyline dengan busur, sudah teruji | MIT/Apache-2.0 |
| Geometri dasar | `glam` (vektor) + modul geometri sendiri | Perpotongan garis/busur/lingkaran ditulis sendiri, kecil dan teruji | MIT/Apache-2.0 |
| Serial | **`monocypher.c` yang sama**, dikompilasi lewat crate `cc` | Monocypher memakai EdDSA-BLAKE2b, bukan Ed25519 standar: crate lain tidak bisa memeriksa serial lama | BSD-2/CC0 |
| Nomor mesin | `MachineGuid` dari registry + SHA-256 (`sha2`) | Rumus sama dengan `lisensi.cpp`: `TLSK-XXXX-XXXX-XXXX-XXXX` | MIT/Apache-2.0 |
| Setelan | Registry `HKCU\Software\Firdaus Dabamona\TELISIK` (`winreg`) | Lokasi sama dengan versi C++, jadi aktivasi dan setelan lama terbaca | MIT |
| Cetak | **Ekspor PDF** (`krilla` atau `printpdf`) lalu dibuka di penampil PDF Windows | Cetak langsung ke printer dari Rust di Windows rumit; PDF sudah cukup untuk kebiasaan kerja sekarang | MIT/Apache-2.0 |
| Server MCP | `serde_json` di atas stdio, ditulis tangan seperti sekarang | Protokolnya kecil; tidak perlu SDK | MIT/Apache-2.0 |
| Installer | Inno Setup dan `installer.iss` yang sudah ada | Hanya daftar berkasnya yang berubah | — |

**Akibat yang menguntungkan:** paket turun dari sekitar 100 MB (Qt + ICU) menjadi
sekitar 10–20 MB, berisi `telisik.exe`, `telisik-mcp.exe`, dan `telisik-dwg.exe`
beserta DLL-nya.

## 3. Susunan kode

Satu *workspace* Cargo di folder `rust/` dalam repo yang sama:

```
rust/
  Cargo.toml              workspace
  inti/                   tanpa antarmuka, bisa diuji otomatis
    src/dokumen.rs        entitas, lapisan, blok, gaya — model data sendiri
    src/baca.rs           DXF lewat crate dxf; DWG lewat telisik-dwg.exe -> DXF sementara
    src/tulis.rs          simpan DXF
    src/geometri.rs       perpotongan, jarak, proyeksi, busur
    src/indeks.rs         R-tree untuk pilih dan snap
    src/perintah/         satu berkas per perintah gambar/ubah (bagian 5)
    src/urungkan.rs       urungkan/ulangi berbasis perintah
    src/lisensi.rs        nomor mesin, periksa serial (monocypher.c lewat cc)
  aplikasi/               telisik.exe (eframe)
    src/kanvas.rs         gambar, pan, zoom, pilih, snap
    src/baris_perintah.rs alias gaya AutoCAD: L, PL, C, A, O, TR, EX, F, CHA, AR, ...
    src/panel/            lapisan, properti, hasil ukur
    src/cetak.rs          ekspor PDF
  mcp/                    telisik-mcp.exe
  cek/                    telisik-cek.exe (alat uji baris perintah)
  kunci/                  telisik-kunci.exe (alat penjual, tidak ikut paket)
```

Aturannya: semua logika ada di `inti` dan punya uji; `aplikasi` hanya menampilkan dan
meneruskan masukan.

## 4. Pakai ulang dari versi C++

| Dipakai apa adanya | Ditulis ulang |
|---|---|
| `telisik-dwg.exe` (Fase P) beserta patch libdxfrw | Semua kode `src/` (sekitar 9.500 baris) |
| `monocypher.c` | — |
| Ikon `res/telisik.ico`, `installer.iss`, `Indonesian.isl` | `paket.sh`, `rilis.sh` (disederhanakan untuk Cargo) |
| Kunci publik serial, rumus nomor mesin | — |
| Folder 623 DWG di `1. GAMBAR CAD` sebagai **bahan uji tetap** | — |

## 5. Cakupan alat setara AutoCAD 2007

Tanda: **ada** = sudah ada di TELISIK C++, wajib setara di Rust; **baru** = belum ada.

### Gambar
| Perintah | Alias | Status |
|---|---|---|
| Line | L | ada |
| Polyline (segmen garis dan busur, lebar) | PL | ada (tanpa busur dan lebar) |
| Rectangle | REC | ada |
| Circle (pusat-jari, pusat-diameter, 2P, 3P, TTR) | C | ada (pusat-jari) |
| Arc (3 titik, pusat-awal-akhir, dan varian lain) | A | ada (3 titik) |
| Polygon | POL | baru |
| Ellipse dan busur elips | EL | baru |
| Spline | SPL | baru |
| Point | PO | baru |
| Construction line / Ray | XL / RAY | baru |
| Hatch (pola ANSI31, ANSI37, SOLID, dll.) | H | baru |
| Text | DT | ada |
| MText | T | baru |
| Dimensi linear, aligned, angular, radius, diameter | DLI, DAL, DAN, DRA, DDI | baru (yang ada baru ukur, bukan objek dimensi) |
| Leader | LE | baru |
| Block: buat, sisip | B, I | baru |
| Table | — | tidak masuk cakupan |

### Ubah
| Perintah | Alias | Status |
|---|---|---|
| Move, Copy, Rotate, Scale, Mirror | M, CO, RO, SC, MI | ada |
| Erase | E | ada |
| Offset | O | baru |
| Trim, Extend | TR, EX | baru |
| Fillet, Chamfer | F, CHA | baru |
| Array (persegi, polar) | AR | baru |
| Stretch | S | baru |
| Break, Join | BR, J | baru |
| Explode | X | baru |
| Lengthen | LEN | baru |
| Edit polyline | PE | baru |
| Grip (seret titik pegangan) | — | baru |

### Bantuan gambar
| Fitur | Status |
|---|---|
| Object snap: Endpoint, Midpoint, Center, Intersection, Perpendicular, Tangent, Nearest, Quadrant, Insertion | baru (versi C++ perlu dicek) |
| Ortho (F8), Polar tracking (F10), Snap dan Grid (F9/F7) | baru |
| Baris perintah dengan alias dan masukan angka (`@100,0`, `@50<45`) | baru |
| Pengelola lapisan: hidup/mati, beku, kunci, warna, jenis garis | sebagian (hidup/mati) |
| Jenis garis (CONTINUOUS, DASHED, CENTER, HIDDEN) dan skala jenis garis | baru |
| Panel properti dan Match Properties (MA) | sebagian (info entitas) |
| Urungkan dan ulangi tanpa batas | perlu dicek |

### Yang sudah ada dan wajib tetap ada
Ukur jarak, luas, koordinat, jari-jari, diameter, sudut, dan panjang busur; cari dan
ekstrak teks; info entitas; latar gelap; cetak (menjadi ekspor PDF); serial; server MCP.

## 6. Tahapan

Setiap tahap diakhiri laporan, lalu **berhenti menunggu "LANJUT"**.

| Tahap | Isi | Selesai bila |
|---|---|---|
| **R0 Kerangka** | Workspace Cargo, buka DXF dan DWG (lewat `telisik-dwg.exe`), tampil, pan/zoom, lapisan hidup/mati | Uji baca 623 DWG minimal sama dengan versi C++ (496 terbaca); gambar besar tetap lancar |
| **R1 Kesetaraan** | Semua fitur versi C++: ukur, pilih, sunting E2/E3, simpan DXF, cetak PDF, serial, MCP, paket dan installer | Serial pembeli lama tetap aktif; Pak Fir memakai versi Rust untuk kerja harian |
| **R2 Bantuan gambar** | Osnap, ortho, polar, grid, baris perintah, alias, masukan angka, grip, urungkan | Bisa menggambar denah sederhana hanya dengan papan ketik dan tetikus seperti di AutoCAD |
| **R3 Ubah** | Offset, trim, extend, fillet, chamfer, array, stretch, break, join, explode, lengthen, PE | Tiap perintah punya uji di `inti` |
| **R4 Gambar lanjutan** | Polygon, elips, spline, hatch, MText, dimensi, leader, blok, jenis garis | Berkas hasil dibuka benar di AutoCAD atau ODA viewer |
| **R5 Rilis** | Ganti produk C++ dengan versi Rust, rilis lewat `rilis.sh` | Installer baru terbit di GitHub |

## 7. Risiko dan hal yang harus jujur disampaikan

1. **Ini proyek berbulan-bulan.** Sampai R1 selesai, tidak ada fitur baru yang bisa dijual;
   versi C++ tetap dirawat untuk perbaikan penting.
2. **Membaca DWG tidak membaik karena Rust.** Sekitar 20% DWG di folder kerja masih gagal;
   perbaikannya tetap di `telisik-dwg.exe` (patch libdxfrw, atau cadangan ODA File Converter
   yang dipasang pemakai sendiri).
3. **Kesetiaan crate `dxf`** pada berkas lapangan belum terbukti. R0 harus mengujinya dengan
   bahan uji tetap sebelum keputusan ini dikunci.
4. **Kinerja egui** untuk gambar sangat besar (puluhan ribu entitas) belum terbukti;
   jalan keluarnya ada (wgpu, cache tessellation), tetapi menambah kerja.
5. **Cetak langsung ke printer hilang**, diganti ekspor PDF. Bila cetak langsung wajib, perlu
   kerja tambahan lewat API Windows.
6. **Teks SHX**: AutoCAD memakai fon SHX; versi awal memakai fon TrueType pengganti, sehingga
   lebar teks bisa sedikit berbeda dari AutoCAD.
7. **Serial**: rumus nomor mesin, format serial, dan lokasi registry harus sama persis. Uji di
   R1 memakai serial asli yang sudah tersimpan di komputer ini.

## 8. Yang perlu diputuskan Pak Fir sebelum R0

1. Setuju dengan tumpukan teknologi di bagian 2, terutama **egui** dan **cetak lewat PDF**?
2. Kode Rust di folder `rust/` dalam repo yang sama (usul saya), atau repo baru?
3. PR #1 Fase P digabung ke `main` dulu, karena versi Rust bergantung pada `telisik-dwg.exe`?
4. Ada perintah AutoCAD 2007 lain yang wajib masuk, atau yang boleh dibuang dari bagian 5?
