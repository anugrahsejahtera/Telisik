//! Inti TELISIK: model gambar dan pembacaan DXF/DWG, tanpa antarmuka.

pub mod gambar;
pub mod geometri;
pub mod sunting;
pub mod tambal;
pub mod ubah_lanjut;
pub mod anotasi;
pub mod arsir;
pub mod lisensi;
pub mod pdf;
pub mod satuan;
pub mod setelan;
pub mod warna;

pub use gambar::{baca, Bentuk, Gambar, Lapisan, Objek, Titik};
