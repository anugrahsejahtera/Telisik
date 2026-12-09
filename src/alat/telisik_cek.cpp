// telisik-cek — alat diagnosis baris perintah TELISIK
// Pemakaian: telisik-cek <berkas.dwg|dxf> [keluaran.png [x1 y1 x2 y2]]
// Menampilkan statistik isi gambar dan (opsional) merender ruang model ke PNG.
#include "dokumen.h"
#include "penyusun_adegan.h"
#include "warna_aci.h"

#include <QGuiApplication>
#include <QImage>
#include <QPainter>

#include <cstdio>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    if (argc < 2) {
        std::fprintf(stderr, "Pemakaian: telisik-cek <berkas.dwg|dxf> [keluaran.png]\n");
        return 2;
    }
    const QStringList arg = QGuiApplication::arguments();
    HasilMuat m = muatBerkas(arg.at(1));
    std::printf("berhasil: %s\n", m.berhasil ? "ya" : "tidak");
    if (!m.pesan.isEmpty())
        std::printf("pesan: %s\n", qPrintable(m.pesan));
    if (!m.berhasil)
        return 1;

    const Dokumen &d = *m.dokumen;
    HasilSusun s = susunRuangModel(d);
    std::printf("jenis: %s | satuan: %s | entitas: %ld | dilewati: %ld\n",
                qPrintable(d.jenisBerkas), qPrintable(namaSatuan(d.satuanSisip)),
                d.jumlahEntitas, d.jumlahDilewati);
    std::printf("ruang model: %zu | ruang kertas: %zu | blok: %zu | lapisan: %zu | objek tampil: %ld\n",
                d.ruangModel.size(), d.ruangKertas.size(), d.blok.size(), d.lapisan.size(),
                s.jumlahObjek);
    const QRectF b = s.batasUtama;
    std::printf("batas tampil: x %.2f..%.2f  y %.2f..%.2f\n", b.left(), b.right(), b.top(), b.bottom());

    std::printf("\n== Jenis entitas terbaca (semua, termasuk isi blok)\n");
    for (const auto &kv : d.jenisTerbaca) {
        auto it = d.jenisDilewati.find(kv.first);
        const long lewat = it != d.jenisDilewati.end() ? it->second : 0;
        std::printf("  %-28s %8ld%s\n", kv.first.c_str(), kv.second,
                    lewat ? qPrintable(QStringLiteral("   (belum tampil: %1)").arg(lewat)) : "");
    }

    std::printf("\n== Blok xref (gambar rujukan luar)\n");
    if (d.blokXref.empty())
        std::printf("  (tidak ada)\n");
    for (const auto &kv : d.blokXref)
        std::printf("  %s -> %s\n", kv.first.c_str(), kv.second.c_str());

    std::printf("\n== INSERT ke blok kosong/tidak ada\n");
    if (s.blokHilang.empty())
        std::printf("  (tidak ada)\n");
    for (const auto &kv : s.blokHilang)
        std::printf("  %-40s %6ld kali\n", kv.first.c_str(), kv.second);

    std::printf("\n== Lapisan (status, objek tampil)\n");
    for (const auto &kv : d.lapisan) {
        const Lapisan &l = kv.second;
        auto it = s.objekPerLapisan.find(l.nama);
        std::printf("  %-36s ACI %3d %-6s %-5s %8ld\n", l.nama.c_str(), l.warna,
                    l.padam ? "PADAM" : "", l.beku ? "BEKU" : "",
                    it != s.objekPerLapisan.end() ? it->second : 0L);
    }

    if (arg.size() > 2) {
        // Area opsional: x1 y1 x2 y2 (koordinat gambar)
        QRectF area = b;
        if (arg.size() >= 7)
            area = QRectF(QPointF(arg.at(3).toDouble(), arg.at(4).toDouble()),
                          QPointF(arg.at(5).toDouble(), arg.at(6).toDouble())).normalized();
        QImage img(2000, 1400, QImage::Format_RGB32);
        img.fill(QColor(0xFF, 0xFD, 0xF7));
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        QRectF r = area.adjusted(-area.width() * .02, -area.height() * .02,
                                 area.width() * .02, area.height() * .02);
        const double sk = std::min(img.width() / r.width(), img.height() / r.height());
        p.translate(img.width() / 2.0, img.height() / 2.0);
        p.scale(sk, -sk);
        p.translate(-r.center().x(), -r.center().y());
        for (int lintas = 0; lintas < 3; ++lintas)
        for (const Ember &e : s.ember) {
            const int urutan = e.latar ? 0 : (e.isian ? 2 : 1);
            if (e.tersembunyi || urutan != lintas)
                continue;
            const QColor warna = aci::sesuaikanLatarTerang(e.warna);
            if (e.isian) {
                p.setPen(Qt::NoPen);
                p.setBrush(warna);
            } else {
                QPen pena(warna, 0);
                pena.setCosmetic(true);
                p.setPen(pena);
                p.setBrush(Qt::NoBrush);
            }
            p.drawPath(e.jalur);
        }
        p.end();
        std::printf("\nPNG: %s\n", img.save(arg.at(2)) ? qPrintable(arg.at(2)) : "gagal disimpan");
    }
    return 0;
}
