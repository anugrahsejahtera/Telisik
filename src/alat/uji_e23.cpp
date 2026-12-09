// Uji Fase E2/E3 tanpa antarmuka: menambah objek baru, menyalin, memutar,
// menskala, dan mencerminkan, lalu menambal DXF, memuat ulang, dan
// membandingkan geometri hasil muat ulang dengan memori.
//   telisik-uji-e23 <masuk.dxf|dwg> <keluar.dxf> [putar|skala|cermin|geser]
#include "dokumen.h"
#include "pembangun_entitas.h"
#include "penyimpan_dxf.h"
#include "penyunting.h"

#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

namespace {

QPointF ciri(const Primitif &p)
{
    if (p.jenis == Primitif::Jenis::Sisipan)
        return Penyunting::titikSisip(p);
    if (!p.teks.isEmpty())
        return p.titikTeks;
    return p.jalur.boundingRect().center();
}

} // namespace

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    if (argc < 3) {
        std::fprintf(stderr, "pakai: telisik-uji-e23 masuk keluar [putar|skala|cermin|geser]\n");
        return 2;
    }
    const QString masuk = QString::fromLocal8Bit(argv[1]);
    const QString keluar = QString::fromLocal8Bit(argv[2]);
    const std::string mode = argc > 3 ? argv[3] : "putar";
    HasilMuat m = muatBerkas(masuk);
    if (!m.berhasil) {
        std::fprintf(stderr, "gagal muat: %s\n", qPrintable(m.pesan));
        return 1;
    }
    Dokumen &d = *m.dokumen;
    Penyunting s;
    s.aturDokumen(&d);
    const size_t awal = d.ruangModel.size();

    QRectF b;
    std::vector<long> semua;
    for (size_t i = 0; i < d.ruangModel.size(); ++i) {
        if (d.ruangModel[i].induk >= 0)
            continue;
        semua.push_back(static_cast<long>(i));
        const QRectF r = d.ruangModel[i].jalur.boundingRect();
        if (!r.isEmpty())
            b = b.isNull() ? r : b.united(r);
    }
    if (b.isNull())
        b = QRectF(0, 0, 100, 100);
    const QPointF c = b.center();
    const double u = std::max(b.width(), b.height());

    // E2: objek baru
    std::vector<Primitif> baru;
    baru.push_back(buatGaris(c, c + QPointF(u * 0.3, u * 0.1), "0"));
    baru.push_back(buatPolyline({c, c + QPointF(u * 0.2, 0), c + QPointF(u * 0.2, u * 0.2), c + QPointF(0, u * 0.2)},
                                {0, 0.4, 0, 0}, true, "0"));
    baru.push_back(buatLingkaran(c + QPointF(-u * 0.2, 0), u * 0.05, "0"));
    baru.push_back(buatBusur(c + QPointF(0, -u * 0.2), u * 0.07, 0.3, 2.2, "0"));
    baru.push_back(buatTeks(c + QPointF(u * 0.1, -u * 0.1), QStringLiteral("Uji TELISIK é ±"), u * 0.02, 30.0, "0"));
    std::vector<long> idxBaru;
    s.tambah(baru, QStringLiteral("Tambah"), &idxBaru);

    // E3: transformasi
    QTransform t;
    if (mode == "putar")
        t = QTransform::fromTranslate(-c.x(), -c.y()) * QTransform().rotate(37.0) * QTransform::fromTranslate(c.x() + u, c.y());
    else if (mode == "skala")
        t = QTransform::fromTranslate(-c.x(), -c.y()) * QTransform::fromScale(1.7, 1.7) * QTransform::fromTranslate(c.x(), c.y() + u);
    else if (mode == "cermin")
        t = QTransform::fromTranslate(-c.x(), -c.y()) * QTransform::fromScale(-1, 1) * QTransform::fromTranslate(c.x() + u * 1.5, c.y());
    else
        t = QTransform::fromTranslate(u * 1.2, u * 0.3);

    std::vector<long> sumber = semua;
    sumber.insert(sumber.end(), idxBaru.begin(), idxBaru.end());
    int lewatSalin = 0, lewatUbah = 0;
    std::vector<long> salinan;
    s.salin(sumber, t, QStringLiteral("Salin"), &salinan, &lewatSalin);
    // Ubah bentuk asli (sebagian) dan salinan
    std::vector<long> separuh;
    for (size_t k = 0; k < semua.size(); k += 2)
        separuh.push_back(semua[k]);
    const QTransform t2 = QTransform::fromTranslate(-c.x(), -c.y()) * QTransform().rotate(-15.0)
                          * QTransform::fromScale(1.1, 1.1) * QTransform::fromTranslate(c.x(), c.y() - u);
    s.ubahBentuk(separuh, t2, QStringLiteral("Ubah"), &lewatUbah);
    s.ubahBentuk(idxBaru, t2, QStringLiteral("Ubah baru"), &lewatUbah);
    std::printf("asal %zu, baru %zu, salinan %zu (dilewati %d), ubah dilewati %d\n", awal, idxBaru.size(),
                salinan.size(), lewatSalin, lewatUbah);

    const bool dwg = d.jenisBerkas.startsWith(QStringLiteral("DWG"), Qt::CaseInsensitive);
    QByteArray asli;
    QTemporaryDir tmp;
    if (dwg) {
        QString pesan;
        const QString j = tmp.filePath(QStringLiteral("k.dxf"));
        if (!konversiDwgKeDxf(masuk, j, &pesan)) {
            std::fprintf(stderr, "konversi gagal: %s\n", qPrintable(pesan));
            return 1;
        }
        QFile f(j);
        if (!f.open(QIODevice::ReadOnly))
            return 1;
        asli = f.readAll();
    } else {
        QFile f(masuk);
        if (!f.open(QIODevice::ReadOnly))
            return 1;
        asli = f.readAll();
    }
    QByteArray hasil;
    const auto sunt = s.daftarSuntingan();
    HasilTambal h = tambalDxf(asli, sunt, !dwg, &hasil);
    std::printf("tambal: berhasil=%d diterapkan=%d ditambah=%d gagal=%lld dari %zu %s\n", h.berhasil, h.diterapkan,
                h.ditambah, static_cast<long long>(h.gagal.size()), sunt.size(), qPrintable(h.pesan));
    for (int i = 0; i < std::min<qsizetype>(h.gagal.size(), 10); ++i)
        std::printf("  gagal: %s\n", qPrintable(h.gagal[i]));
    QString pesan;
    if (!tulisBerkasAman(keluar, hasil, false, &pesan)) {
        std::fprintf(stderr, "tulis gagal: %s\n", qPrintable(pesan));
        return 1;
    }
    HasilMuat m2 = muatBerkas(keluar);
    if (!m2.berhasil) {
        std::printf("muat ulang GAGAL: %s\n", qPrintable(m2.pesan));
        return 1;
    }
    // Bandingkan: entitas hidup di memori (urut: berkas lalu baru) vs hasil muat ulang
    std::vector<const Primitif *> hidup;
    for (const Primitif &p : d.ruangModel)
        if (!p.dihapus && !p.baru)
            hidup.push_back(&p);
    for (const Primitif &p : d.ruangModel)
        if (!p.dihapus && p.baru)
            hidup.push_back(&p);
    const auto &hasilMuat = m2.dokumen->ruangModel;
    std::printf("muat ulang: entitas %zu (diharapkan %zu)\n", hasilMuat.size(), hidup.size());
    if (hasilMuat.size() != hidup.size()) {
        std::map<std::string, long> a, bb;
        for (const Primitif *p : hidup)
            ++a[p->jenisEntitas];
        for (const Primitif &p : hasilMuat)
            ++bb[p.jenisEntitas];
        for (const auto &[j, n] : a)
            if (bb[j] != n)
                std::printf("  jenis %s: memori %ld, hasil %ld\n", j.c_str(), n, bb[j]);
        return 1;
    }
    int beda = 0;
    for (size_t i = 0; i < hidup.size(); ++i) {
        const Primitif &a = *hidup[i], &q = hasilMuat[i];
        const QPointF pa = ciri(a), pb = ciri(q);
        const double e = std::hypot(pa.x() - pb.x(), pa.y() - pb.y());
        const QRectF ra = a.jalur.boundingRect(), rb = q.jalur.boundingRect();
        const double eu = std::fabs(ra.width() - rb.width()) + std::fabs(ra.height() - rb.height());
        const bool jenisSama = std::strcmp(a.jenisEntitas, q.jenisEntitas) == 0
                               || (std::strcmp(a.jenisEntitas, "LWPOLYLINE") == 0 && std::strcmp(q.jenisEntitas, "POLYLINE") == 0);
        if (!jenisSama || e > 1e-5 * std::max(1.0, u)
            || eu > 2e-3 * std::max(1.0, std::max(ra.width(), ra.height()))) {
            if (++beda <= 15)
                std::printf("  BEDA #%zu %s/%s posisi %.6g ukuran %.6g (baru=%d sumber=%ld ubahUmum=%d)\n", i,
                            a.jenisEntitas, q.jenisEntitas, e, eu, a.baru, a.sumberSalinan, a.ubahUmum);
        }
    }
    std::printf("geometri beda: %d\n", beda);
    return beda ? 1 : 0;
}
