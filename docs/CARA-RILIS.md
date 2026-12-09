# Cara rilis TELISIK

Satu perintah, dari shell **MSYS2 UCRT64** di folder repo:

```
./rilis.sh
```

## Sebelum menjalankan

1. Naikkan versi di `CMakeLists.txt`, baris `project(telisik VERSION x.y.z ...)`.
   Ini satu-satunya sumber versi: info versi exe, nama paket, installer, dan tag ikut dari sini.
2. Commit semua perubahan. `rilis.sh` menolak jalan bila ada perubahan belum di-commit
   atau tag versi itu sudah ada.

## Yang dikerjakan `rilis.sh`

1. `paket.sh` — patch libdxfrw, bangun Release -O2, periksa dengan `nm` bahwa telisik.exe dkk.
   bebas libdxfrw, kumpulkan DLL, lisensi, `telisik-dwg.exe`, dan sumber GPL-nya
   (`sumber/telisik-dwg-sumber.zip`) ke `dist/TELISIK-<versi>/`, buat `dist/TELISIK-<versi>.zip`.
2. Inno Setup (`installer/installer.iss`) — buat `dist/TELISIK-<versi>-setup.exe`.
3. Push `main`, buat dan push tag `v<versi>`.
4. Buat GitHub Release di repo privat `anugrahsejahtera/Telisik` berisi ZIP dan setup.exe.

## Kebutuhan sekali pasang

- MSYS2 UCRT64: `pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,qt6-base,qt6-svg,qt6-tools}`
- Inno Setup 6 di `C:\Program Files (x86)\Inno Setup 6\`
- GitHub CLI (`gh`)
- Login akun **anugrahsejahtera** tersimpan di Git Credential Manager. Ini sudah terjadi
  saat push pertama. Bila hilang, jalankan sekali di PowerShell lalu login di browser
  sebagai anugrahsejahtera:

  ```
  git -c credential.helper= -c credential.helper=manager fetch https://anugrahsejahtera@github.com/anugrahsejahtera/Telisik.git
  ```

  `gh` boleh tetap login sebagai akun lain; `rilis.sh` memakai token akun usaha dari
  Git Credential Manager hanya selama perintah berjalan.

## Yang tidak ikut paket

- `telisik-kunci.exe` dan `terbitkan_serial.bat` (alat penjual), serta alat uji pengembang.
- Kunci privat serial: tetap di `%USERPROFILE%\TELISIK_RAHASIA\`, jangan pernah masuk repo.

## Lisensi

telisik.exe, telisik-mcp.exe, dan telisik-cek.exe bebas GPL. Hanya `telisik-dwg.exe` yang memuat
libdxfrw (GPL v2); kode sumbernya wajib ikut setiap paket (sudah otomatis lewat `paket.sh`).
Lihat `LISENSI.txt` dan `PIHAK-KETIGA.txt`.
