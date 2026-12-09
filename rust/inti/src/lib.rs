//! Inti TELISIK: model gambar dan pembacaan DXF/DWG, tanpa antarmuka.

pub mod gambar;
pub mod warna;

pub use gambar::{baca, Bentuk, Gambar, Lapisan, Objek, Titik};
