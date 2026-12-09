# TELISIK dalam Rust (tahap R0)

Rancangan lengkap: `../docs/RANCANGAN-RUST.md`.

## Isi

| Crate | Hasil | Guna |
|---|---|---|
| `inti` | pustaka | Model gambar, baca DXF (crate `dxf`), DWG lewat `telisik-dwg.exe`, uraian blok/dimensi |
| `cek` | `telisik-cek.exe` | Baca satu berkas dan cetak ringkasan; kode keluar 1 bila gagal |
| `aplikasi` | `telisik.exe` | Penampil egui: buka, geser, zoom, lapisan |

## Bangun

Toolchain `stable-x86_64-pc-windows-gnu` memerlukan `dlltool` dari MSYS2, jadi taruh
`ucrt64\bin` di PATH lebih dulu:

```
set PATH=C:\msys64\ucrt64\bin;%PATH%
cargo build --release
cargo test -p inti
```

## Membuka DWG

DWG diubah menjadi DXF sementara oleh `telisik-dwg.exe` (program GPL terpisah dari Fase P).
Program itu dicari di samping `telisik.exe`, atau di jalur yang ditunjuk variabel
lingkungan `TELISIK_DWG`.

## Cara pakai `telisik.exe`

- Buka: tombol **Buka…**, Ctrl+O, argumen baris perintah, atau seret berkas ke jendela.
- Geser: seret dengan tombol kiri atau tengah tetikus.
- Zoom: roda tetikus (di posisi kursor). Pas layar: klik ganda roda tetikus.
- Lapisan: centang di panel kiri.
