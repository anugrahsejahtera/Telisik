#include "warna_aci.h"

#include <array>

namespace aci {

namespace {

// Membangun tabel ACI satu kali. Indeks 10–249 tersusun dari 24 rona
// (langkah 15°) × 5 tingkat kecerahan × 2 tingkat kejenuhan, sesuai pola
// tabel standar AutoCAD.
std::array<QColor, 256> bangunTabel()
{
    std::array<QColor, 256> t;
    t.fill(QColor(0, 0, 0));

    t[1] = QColor(255, 0, 0);
    t[2] = QColor(255, 255, 0);
    t[3] = QColor(0, 255, 0);
    t[4] = QColor(0, 255, 255);
    t[5] = QColor(0, 0, 255);
    t[6] = QColor(255, 0, 255);
    t[7] = QColor(255, 255, 255);
    t[8] = QColor(128, 128, 128);
    t[9] = QColor(192, 192, 192);

    const double tingkatNilai[5] = {1.0, 165.0 / 255.0, 127.0 / 255.0,
                                    76.0 / 255.0, 38.0 / 255.0};
    for (int i = 10; i <= 249; ++i) {
        const int urut = i - 10;
        const int rona = (urut / 10) * 15;          // derajat
        const int k = urut % 10;
        const double nilai = tingkatNilai[k / 2];
        const double jenuh = (k % 2 == 0) ? 1.0 : 0.5;
        t[i] = QColor::fromHsvF(rona / 360.0, jenuh, nilai);
    }

    t[250] = QColor(0x33, 0x33, 0x33);
    t[251] = QColor(0x50, 0x50, 0x50);
    t[252] = QColor(0x69, 0x69, 0x69);
    t[253] = QColor(0x82, 0x82, 0x82);
    t[254] = QColor(0xBE, 0xBE, 0xBE);
    t[255] = QColor(0xFF, 0xFF, 0xFF);
    return t;
}

const std::array<QColor, 256> &tabel()
{
    static const std::array<QColor, 256> t = bangunTabel();
    return t;
}

} // namespace

QColor keRgb(int indeks)
{
    if (indeks < 1 || indeks > 255)
        return QColor(0, 0, 0);
    return tabel()[static_cast<size_t>(indeks)];
}

QColor dari24bit(int nilai)
{
    return QColor((nilai >> 16) & 0xFF, (nilai >> 8) & 0xFF, nilai & 0xFF);
}

QColor sesuaikanLatarTerang(const QColor &warna)
{
    // Kecerahan relatif sederhana (0–1)
    const double terang = (0.299 * warna.redF() + 0.587 * warna.greenF()
                           + 0.114 * warna.blueF());
    if (terang > 0.92)                       // putih atau hampir putih
        return QColor(0x1F, 0x29, 0x33);     // arang gelap
    if (terang > 0.70) {                     // kuning, sian muda, dsb.
        const double f = 0.62;
        return QColor::fromRgbF(warna.redF() * f, warna.greenF() * f,
                                warna.blueF() * f);
    }
    return warna;
}

QColor sesuaikanLatarGelap(const QColor &warna)
{
    const double terang = (0.299 * warna.redF() + 0.587 * warna.greenF()
                           + 0.114 * warna.blueF());
    if (terang < 0.08)                       // hitam atau hampir hitam
        return QColor(0xF2, 0xF2, 0xF2);
    if (terang < 0.30) {                     // abu-abu tua, biru tua, dsb.
        const double f = 0.45;
        return QColor::fromRgbF(warna.redF() + (1 - warna.redF()) * f,
                                warna.greenF() + (1 - warna.greenF()) * f,
                                warna.blueF() + (1 - warna.blueF()) * f);
    }
    return warna;
}

} // namespace aci
