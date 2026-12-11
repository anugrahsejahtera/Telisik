# Panduan Claude: dari DWG di TELISIK ke model di RANCANG

Untuk Claude yang memakai dua MCP sekaligus: **TELISIK** (membaca DWG/DXF) dan
**RANCANG** (membangun model bangunan dan RAB). Tujuannya: gambar kerja lama
(sering DWG dari AutoCAD) dibaca ukurannya di TELISIK, lalu disusun ulang
sebagai model di RANCANG. Data tidak pindah otomatis; Claude membaca angka di
TELISIK dan mengetiknya ke RANCANG.

## 1. Buka dan pastikan satuan (TELISIK)

1. `buka_gambar` dengan jalur berkas.
2. Baca baris **Satuan** di ringkasan.
   - `m (berkas: inci; ditebak dari 3 dari 3 dimensi, skala 1,6030)` artinya
     berkas berlabel inci, tetapi angka dimensinya menunjukkan meter dengan
     skala 1,603. Hasil ukur TELISIK sudah memakai satuan dan skala ini.
   - Bila satuan tidak diketahui atau tebakan keliru, buka ulang dengan
     `satuan` (`mm`, `cm`, `m`, `inci`, `kaki`) dan bila perlu `skala`.
3. Cocokkan satu ukuran: `cari_teks` angka dimensi yang jelas (mis. lebar
   bangunan), lalu `ukur_jarak` antara dua titik yang sama. Keduanya harus sama
   sebelum lanjut.

**Penting:** koordinat di TELISIK tetap dalam satuan gambar. Untuk meter:
`meter = koordinat × skala × faktor satuan` (mm 0,001; cm 0,01; m 1; inci 0,0254;
kaki 0,3048). Hasil `ukur_jarak`, `ukur_luas`, `luas_tertutup` dan total
`cari_entitas` sudah memakai skala, dengan nilai meter di dalam kurung bila
satuannya bukan meter.

## 2. Kenali isi gambar (TELISIK)

- `info_gambar` dan `daftar_lapisan`: lapisan apa saja (AS, DINDING, KOLOM,
  PINTU, JENDELA, TEKS ...).
- `tangkap_gambar` untuk melihat denah; perkecil dengan `area` bila padat.
- `cari_entitas` per lapisan: daftar garis/polyline **beserta titik-titiknya**
  dan **total per lapisan** (jumlah, panjang, luas bentuk tertutup). Contoh:
  lapisan AS untuk jarak as, lapisan DINDING untuk panjang dinding total.
- `cari_teks` untuk nama ruang, kode pintu/jendela, dan elevasi.
- `luas_tertutup` untuk luas lantai per ruang bila ruang digambar tertutup.

Catat: titik nol yang dipakai (mis. perpotongan as A-1), jarak antar as,
tebal dinding, ukuran pintu/jendela, nama ruang, peil lantai.

## 3. Bangun model (RANCANG)

1. `buka_proyek` (proyek baru: `buat: true`).
2. `panduan_data` dulu: bentuk isian tiap elemen (dinding, pintu, lantai,
   kolom, atap ...). Satuan RANCANG selalu **meter**.
3. `atur_as`: masukkan as sesuai jarak dari TELISIK, dengan titik nol yang
   sama.
4. `atur_peil` bila gambar menyebut peil lantai/jalan.
5. `terapkan_perubahan`: tambahkan dinding, kolom, lantai, lalu pintu dan
   jendela. Kirim sekelompok elemen sekaligus; semua diperiksa dan ditolak
   utuh bila ada yang tidak sah.
6. Periksa: `gambar_2d` (denah) dibandingkan dengan `tangkap_gambar` di
   TELISIK, `tangkap_layar_3d`, `periksa_model`, dan `ringkasan_ukuran`
   (panjang dinding dan luas lantai harus mendekati total di TELISIK).

## 4. Hal yang sering keliru

- **Satuan ganda.** DWG lama sering berlabel inci padahal digambar dalam mm
  atau m. Selalu cek langkah 1.3 sebelum memindahkan angka.
- **Titik nol berbeda.** Kurangi semua koordinat dengan titik nol yang sama
  sebelum dikonversi ke meter.
- **Dinding dua garis.** Di DWG dinding biasanya dua garis sejajar; di
  RANCANG dinding adalah satu as dengan tebal. Pakai garis tengahnya.
- **Blok.** Pintu, jendela dan perabot sering berupa blok (`daftar_blok`);
  ambil posisi dan lebarnya, bukan garis-garis di dalamnya.
- **Jangan menebak.** Ukuran yang tidak terbaca di gambar ditanyakan ke
  pengguna atau dicatat sebagai asumsi.

## 5. Cetak (TELISIK)

`cetak_pdf` mencetak gambar asli ke PDF: dipaskan ke kertas, atau pada skala
tetap dengan `skala` 50, 100 atau 200. Bila gambar tidak muat pada skala itu,
hasilnya memberi peringatan dan skala yang muat.
