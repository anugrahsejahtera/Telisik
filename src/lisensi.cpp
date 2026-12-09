// TELISIK — lisensi berbasis nomor mesin
#include "lisensi.h"
#include "lisensi_kunci_publik.h"

extern "C" {
#include "monocypher.h"
}

#include <QCryptographicHash>
#include <QSettings>
#include <QSysInfo>

namespace lisensi {

namespace {

const char ABJAD[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";   // Crockford Base32

QSettings &pengaturan()
{
    // Ditulis eksplisit agar aplikasi, server MCP, dan alat lain membaca tempat yang sama
    static QSettings s(QSettings::NativeFormat, QSettings::UserScope,
                       QStringLiteral("Firdaus Dabamona"), QStringLiteral("TELISIK"));
    return s;
}

int nilaiHuruf(QChar c)
{
    c = c.toUpper();
    if (c == QLatin1Char('O'))
        c = QLatin1Char('0');
    if (c == QLatin1Char('I') || c == QLatin1Char('L'))
        c = QLatin1Char('1');
    for (int i = 0; i < 32; ++i)
        if (c == QLatin1Char(ABJAD[i]))
            return i;
    return -1;
}

} // namespace

QString nomorMesin()
{
    static QString hasil;
    if (!hasil.isEmpty())
        return hasil;
    // Di Windows: MachineGuid (HKLM\SOFTWARE\Microsoft\Cryptography). Berubah bila Windows diinstal ulang.
    QByteArray id = QSysInfo::machineUniqueId();
    if (id.isEmpty())
        id = QSysInfo::machineHostName().toUtf8() + QByteArrayLiteral("|cadangan");
    const QByteArray h = QCryptographicHash::hash(QByteArrayLiteral("TELISIK-MESIN-v1|") + id,
                                                  QCryptographicHash::Sha256);
    const QString hex = QString::fromLatin1(h.left(8).toHex()).toUpper();
    hasil = QStringLiteral("TLSK-%1-%2-%3-%4")
                .arg(hex.mid(0, 4), hex.mid(4, 4), hex.mid(8, 4), hex.mid(12, 4));
    return hasil;
}

QString intiNomorMesin(const QString &nomor)
{
    QString s = nomor.toUpper();
    s.remove(QLatin1Char(' '));
    s.remove(QLatin1Char('\t'));
    s.remove(QLatin1Char('\r'));
    s.remove(QLatin1Char('\n'));
    if (s.startsWith(QStringLiteral("TLSK")))
        s = s.mid(4);
    s.remove(QLatin1Char('-'));
    if (s.size() != 16)
        return {};
    for (QChar c : s)
        if (!c.isDigit() && !(c >= QLatin1Char('A') && c <= QLatin1Char('F')))
            return {};
    return s;
}

QByteArray pesanTandaTangan(const QString &intiNomor)
{
    return QByteArrayLiteral("TELISIK|L1|SEUMUR-HIDUP|") + intiNomor.toLatin1();
}

QString kodekanSerial(const QByteArray &tt)
{
    QString keluar;
    quint32 penampung = 0;
    int bit = 0;
    for (unsigned char b : tt) {
        penampung = (penampung << 8) | b;
        bit += 8;
        while (bit >= 5) {
            keluar += QLatin1Char(ABJAD[(penampung >> (bit - 5)) & 31]);
            bit -= 5;
        }
    }
    if (bit > 0)
        keluar += QLatin1Char(ABJAD[(penampung << (5 - bit)) & 31]);
    QString berkelompok = QStringLiteral("T1");
    for (int i = 0; i < keluar.size(); i += 8)
        berkelompok += QLatin1Char('-') + keluar.mid(i, 8);
    return berkelompok;
}

QByteArray dekodekanSerial(const QString &serial)
{
    QString s = serial.trimmed().toUpper();
    if (!s.startsWith(QStringLiteral("T1")))
        return {};
    s = s.mid(2);
    QByteArray keluar;
    quint32 penampung = 0;
    int bit = 0;
    for (QChar c : s) {
        if (c == QLatin1Char('-') || c.isSpace())
            continue;
        const int v = nilaiHuruf(c);
        if (v < 0)
            return {};
        penampung = (penampung << 5) | static_cast<quint32>(v);
        bit += 5;
        if (bit >= 8) {
            keluar.append(static_cast<char>((penampung >> (bit - 8)) & 0xFF));
            bit -= 8;
        }
    }
    if (keluar.size() != 64)
        return {};
    return keluar;
}

bool periksaSerial(const QString &serial, const QString &nomor)
{
    const QString inti = intiNomorMesin(nomor);
    const QByteArray tt = dekodekanSerial(serial);
    if (inti.isEmpty() || tt.size() != 64 || kunciSementara())
        return false;
    const QByteArray pesan = pesanTandaTangan(inti);
    return crypto_eddsa_check(reinterpret_cast<const uint8_t *>(tt.constData()), TELISIK_KUNCI_PUBLIK,
                              reinterpret_cast<const uint8_t *>(pesan.constData()),
                              static_cast<size_t>(pesan.size())) == 0;
}

QString serialTersimpan()
{
    return pengaturan().value(QStringLiteral("lisensi/serial")).toString();
}

bool simpanSerial(const QString &serial)
{
    if (!periksaSerial(serial, nomorMesin()))
        return false;
    const QByteArray tt = dekodekanSerial(serial);
    pengaturan().setValue(QStringLiteral("lisensi/serial"), kodekanSerial(tt));   // simpan dalam bentuk baku
    pengaturan().sync();
    return true;
}

void hapusSerial()
{
    pengaturan().remove(QStringLiteral("lisensi/serial"));
    pengaturan().sync();
}

bool aktif()
{
    const QString s = serialTersimpan();
    return !s.isEmpty() && periksaSerial(s, nomorMesin());
}

bool kunciSementara()
{
    return TELISIK_KUNCI_SEMENTARA != 0;
}

QString pesanTerkunci(const QString &fitur)
{
    return QStringLiteral("%1 hanya tersedia di TELISIK berlisensi. Versi gratis dapat membuka dan mengukur gambar. "
                          "Untuk mengaktifkan: buka tab Bantuan > Aktivasi, salin Nomor Mesin (%2), kirimkan "
                          "kepada penjual, lalu masukkan serial yang Anda terima.")
        .arg(fitur, nomorMesin());
}

} // namespace lisensi
