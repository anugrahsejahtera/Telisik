# Rancangan Fase P — telisik.exe bebas GPL

Status: **dilaksanakan** (disetujui Pak Fir 9 Des 2026). Catatan pelaksanaan:

- MLINE dari DWG diterima hilang (penulis DXF libdxfrw tidak menulisnya).
- Sudut MTEXT kode 50 ternyata derajat (seperti tulisan AutoCAD), bukan radian.
- telisik-dwg memberi nomor blok anonim `*U`/`*E` yang tersimpan tanpa nomor dan
  menyambung INSERT lewat handle; tanpa ini sisipan blok dinamis hilang dari DXF.
- Catatan konversi ("Tidak ikut terkonversi: ...") hanya ditampilkan saat menyimpan,
  tidak saat membuka DWG.
- Hasil uji: 19 berkas DXF/DWG di `_kirim/` identik dengan pembaca lama (angka dan
  gambar); `telisik-uji-e23` lolos semua, termasuk asrama.dwg yang dulu gagal.

## Tujuan

`telisik.exe`, `telisik-mcp.exe`, dan `telisik-cek.exe` tidak lagi menautkan
libdxfrw (GPL v2), agar bisa dijual dengan serial. DXF dibaca pengurai buatan
sendiri; DWG diubah menjadi DXF oleh program terpisah `telisik-dwg.exe` (tetap
GPL, sumbernya ikut dikemas).

```
telisik.exe ──(DXF)──> pengurai DXF sendiri ──> PembacaDxf ──> Dokumen
     │
     └─(DWG)─> QProcess: telisik-dwg.exe masuk.dwg %TEMP%\...\k.dxf ─> (jalur DXF di atas)
```

## Keadaan sekarang (hasil pemetaan)

| Tempat | Pemakaian libdxfrw |
|---|---|
| `src/pembaca_drw.h/.cpp` (1.139 baris) | `PembacaDrw : DRW_Interface`, menerima struct `DRW_*` |
| `src/dokumen.cpp:135-143` | `dwgR` / `dxfRW` membaca berkas lalu memanggil `PembacaDrw` |
| `src/penyimpan_dxf.cpp:826-908` | `konversiDwgKeDxf` (dx_iface, dx_data, DRW::AC1024) |
| `CMakeLists.txt` | `telisik_inti` menautkan `dxfrw_telisik` dan `dxfrw_konversi` secara PUBLIC, jadi ikut ke semua program |
| pemakai `konversiDwgKeDxf` | `jendela_utama.cpp:1525` (Simpan Sebagai DXF dari DWG), `alat/uji_e23.cpp:112`, `alat/uji_sunting.cpp:52` |

`tambalDxf` (penyimpan) sudah punya pengurai pasangan kode DXF ASCII sendiri,
jadi penyimpanan tidak bergantung pada libdxfrw.

## 1. Pengurai DXF sendiri

### Berkas baru `src/dxf_baca.h/.cpp` (perkiraan ±350 baris)

Pengurai DXF ASCII yang memakai pasangan kode generik, tidak memakai struct per
jenis entitas:

```cpp
struct EntitasDxf {
    std::string jenis;                             // LINE, LWPOLYLINE, ... (huruf besar)
    std::vector<std::pair<int, std::string>> kode; // pasangan apa adanya, berurutan, teks UTF-8
    std::vector<EntitasDxf> anak;                  // VERTEX milik POLYLINE, ATTRIB milik INSERT
    // pembantu: nilai pertama atau ke-n dari suatu kode
    double d(int k, double bawaan = 0, int ke = 0) const;
    int    i(int k, int bawaan = 0) const;
    const std::string &s(int k) const;
    bool   ada(int k) const;
    QPointF titik(int kx, int ke = 0) const;       // (kx, kx+10)
};

class PenerimaDxf {                                // diturunkan oleh PembacaDxf
public:
    virtual void variabelHeader(const std::string &nama, const EntitasDxf &nilai) {}
    virtual void lapisan(const EntitasDxf &) {}
    virtual void awalBlok(const EntitasDxf &) {}
    virtual void akhirBlok() {}
    virtual void entitas(const EntitasDxf &) {}
};

// false bila berkas rusak atau bukan DXF ASCII; *pesan berisi alasannya
bool bacaDxf(const QByteArray &isi, PenerimaDxf &penerima, QString *pesan);
```

Yang ditangani pengurai:
- bagian HEADER (`$INSUNITS`, `$ACADVER`, `$DWGCODEPAGE`), TABLES/LAYER, BLOCKS, ENTITIES; bagian lain dilewati;
- POLYLINE + VERTEX + SEQEND, serta INSERT + ATTRIB + SEQEND, digabung menjadi `anak`;
- ruang kertas dari kode 67 dan dari blok `*Paper_Space*`, sama seperti perilaku sekarang;
- pengodean teks: AC1021 ke atas UTF-8; di bawahnya halaman kode dari `$DWGCODEPAGE` (ANSI_1252 dan seterusnya) lewat `MultiByteToWideChar`; ditambah `\U+XXXX`;
- CRLF/LF, spasi di awal atau akhir, serta berkas tanpa HEADER (DXF R12 minimal).

