# TELISIK

Aplikasi desktop Windows untuk membuka, mengukur, dan menyunting gambar DWG/DXF.
C++17 + Qt 6 (Widgets, QGraphicsView), CMake, toolchain MinGW (MSYS2 UCRT64).

## Program

| Program | Guna |
|---|---|
| `telisik.exe` | Aplikasi utama (tanpa konsol) |
| `telisik-mcp.exe` | Server MCP (stdio) untuk Claude |
| `telisik-cek.exe` | Alat diagnosis baris perintah |
| `telisik-uji-sunting.exe`, `telisik-uji-e23.exe`, `telisik-uji-gui.exe` | Uji pengembang |
| `telisik-kunci.exe` | **Alat penjual** penerbit serial — jangan ikut dikirim ke pembeli |

## Cara bangun (MSYS2 UCRT64)

Paket yang dibutuhkan:

```
pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,qt6-base,qt6-tools}
```

Ambil kode beserta libdxfrw (submodul, dipatok pada commit d68fb1e):

```
git clone --recurse-submodules <alamat-repo> telisik
```

Lalu jalankan `bangun.sh` dari shell MSYS2. Skrip menerapkan `patches/*.patch` ke libdxfrw
lalu membangun Release ke `build/` (log di `build/bangun.log`).
Jalankan aplikasi dengan `jalankan.bat`.

Paket siap pakai: `./paket.sh` membangun Release (-O2), mengumpulkan semua DLL
(windeployqt + runtime MinGW) ke `dist/TELISIK-<versi>/`, lalu membuat ZIP.
Versi diambil dari `project(VERSION)` di `CMakeLists.txt`.

## Serial

Serial berbasis Nomor Mesin, ditandatangani EdDSA (Monocypher). Kode hanya memuat kunci
publik (`src/lisensi_kunci_publik.h`). Kunci privat disimpan di luar repo:
`%USERPROFILE%\TELISIK_RAHASIA\kunci_privat.txt` — jangan pernah di-commit, dan simpan cadangannya.

## Status fase

| Fase | Status |
|---|---|
| 1, M, R, E1 | Selesai |
| E2 (alat gambar), E3 (ubah) | Ada di kode, lolos `telisik-uji-e23` |
| Serial | Ada |
| P (pengurai DXF sendiri, DWG lewat `telisik-dwg.exe` terpisah) | Selesai |

## Lisensi — penting

DXF dibaca pengurai sendiri (`src/dxf_baca.*`, `src/pembaca_dxf.*`); `telisik.exe`,
`telisik-mcp.exe`, dan `telisik-cek.exe` tidak memuat libdxfrw (`paket.sh` memeriksanya dengan `nm`).
DWG dibuka `telisik-dwg.exe` (`src/dwg/`), program terpisah berlisensi GPL v2 yang memakai libdxfrw
dan dipanggil sebagai proses lain; sumber lengkapnya ikut dikemas di `sumber/telisik-dwg-sumber.zip`.
Pihak ketiga: libdxfrw (GPL v2, hanya di telisik-dwg.exe), Monocypher (BSD-2/CC0), Qt 6 (LGPL v3).
