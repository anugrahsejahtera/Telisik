// telisik-kunci — alat PENJUAL untuk menerbitkan serial TELISIK.
// JANGAN ikut dikirim ke pembeli. Kunci privat disimpan di luar folder kode:
//   %USERPROFILE%\TELISIK_RAHASIA\kunci_privat.txt
//
// Perintah:
//   telisik-kunci buat-pasangan          membuat pasangan kunci (sekali saja) dan menulis
//                                        src/lisensi_kunci_publik.h; lalu bangun ulang TELISIK
//   telisik-kunci serial <NOMOR-MESIN> [catatan pembeli]
//                                        menerbitkan serial, mencatatnya di catatan_serial.csv
//   telisik-kunci periksa <NOMOR-MESIN> <SERIAL>
//                                        memeriksa serial dengan kunci publik yang tertanam
//   telisik-kunci mesin                  menampilkan nomor mesin komputer ini
#include "lisensi.h"
#include "lisensi_kunci_publik.h"

extern "C" {
#include "monocypher.h"
}

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QStringList>
#include <QTextStream>

#include <cstdio>
#include <cstring>

namespace {

void tulis(const QString &t) { std::fprintf(stdout, "%s\n", t.toUtf8().constData()); std::fflush(stdout); }
void galat(const QString &t) { std::fprintf(stderr, "GALAT: %s\n", t.toUtf8().constData()); std::fflush(stderr); }

QString folderRahasia()
{
    return QDir::homePath() + QStringLiteral("/TELISIK_RAHASIA");
}

QString berkasPrivat() { return folderRahasia() + QStringLiteral("/kunci_privat.txt"); }
QString berkasCatatan() { return folderRahasia() + QStringLiteral("/catatan_serial.csv"); }

QString berkasHeader()
{
    // telisik-kunci.exe ada di folder build, header ada di folder src
    return QDir::cleanPath(QCoreApplication::applicationDirPath() + QStringLiteral("/../src/lisensi_kunci_publik.h"));
}

bool bacaPrivat(uint8_t rahasia[64])
{
    QFile f(berkasPrivat());
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        galat(QStringLiteral("Kunci privat tidak ditemukan: %1\nJalankan dulu: telisik-kunci buat-pasangan")
                  .arg(QDir::toNativeSeparators(berkasPrivat())));
        return false;
    }
    QByteArray hex;
    while (!f.atEnd()) {
        const QByteArray baris = f.readLine().trimmed();
        if (!baris.isEmpty() && !baris.startsWith('#'))
            hex += baris;
    }
    const QByteArray b = QByteArray::fromHex(hex);
    if (b.size() != 64) {
        galat(QStringLiteral("Isi kunci privat rusak (%1 bita, seharusnya 64).").arg(b.size()));
        return false;
    }
    std::memcpy(rahasia, b.constData(), 64);
    return true;
}

int buatPasangan(bool paksa)
{
    if (QFileInfo::exists(berkasPrivat()) && !paksa) {
        galat(QStringLiteral("Kunci privat sudah ada di %1.\nMembuat kunci baru akan MEMBATALKAN semua serial yang sudah "
                             "diterbitkan. Bila memang disengaja, jalankan: telisik-kunci buat-pasangan --paksa")
                  .arg(QDir::toNativeSeparators(berkasPrivat())));
        return 2;
    }
    QDir().mkpath(folderRahasia());

    uint8_t benih[32], rahasia[64], publik[32];
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(benih), 8);
    crypto_eddsa_key_pair(rahasia, publik, benih);   // benih dihapus oleh Monocypher

    QFile fp(berkasPrivat());
    if (!fp.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        galat(QStringLiteral("Tidak dapat menulis %1").arg(berkasPrivat()));
        return 3;
    }
    QTextStream sp(&fp);
    sp << "# KUNCI PRIVAT TELISIK - RAHASIA. Jangan dibagikan, jangan masuk folder kode.\n"
       << "# Simpan cadangannya di flashdisk. Bila hilang, serial baru tidak dapat diterbitkan\n"
       << "# untuk versi TELISIK yang sudah beredar.\n"
       << "# Dibuat: " << QDateTime::currentDateTime().toString(Qt::ISODate) << "\n"
       << QByteArray(reinterpret_cast<const char *>(rahasia), 64).toHex() << "\n";
    fp.close();
    crypto_wipe(rahasia, sizeof rahasia);

    QFile fh(berkasHeader());
    if (!fh.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        galat(QStringLiteral("Tidak dapat menulis %1").arg(berkasHeader()));
        return 4;
    }
    QTextStream sh(&fh);
    sh << "// Kunci publik TELISIK — dibuat oleh telisik-kunci buat-pasangan pada "
       << QDateTime::currentDateTime().toString(Qt::ISODate) << "\n"
       << "// Aman untuk disertakan di kode sumber (hanya dapat MEMERIKSA serial, bukan membuatnya).\n"
       << "#pragma once\n#include <cstdint>\n\n#define TELISIK_KUNCI_SEMENTARA 0\n"
       << "static const uint8_t TELISIK_KUNCI_PUBLIK[32] = {";
    for (int i = 0; i < 32; ++i)
        sh << (i ? ", " : "") << QStringLiteral("0x%1").arg(publik[i], 2, 16, QLatin1Char('0'));
    sh << "};\n";
    fh.close();

    tulis(QStringLiteral("Pasangan kunci dibuat."));
    tulis(QStringLiteral("  Kunci privat : %1").arg(QDir::toNativeSeparators(berkasPrivat())));
    tulis(QStringLiteral("  Kunci publik : %1").arg(QDir::toNativeSeparators(berkasHeader())));
    tulis(QStringLiteral("Langkah berikut: bangun ulang TELISIK agar kunci publik baru tertanam."));
    return 0;
}