DXF biner (diawali `AutoCAD Binary DXF`) jarang ada. Usulan saya: arahkan ke
`telisik-dwg.exe` (libdxfrw bisa membacanya) lalu urai DXF ASCII hasilnya. Cara
ini juga satu-satunya yang membuat DXF biner bisa disunting, karena `tambalDxf`
hanya menerima ASCII.

### `pembaca_drw.*` menjadi `pembaca_dxf.*` (`PembacaDxf : PenerimaDxf`)

Logika penerjemahan ke `Primitif` (busur, NURBS, arsir, MTEXT, dimensi, MLINE,
LEADER, teks, OCS, dan lainnya) **tetap**. Yang berubah hanya sumber datanya:
dari medan `DRW_*` menjadi kode DXF, misalnya `data.basePoint` menjadi
`e.titik(10)` dan `data.radious` menjadi `e.d(40)`. Sebuah `switch` pada
`e.jenis` menggantikan daftar `addXxx` virtual. Entitas yang sekarang dilewati
(POINT, RAY, SHAPE, WIPEOUT, IMAGE, dan lainnya) tetap dilewati dan tetap
dihitung.

Bagian yang paling teliti pengerjaannya, karena datanya berurutan di dalam
`kode`: HATCH (loop batas, tepi garis/busur/elips/spline, garis pola
53/43/44/45/46/49), LWPOLYLINE (10/20/42 per simpul), SPLINE (40/10/11/41),
MLINE (11 + 41/42 per elemen), dan LEADER.

Penomoran `urutan` entitas tingkat atas kini dihitung langsung dari urutan
`0 <jenis>` di ENTITIES, aturan yang sama dengan `tambalDxf`. Pencocokan
suntingan saat menyimpan jadi lebih pasti daripada sekarang.

### `dokumen.cpp::muatBerkas`

```
DXF ASCII  -> baca berkas -> bacaDxf(isi, pembaca)
DXF biner  -> konversiDwgKeDxf ke folder sementara -> bacaDxf
DWG        -> konversiDwgKeDxf ke folder sementara -> bacaDxf
              jalurBerkas tetap .dwg, jenisBerkas "DWG 2010" seperti sekarang,
              catatan konversi ("Tidak ikut terkonversi: ...") masuk hasil.pesan
```

## 2. Program terpisah `telisik-dwg.exe` (GPL v2)

- Sumber: `src/dwg/telisik_dwg.cpp` berisi `main()` dan isi `konversiDwgKeDxf`
  yang sekarang (dx_iface, perbaikan nama blok dimensi, buang bertahap), dipindah
  apa adanya. `src/dwg/CMakeLists.txt` berdiri sendiri (libdxfrw + dwg2dxf +
  Qt6::Core) dan dipanggil dari CMakeLists utama lewat `add_subdirectory`. Dengan
  begitu, paket sumber GPL cukup berisi `src/dwg/` + `third_party/libdxfrw` +
  `patches/`, tanpa kode telisik.exe.
- Pemakaian: `telisik-dwg <masuk.dwg|dxf> <keluar.dxf>`. Saya pilih lewat
  **berkas** sementara, bukan pipa: lebih sederhana, dan `tambalDxf` memang perlu
  berkas DXF utuh.
- Kode keluar: 0 berhasil; 1 gagal (alasan di stderr). Catatan "Tidak ikut
  terkonversi: ..." dicetak di stderr dengan awalan `CATATAN: `.
- Argumen dibaca dengan `QCoreApplication::arguments()` agar jalur ber-Unicode
  aman, lalu `toLocal8Bit` untuk libdxfrw. Batasan halaman kode sama seperti
  sekarang.

`konversiDwgKeDxf` di `telisik_inti` (antarmuka di `penyimpan_dxf.h` tidak
berubah) menjadi pemanggil `QProcess`: mencari `telisik-dwg.exe` di folder
program, memberi batas waktu 5 menit, lalu membaca stderr. Bila exe tidak ada,
muncul pesan "Pembuka DWG (telisik-dwg.exe) tidak ditemukan di folder TELISIK."
Pemakai lain (`jendela_utama`, `uji_e23`, `uji_sunting`) tidak perlu diubah.

## 3. CMake

- `telisik_inti`: hapus `dxfrw_telisik dxfrw_konversi` dari `target_link_libraries`.
- Definisi `dxfrw_telisik` dan `dxfrw_konversi` pindah ke `src/dwg/CMakeLists.txt`.
- `telisik-dwg` dibangun sebagai target biasa. Saat uji di folder build, exe-nya
  berada di samping `telisik-uji-e23`.

