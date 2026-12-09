// Uji antarmuka (alat pengembang): simulasi klik/ketik pada Kanvas, simpan DXF, cetak PDF.
#include "cetak.h"
#include "dokumen.h"
#include "kanvas.h"
#include "penyimpan_dxf.h"
#include "penyusun_adegan.h"

#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QPrinter>
#include <QTest>
#include <cstdio>

static QPoint px(Kanvas &k, double x, double y)
{
    return k.mapFromScene(QPointF(x, y));
}

static void klik(Kanvas &k, double x, double y, Qt::KeyboardModifiers m = Qt::NoModifier)
{
    const QPoint p = px(k, x, y);
    QTest::mouseMove(k.viewport(), p);
    QTest::mouseClick(k.viewport(), Qt::LeftButton, m, p);
}

static void ketik(Kanvas &k, const char *t)
{
    QTest::keyClicks(&k, QString::fromLatin1(t));
    QTest::keyClick(&k, Qt::Key_Return);
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const QString masuk = QString::fromLocal8Bit(argv[1]);
    const QString keluar = QString::fromLocal8Bit(argv[2]);
    HasilMuat m = muatBerkas(masuk);
    if (!m.berhasil)
        return 1;
    Dokumen &d = *m.dokumen;
    Kanvas k;
    k.resize(1200, 800);
    k.show();
    HasilSusun s = susunRuangModel(d);
    k.tampilkan(std::move(s), d);
    k.aturIzinSunting(true);
    QTest::qWait(50);
    k.aturLapisanAktif("DINDING");

    // Garis berantai: 3 klik + panjang diketik
    k.aturAlat(Alat::Garis);
    klik(k, 0, 4000);
    klik(k, 2000, 4000);
    QTest::mouseMove(k.viewport(), px(k, 2000, 5000));
    ketik(k, "1500");                    // ke atas 1500
    QTest::keyClick(&k, Qt::Key_Escape);
    // Persegi lebar;tinggi
    k.aturAlat(Alat::Persegi);
    klik(k, 3000, 4000);
    QTest::mouseMove(k.viewport(), px(k, 3500, 4500));
    ketik(k, "800;600");
    // Lingkaran jari-jari diketik
    k.aturAlat(Alat::Lingkaran);
    klik(k, 6000, 4000);
    QTest::mouseMove(k.viewport(), px(k, 6500, 4000));
    ketik(k, "450");
    // Busur 3 titik
    k.aturAlat(Alat::Busur);
    klik(k, 7000, 4000);
    klik(k, 7500, 4500);
    klik(k, 8000, 4000);
    // Polyline tertutup (klik titik pertama)
    k.aturAlat(Alat::Polyline);
    klik(k, 0, 6000);
    klik(k, 1000, 6000);
    klik(k, 1000, 7000);
    klik(k, 0, 6000);
    // Salin semua objek: pilih semua lalu salin 2 kali
    k.aturAlat(Alat::Pilih);
    k.pilihSemua();
    const size_t terpilih = k.pilihan().size();
    k.aturAlat(Alat::Salin);
    klik(k, 0, 0);
    QTest::mouseMove(k.viewport(), px(k, 10000, 0));
    ketik(k, "9000");
    klik(k, 0, -9000);
    QTest::keyClick(&k, Qt::Key_Escape);
    // Putar pilihan 90° pada (0,0)
    k.aturAlat(Alat::Putar);
    klik(k, 0, 0);
    ketik(k, "90");
    // Skala pilihan 0,5 (koma desimal)
    k.aturAlat(Alat::Skala);
    klik(k, 0, 0);
    ketik(k, "0,5");
    // Cermin terhadap sumbu Y, hapus aslinya (Ctrl)
    k.aturAlat(Alat::Cermin);
    klik(k, -100, 0);
    klik(k, -100, 1000, Qt::ControlModifier);

    QImage gambar = k.grab().toImage();
    gambar.save(keluar + QStringLiteral(".png"));

    const auto sunt = k.penyunting().daftarSuntingan();
    QFile f(masuk);
    if (!f.open(QIODevice::ReadOnly))
        return 1;
    QByteArray hasil;
    const HasilTambal h = tambalDxf(f.readAll(), sunt, true, &hasil);
    std::printf("terpilih %zu, suntingan %zu, diterapkan %d, ditambah %d, gagal %lld\n", terpilih, sunt.size(),
                h.diterapkan, h.ditambah, static_cast<long long>(h.gagal.size()));
    QString pesan;
    tulisBerkasAman(keluar, hasil, false, &pesan);
    HasilMuat m2 = muatBerkas(keluar);
    long hidup = 0;
    for (const Primitif &p : d.ruangModel)
        hidup += !p.dihapus;
    std::printf("muat ulang %d: %zu entitas (memori hidup %ld)\n", m2.berhasil, m2.berhasil ? m2.dokumen->ruangModel.size() : 0, hidup);

    // Cetak PDF dari gambar hasil
    Kanvas k2;
    k2.resize(1200, 800);
    k2.show();
    HasilSusun s2 = susunRuangModel(*m2.dokumen);
    k2.tampilkan(std::move(s2), *m2.dokumen);
    DialogCetak dlg(&k2);
    dlg.aturBerkas(keluar);
    for (int i = 0; i < 2; ++i) {
        QPrinter pr(QPrinter::HighResolution);
        pr.setOutputFormat(QPrinter::PdfFormat);
        pr.setOutputFileName(keluar + (i ? QStringLiteral(".1-100.pdf") : QStringLiteral(".pas.pdf")));
        pr.setFullPage(true);
        pr.setPageSize(QPageSize(QPageSize::A3));
        pr.setPageOrientation(QPageLayout::Landscape);
        if (i == 1)
            dlg.findChildren<QComboBox *>().at(3)->setCurrentText(QStringLiteral("1:100"));
        dlg.gambarHalaman(&pr);
    }
    std::printf("pdf selesai\n");
    return 0;
}