int terbitkan(const QString &nomor, const QString &catatan)
{
    const QString inti = lisensi::intiNomorMesin(nomor);
    if (inti.isEmpty()) {
        galat(QStringLiteral("Nomor mesin tidak sah: \"%1\". Bentuknya TLSK-XXXX-XXXX-XXXX-XXXX.").arg(nomor));
        return 2;
    }
    uint8_t rahasia[64];
    if (!bacaPrivat(rahasia))
        return 3;
    const QByteArray pesan = lisensi::pesanTandaTangan(inti);
    uint8_t tt[64];
    crypto_eddsa_sign(tt, rahasia, reinterpret_cast<const uint8_t *>(pesan.constData()),
                      static_cast<size_t>(pesan.size()));
    uint8_t publik[32];
    std::memcpy(publik, rahasia + 32, 32);
    crypto_wipe(rahasia, sizeof rahasia);

    if (crypto_eddsa_check(tt, publik, reinterpret_cast<const uint8_t *>(pesan.constData()),
                           static_cast<size_t>(pesan.size())) != 0) {
        galat(QStringLiteral("Pemeriksaan tanda tangan gagal (kunci privat rusak?)."));
        return 4;
    }
    const QString serial = lisensi::kodekanSerial(QByteArray(reinterpret_cast<const char *>(tt), 64));
    const QString nomorBaku = QStringLiteral("TLSK-%1-%2-%3-%4")
                                  .arg(inti.mid(0, 4), inti.mid(4, 4), inti.mid(8, 4), inti.mid(12, 4));

    if (lisensi::kunciSementara() || std::memcmp(publik, TELISIK_KUNCI_PUBLIK, 32) != 0)
        std::fprintf(stderr, "PERINGATAN: kunci publik di alat ini berbeda dengan kunci privat. "
                             "Bangun ulang TELISIK sebelum mengirim serial kepada pembeli.\n");

    QFile fc(berkasCatatan());
    const bool baru = !fc.exists();
    if (fc.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream sc(&fc);
        if (baru)
            sc << "tanggal;nomor_mesin;catatan;serial\n";
        QString c = catatan;
        c.replace(QLatin1Char(';'), QLatin1Char(','));
        sc << QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")) << ';' << nomorBaku << ';'
           << c << ';' << serial << '\n';
    }

    tulis(serial);
    return 0;
}

int periksa(const QString &nomor, const QString &serial)
{
    if (lisensi::kunciSementara()) {
        galat(QStringLiteral("Alat ini masih memakai kunci publik sementara. Jalankan buat-pasangan lalu bangun ulang."));
        return 3;
    }
    const bool sah = lisensi::periksaSerial(serial, nomor);
    tulis(sah ? QStringLiteral("SAH") : QStringLiteral("TIDAK SAH"));
    return sah ? 0 : 1;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const QStringList a = app.arguments();
    const QString perintah = a.value(1);

    if (perintah == QLatin1String("buat-pasangan"))
        return buatPasangan(a.contains(QStringLiteral("--paksa")));
    if (perintah == QLatin1String("serial") && a.size() >= 3)
        return terbitkan(a.at(2), a.mid(3).join(QLatin1Char(' ')));
    if (perintah == QLatin1String("periksa") && a.size() >= 4)
        return periksa(a.at(2), a.mid(3).join(QString()));
    if (perintah == QLatin1String("mesin")) {
        tulis(lisensi::nomorMesin());
        return 0;
    }
    tulis(QStringLiteral("telisik-kunci — alat penjual untuk menerbitkan serial TELISIK\n\n"
                         "  telisik-kunci buat-pasangan [--paksa]\n"
                         "  telisik-kunci serial <NOMOR-MESIN> [catatan pembeli]\n"
                         "  telisik-kunci periksa <NOMOR-MESIN> <SERIAL>\n"
                         "  telisik-kunci mesin"));
    return 1;
}
