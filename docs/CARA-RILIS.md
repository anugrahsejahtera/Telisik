# Cara rilis TELISIK

Satu perintah, dari shell **MSYS2 UCRT64** di folder repo:

```
./rilis.sh
```

## Sebelum menjalankan

1. Naikkan versi di `rust/Cargo.toml`, bagian `[workspace.package]` baris `version = "x.y.z"`,
   dan samakan `inti = { version = "x.y.z", ... }` di `rust/*/Cargo.toml`.
   Ini satu-satunya sumber versi: info versi exe, nama paket, installer, dan tag ikut dari sini.
2. Commit semua perubahan. `rilis.sh` menolak jalan bila ada perubahan belum di-commit
   atau tag versi itu sudah ada.

## Yang dikerjakan `rilis.sh`

1. `rust/paket.sh` — bangun program Rust (release) dan `telisik-dwg.exe` (libdxfrw + patch),
   kumpulkan lisensi dan sumber GPL ke `dist/TELISIK-<versi>/`, buat ZIP dan
   `dist/TELISIK-<versi>-setup.exe` (Inno Setup, `installer/installer.iss`).
2. Push `main`, buat dan push tag `v<versi>`.
3. Buat GitHub Release di repo privat `anugrahsejahtera/Telisik` berisi ZIP dan setup.exe.

## Kebutuhan sekali pasang

- Rust (rustup, toolchain `stable-x86_64-pc-windows-gnu`)
- MSYS2 UCRT64: `pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,python}`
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

Sejak 0.5.0 (versi Rust), telisik.exe dan telisik-mcp.exe bebas GPL dan boleh dijual.
telisik-dwg.exe (libdxfrw, GPL v2) ikut sebagai program terpisah beserta sumbernya di
`sumber/telisik-dwg-sumber.zip`. Lihat `rust/LISENSI.txt` dan `PIHAK-KETIGA.txt` di paket.