## 4. Paket, lisensi, dan teks Tentang

- `paket.sh`: tambah target `telisik-dwg`, salin `telisik-dwg.exe`, lalu buat
  `sumber/telisik-dwg-sumber.zip` (`git archive` submodul libdxfrw d68fb1e
  folder src/ + COPYING + cmake, `patches/`, `src/dwg/`, dan
  `SUMBER-TELISIK-DWG.txt` berisi cara bangun). Sumber disertakan langsung
  (GPL v2 §3a), jadi tidak ada kewajiban penawaran tertulis tiga tahun.
  Perkiraan ukuran zip 2–3 MB.
- Tambah pemeriksaan di `paket.sh` (gagal bila tidak lolos):
  `nm -C build-rilis/telisik.exe | grep -E 'DRW_|dxfRW|dwgR|dx_iface'` harus
  kosong, berlaku juga untuk telisik-mcp dan telisik-cek. Diperiksa sebelum
  `strip`.
- `LISENSI.txt`: telisik.exe, telisik-mcp.exe, dan telisik-cek.exe milik
  Anugrah Sejahtera dengan ketentuan pemakaian berserial. telisik-dwg.exe adalah
  program terpisah berlisensi GPL v2, dipanggil sebagai proses lain dan bertukar
  data hanya lewat berkas DXF (format umum).
- `PIHAK-KETIGA.txt`: libdxfrw kini "hanya di telisik-dwg.exe; sumber lengkap
  ada di sumber/telisik-dwg-sumber.zip".
- `jendela_utama.cpp:1395` (Tentang): "Pembaca DXF: buatan TELISIK. Pembuka DWG:
  telisik-dwg.exe, program terpisah memakai libdxfrw (GPL v2); kode sumbernya
  ada di folder sumber/." Kalimat "TELISIK memakai pustaka berlisensi GPL; ...
  hubungi penjual" dihapus.
- `jendela_utama.cpp:1495` (peringatan konversi DWG) tetap, karena isinya masih
  benar.

## 5. Uji (tahap 2)

1. **Sebelum** pengurai diganti: jalankan build lama dengan `telisik-cek` pada
   berkas di `_kirim/` (r12, r2000, r2010, gui_r2010, guest house, rancang,
   asrama.dwg). Catat jumlah entitas per jenis, jumlah dilewati, lapisan, blok,
   dan kotak batas, lalu simpan PNG.
2. Sesudah diganti: bandingkan angka-angka itu (harus sama, kecuali hal yang
   diketahui di bawah) dan bandingkan PNG dengan mata.
3. `telisik-uji-e23` untuk r12/r2000/r2010 (putar, skala, cermin, geser) dan
   asrama.dwg; `telisik-uji-sunting`; `telisik-uji-gui` bila Qt Test ada.
4. Periksa dengan `nm`/`objdump -p` bahwa ketiga exe bebas simbol libdxfrw.
5. Jalankan `paket.sh` dan buka DXF serta DWG dari folder `dist/`.

## Risiko yang sudah terlihat

- **MLINE dari DWG hilang**: `dx_iface::writeEntity` tidak punya penulis MLINE,
  jadi MLINE di DWG yang sekarang tampil tidak akan ikut. MLINE di DXF tetap
  tampil. Pilihan: terima saja (MLINE jarang di gambar Indonesia), atau
  tambahkan penulis MLINE sebagai patch libdxfrw. Yang terakhir ini kode GPL
  dan hanya masuk telisik-dwg.
- DWG kini dibaca dua kali (konversi lalu urai), jadi waktu buka DWG besar
  kira-kira 1,5–2 kali lebih lama.
- Tampilan DWG sekarang bergantung pada kelengkapan penulis DXF libdxfrw.
  Entitas lain di luar MLINE akan diperiksa lewat perbandingan pada langkah
  uji 1–2.
- Saya bukan ahli hukum. Pemisahan proses yang bertukar data lewat berkas
  dengan format umum lazim dianggap "agregasi", bukan karya turunan (GPL FAQ),
  tapi tetap layak dikonfirmasi bila produk dijual luas.

## Urutan kerja tahap 2 (setelah disetujui)

1. Ambil data acuan dari build lama (uji langkah 1).
2. `telisik-dwg` + `src/dwg/CMakeLists.txt`, lalu `konversiDwgKeDxf` lewat QProcess.
3. `dxf_baca.*` + `pembaca_dxf.*`, `dokumen.cpp`, lalu lepas tautan di CMake.
4. Bandingkan hasil, jalankan uji, periksa `nm`.
5. `paket.sh`, lisensi, teks Tentang.

Tiap langkah di-commit terpisah di cabang ini.
