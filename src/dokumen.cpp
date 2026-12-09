#include "dokumen.h"
#include "pembaca_dxf.h"
#include "penyimpan_dxf.h"

#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <cctype>
#include <cmath>
#include <exception>

std::string hurufBesar(const std::string &s)
{
    std::string h(s);
    for (char &c : h)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return h;
}

QString namaSatuan(int kode)
{
    switch (kode) {
    case 1:  return QStringLiteral("inci");
    case 2:  return QStringLiteral("kaki");
    case 4:  return QStringLiteral("mm");
    case 5:  return QStringLiteral("cm");
    case 6:  return QStringLiteral("m");
    case 7:  return QStringLiteral("km");
    case 14: return QStringLiteral("dm");
    default: return QStringLiteral("tanpa satuan");
    }
}

double faktorSatuanMeter(int kode)
{
    switch (kode) {
    case 1:  return 0.0254;
    case 2:  return 0.3048;
    case 4:  return 0.001;
    case 5:  return 0.01;
    case 6:  return 1.0;
    case 7:  return 1000.0;
    case 14: return 0.1;
    default: return 0.0;
    }
}

const Lapisan *Dokumen::cariLapisan(const std::string &nama) const
{
    auto it = lapisan.find(hurufBesar(nama));
    return it != lapisan.end() ? &it->second : nullptr;
}

const Blok *Dokumen::cariBlok(const Primitif &sisipan) const
{
    if (sisipan.handleBlok != 0) {
        auto ih = blokPerHandle.find(sisipan.handleBlok);
        if (ih != blokPerHandle.end()) {
            auto ib = blok.find(ih->second);
            if (ib != blok.end())
                return &ib->second;
        }
    }
    auto it = blok.find(sisipan.namaBlok);
    return it != blok.end() ? &it->second : nullptr;
}

QTransform Primitif::transformasiLarik(int kolom, int baris) const
{
    QTransform t = transformasi;
    if (kolom != 0 || baris != 0) {
        // Jarak larik diukur pada sistem sumbu sisipan yang telah diputar
        const double ox = kolom * jarakKolom;
        const double oy = baris * jarakBaris;
        const double c = std::cos(sudut);
        const double s = std::sin(sudut);
        t = t * QTransform::fromTranslate(ox * c - oy * s, ox * s + oy * c);
    }
    if (cerminOcs)
        t = t * QTransform(-1, 0, 0, 1, 0, 0);
    return t;
}

namespace {

// Tanda tangan berkas: DWG diawali "AC10" (mis. AC1032), DXF berupa teks
bool tampakSebagaiDwg(const QString &jalur)
{
    QFile f(jalur);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray awal = f.read(6);
    return awal.startsWith("AC10") || awal.startsWith("AC1.") || awal.startsWith("AC2.");
}

QString namaVersiDwg(const QString &jalur)
{
    QFile f(jalur);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const QByteArray v = f.read(6);
    if (v == "AC1009") return QStringLiteral("R12");
    if (v == "AC1012") return QStringLiteral("R13");
    if (v == "AC1014") return QStringLiteral("R14");
    if (v == "AC1015") return QStringLiteral("2000");
    if (v == "AC1018") return QStringLiteral("2004");
    if (v == "AC1021") return QStringLiteral("2007");
    if (v == "AC1024") return QStringLiteral("2010");
    if (v == "AC1027") return QStringLiteral("2013");
    if (v == "AC1032") return QStringLiteral("2018");
    return QString::fromLatin1(v);
}

} // namespace

HasilMuat muatBerkas(const QString &jalur)
{
    HasilMuat hasil;
    QFileInfo info(jalur);
    if (!info.exists() || !info.isFile()) {
        hasil.pesan = QStringLiteral("Berkas tidak ditemukan:\n%1").arg(jalur);
        return hasil;
    }

    auto dok = std::make_shared<Dokumen>();
    dok->jalurBerkas = info.absoluteFilePath();
    const bool dwg = tampakSebagaiDwg(jalur);
    dok->jenisBerkas = dwg ? QStringLiteral("DWG") : QStringLiteral("DXF");

    // DWG dan DXF biner diubah dulu ke DXF ASCII oleh telisik-dwg.exe (program terpisah)
    QByteArray isi;
    {
        QFile f(info.absoluteFilePath());
        if (!f.open(QIODevice::ReadOnly)) {
            hasil.pesan = QStringLiteral("Berkas tidak dapat dibuka:\n%1").arg(jalur);
            return hasil;
        }
        isi = f.readAll();
    }
    if (dwg || dxfBiner(isi)) {
        QTemporaryDir sementara;
        const QString jalurDxf = sementara.filePath(QStringLiteral("konversi.dxf"));
        QString pesan;
        QFile f(jalurDxf);
        if (!sementara.isValid() || !konversiDwgKeDxf(info.absoluteFilePath(), jalurDxf, &pesan)
            || !f.open(QIODevice::ReadOnly)) {
            if (dwg)
                hasil.pesan = QStringLiteral("Berkas DWG versi %1 tidak dapat dibaca.\n%2")
                                  .arg(namaVersiDwg(jalur), pesan);
            else
                hasil.pesan = QStringLiteral("Berkas DXF biner tidak dapat dibaca.\n%1").arg(pesan);
            return hasil;
        }
        // Catatan konversi (bagian yang tidak ikut ke DXF) baru relevan saat menyimpan
        isi = f.readAll();
    }

    PembacaDxf pembaca(*dok);
    QString pesanUrai;
    const bool ok = bacaDxf(isi, pembaca, &pesanUrai);
    isi.clear();

    const bool adaIsi = !dok->ruangModel.empty() || !dok->ruangKertas.empty();
    if (!ok && !adaIsi) {
        hasil.pesan = QStringLiteral("Berkas %1 tidak dapat dibaca atau rusak. %2")
                          .arg(dwg ? QStringLiteral("DWG") : QStringLiteral("DXF"), pesanUrai);
        return hasil;
    }

    if (!ok)
        hasil.pesan = QStringLiteral("Sebagian isi berkas tidak terbaca; "
                                     "yang tampil adalah bagian yang berhasil dibaca.");
    if (dwg)
        dok->jenisBerkas = QStringLiteral("DWG %1").arg(namaVersiDwg(jalur));

    hasil.berhasil = true;
    hasil.dokumen = dok;
    return hasil;
}
