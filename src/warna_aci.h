#pragma once
// Tabel warna ACI (AutoCAD Color Index) 0–255 dan penyesuaian kontras
// untuk latar terang TELISIK.
#include <QColor>

namespace aci {

// Warna RGB untuk indeks ACI 1–255 (indeks lain dikembalikan hitam).
QColor keRgb(int indeks);

// Warna 24-bit DXF (kode 420, format 0xRRGGBB) ke QColor.
QColor dari24bit(int nilai);

// Menyesuaikan warna agar tetap terbaca di atas latar terang:
// putih/ACI 7 menjadi gelap, warna yang sangat terang diredupkan.
QColor sesuaikanLatarTerang(const QColor &warna);

// Menyesuaikan warna untuk latar gelap (hitam): warna sangat gelap dicerahkan.
QColor sesuaikanLatarGelap(const QColor &warna);

} // namespace aci
