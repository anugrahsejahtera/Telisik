// Uji penyuntingan tanpa antarmuka: memindahkan / menghapus entitas lalu
// menambal DXF dan memuatnya kembali.
//   telisik-uji-sunting <masuk> <keluar> [pindah dx dy | hapus-satu]
#include "dokumen.h"
#include "penyimpan_dxf.h"
#include "penyunting.h"

#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    if (argc < 3) {
        std::fprintf(stderr, "pakai: telisik-uji-sunting masuk keluar [pindah dx dy]\n");
        return 2;
    }
    const QString masuk = QString::fromLocal8Bit(argv[1]);
    const QString keluar = QString::fromLocal8Bit(argv[2]);
    HasilMuat m = muatBerkas(masuk);
    if (!m.berhasil) {
        std::fprintf(stderr, "gagal muat: %s\n", qPrintable(m.pesan));
        return 1;
    }
    Dokumen &d = *m.dokumen;
    Penyunting s;
    s.aturDokumen(&d);
    std::vector<long> semua;
    for (size_t i = 0; i < d.ruangModel.size(); ++i)
        if (d.ruangModel[i].induk < 0)
            semua.push_back(static_cast<long>(i));
    const double dx = argc > 4 ? std::atof(argv[4]) : 1000.0;
    const double dy = argc > 5 ? std::atof(argv[5]) : 500.0;
    const auto b = s.pindah(semua, QPointF(dx, dy));
    long bisa = 0;
    for (long e : semua)
        bisa += s.bisaDipindah(e);
    std::printf("entitas tingkat atas %zu, dapat dipindah %ld, berubah %zu\n", semua.size(), bisa, b.size());

    const bool dwg = d.jenisBerkas.startsWith(QStringLiteral("DWG"), Qt::CaseInsensitive);
    QByteArray asli;
    QTemporaryDir tmp;
    if (dwg) {
        QString pesan;
        const QString j = qEnvironmentVariableIsSet("SIMPAN_KONVERSI") ? keluar + QStringLiteral(".konv.dxf")
                                                                       : tmp.filePath(QStringLiteral("k.dxf"));
        if (!konversiDwgKeDxf(masuk, j, &pesan)) {
            std::fprintf(stderr, "konversi gagal: %s\n", qPrintable(pesan));
            return 1;
        }
        if (!pesan.isEmpty())
            std::printf("catatan konversi: %s\n", qPrintable(pesan));
        QFile f(j);
        f.open(QIODevice::ReadOnly);
        asli = f.readAll();
    } else {
        QFile f(masuk);
        f.open(QIODevice::ReadOnly);
        asli = f.readAll();
    }
    QByteArray hasil;
    const auto sunt = s.daftarSuntingan();
    HasilTambal h = tambalDxf(asli, sunt, !dwg, &hasil);
    std::printf("tambal: berhasil=%d diterapkan=%d gagal=%lld dari %zu %s\n", h.berhasil, h.diterapkan,
                static_cast<long long>(h.gagal.size()), sunt.size(), qPrintable(h.pesan));
    for (int i = 0; i < std::min<qsizetype>(h.gagal.size(), 10); ++i)
        std::printf("  gagal: %s\n", qPrintable(h.gagal[i]));
    QString pesan;
    if (!tulisBerkasAman(keluar, hasil, false, &pesan)) {
        std::fprintf(stderr, "tulis gagal: %s\n", qPrintable(pesan));
        return 1;
    }
    HasilMuat m2 = muatBerkas(keluar);
    std::printf("muat ulang: %d, entitas %zu (asal %zu)\n", m2.berhasil, m2.berhasil ? m2.dokumen->ruangModel.size() : 0,
                d.ruangModel.size());
    if (!m2.berhasil)
        return 1;
    if (m2.dokumen->ruangModel.size() != d.ruangModel.size()) {
        std::map<std::string, long> a, b;
        for (const Primitif &p : d.ruangModel)
            ++a[p.jenisEntitas];
        for (const Primitif &p : m2.dokumen->ruangModel)
            ++b[p.jenisEntitas];
        for (const auto &[j, n] : a)
            if (b[j] != n)
                std::printf("  jenis %s: asal %ld, hasil %ld\n", j.c_str(), n, b[j]);
        for (const auto &[j, n] : b)
            if (!a.count(j))
                std::printf("  jenis %s: asal 0, hasil %ld\n", j.c_str(), n);
        return 1;
    }
    // Bandingkan geometri hasil muat ulang dengan hasil suntingan di memori
    int beda = 0;
    for (size_t i = 0; i < d.ruangModel.size(); ++i) {
        const Primitif &a = d.ruangModel[i], &b = m2.dokumen->ruangModel[i];
        QPointF pa = a.jalur.boundingRect().center(), pb = b.jalur.boundingRect().center();
        if (a.jenis == Primitif::Jenis::Sisipan) {
            pa = Penyunting::titikSisip(a);
            pb = Penyunting::titikSisip(b);
        } else if (a.jalur.isEmpty()) {
            pa = a.titikTeks;
            pb = b.titikTeks;
        }
        const double e = std::hypot(pa.x() - pb.x(), pa.y() - pb.y());
        if (e > 1e-6) {
            ++beda;
            std::printf("  BEDA %s #%zu: %.6f\n", a.jenisEntitas, i, e);
        }
    }
    std::printf("geometri beda: %d\n", beda);
    return beda ? 1 : 0;
}
