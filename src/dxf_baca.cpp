#include "dxf_baca.h"

#include <QByteArrayView>
#include <QUtf8StringView>

#include <cstdlib>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

// ---------------------------------------------------------------
// Akses nilai entitas
// ---------------------------------------------------------------

const std::string *EntitasDxf::cari(int k, int ke) const
{
    for (const auto &p : kode)
        if (p.first == k && ke-- == 0)
            return &p.second;
    return nullptr;
}

std::string EntitasDxf::s(int k) const
{
    const std::string *v = cari(k);
    return v ? *v : std::string();
}

double EntitasDxf::d(int k, double bawaan, int ke) const
{
    const std::string *v = cari(k, ke);
    return v ? angkaDxf(*v) : bawaan;
}

int EntitasDxf::i(int k, int bawaan) const
{
    const std::string *v = cari(k);
    return v ? bulatDxf(*v) : bawaan;
}

std::uint32_t EntitasDxf::handle() const
{
    const std::string *v = cari(5);
    return v ? static_cast<std::uint32_t>(std::strtoul(v->c_str(), nullptr, 16)) : 0;
}

double angkaDxf(const std::string &s)
{
    return QByteArrayView(s.data(), static_cast<qsizetype>(s.size())).trimmed().toDouble();
}

int bulatDxf(const std::string &s)
{
    const QByteArrayView v = QByteArrayView(s.data(), static_cast<qsizetype>(s.size())).trimmed();
    bool ok = false;
    const int n = v.toInt(&ok);
    return ok ? n : static_cast<int>(v.toDouble());
}

bool dxfBiner(const QByteArray &isi)
{
    return isi.startsWith("AutoCAD Binary DXF");
}

// ---------------------------------------------------------------
// Pengurai
// ---------------------------------------------------------------

namespace {

std::string besar(std::string s)
{
    for (char &c : s)
        if (c >= 'a' && c <= 'z')
            c = static_cast<char>(c - 'a' + 'A');
    return s;
}

// \U+XXXX (karakter Unicode dalam DXF) menjadi UTF-8
std::string gantiKodeU(const std::string &s)
{
    std::string hasil;
    hasil.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 6 < s.size() && (s[i + 1] == 'U' || s[i + 1] == 'u') && s[i + 2] == '+') {
            char *ujung = nullptr;
            const std::string hex = s.substr(i + 3, 4);
            const unsigned long c = std::strtoul(hex.c_str(), &ujung, 16);
            if (ujung && *ujung == '\0' && hex.size() == 4) {
                hasil += QString(QChar(static_cast<char16_t>(c))).toStdString();
                i += 6;
                continue;
            }
        }
        hasil += s[i];
    }
    return hasil;
}

class Urai {
public:
    explicit Urai(const QByteArray &isi) : isi(isi) {}

    // Pasangan berikutnya; false di akhir berkas atau bila kode bukan angka
    bool berikut(int &kode, std::string &nilai)
    {
        if (adaSimpanan) {
            adaSimpanan = false;
            kode = simpanKode;
            nilai = simpanNilai;
            return true;
        }
        QByteArrayView k, v;
        if (!baris(k))
            return false;
        bool ok = false;
        kode = k.trimmed().toInt(&ok);
        if (!ok) {
            rusak = !k.trimmed().isEmpty();
            return false;
        }
        if (!baris(v)) {
            rusak = true;
            return false;
        }
        nilai = teks(kode, v);
        return true;
    }

    void kembalikan(int kode, const std::string &nilai)
    {
        adaSimpanan = true;
        simpanKode = kode;
        simpanNilai = nilai;
    }

    // Mengumpulkan pasangan sampai kode 0 berikutnya (tidak ikut terambil)
    void kumpulkan(EntitasDxf &e)
    {
        int kode;
        std::string nilai;
        while (berikut(kode, nilai)) {
            if (kode == 0) {
                kembalikan(kode, nilai);
                return;
            }
            e.kode.emplace_back(kode, std::move(nilai));
        }
    }

    void aturVersi(const std::string &v) { utf8 = besar(v) >= "AC1021"; }
    void aturHalamanKode(const std::string &v)
    {
        const std::string b = besar(v);
        const size_t p = b.find("ANSI_");
        halaman = p == std::string::npos ? 1252u : static_cast<unsigned>(std::strtoul(b.c_str() + p + 5, nullptr, 10));
        if (halaman == 0)
            halaman = 1252;
    }

    bool rusak = false;

private:
    bool baris(QByteArrayView &keluar)
    {
        if (pos >= isi.size())
            return false;
        qsizetype akhir = isi.indexOf('\n', pos);
        if (akhir < 0)
            akhir = isi.size();
        qsizetype ujung = akhir;
        if (ujung > pos && isi.at(ujung - 1) == '\r')
            --ujung;
        keluar = QByteArrayView(isi.constData() + pos, ujung - pos);
        pos = akhir + 1;
        return true;
    }

    std::string teks(int kode, QByteArrayView v) const
    {
        // Teks isi (1, 3) dibiarkan apa adanya; nilai lain dirapikan dari spasi
        if (kode != 1 && kode != 3)
            v = v.trimmed();
        bool ascii = true;
        for (char c : v)
            if (static_cast<unsigned char>(c) >= 0x80) {
                ascii = false;
                break;
            }
        std::string s;
        if (ascii || utf8 || (halaman == 0 && QUtf8StringView(v).isValidUtf8())) {
            s.assign(v.data(), static_cast<size_t>(v.size()));
        } else {
#ifdef _WIN32
            const unsigned cp = halaman ? halaman : 1252u;
            const int n = MultiByteToWideChar(cp, 0, v.data(), static_cast<int>(v.size()), nullptr, 0);
            std::wstring w(static_cast<size_t>(n > 0 ? n : 0), L'\0');
            if (n > 0)
                MultiByteToWideChar(cp, 0, v.data(), static_cast<int>(v.size()), w.data(), n);
            s = QString::fromWCharArray(w.data(), static_cast<qsizetype>(w.size())).toStdString();
#else
            s = QString::fromLatin1(v.data(), v.size()).toStdString();
#endif
        }
        if (s.find("\\U+") != std::string::npos || s.find("\\u+") != std::string::npos)
            s = gantiKodeU(s);
        return s;
    }

    const QByteArray &isi;
    qsizetype pos = 0;
    bool utf8 = false;
    unsigned halaman = 0;  // 0 = belum diketahui ($DWGCODEPAGE tidak ada)
    bool adaSimpanan = false;
    int simpanKode = 0;
    std::string simpanNilai;
};

} // namespace

bool bacaDxf(const QByteArray &isi, PenerimaDxf &penerima, QString *pesan)
{
    if (dxfBiner(isi)) {
        if (pesan)
            *pesan = QStringLiteral("DXF biner perlu dikonversi lebih dulu.");
        return false;
    }
    Urai u(isi);
    int kode;
    std::string nilai;
    std::string seksi;
    bool adaSeksi = false;

    // Entitas induk yang masih menunggu VERTEX/ATTRIB miliknya
    EntitasDxf tertunda;
    bool adaTertunda = false;
    auto setor = [&] {
        if (adaTertunda) {
            penerima.entitas(tertunda);
            tertunda = EntitasDxf();
            adaTertunda = false;
        }
    };

    while (u.berikut(kode, nilai)) {
        if (kode != 0)
            continue;              // pasangan di luar entitas dilewati
        const std::string jenis = besar(nilai);
        if (jenis == "EOF")
            break;
        if (jenis == "SECTION") {
            setor();
            seksi.clear();
            if (u.berikut(kode, nilai)) {
                if (kode == 2)
                    seksi = besar(nilai);
                else
                    u.kembalikan(kode, nilai);
            }
            adaSeksi = true;
            if (seksi == "HEADER") {
                // Variabel header: kode 9 nama, pasangan sesudahnya nilainya
                EntitasDxf var;
                auto setorVar = [&] {
                    if (var.jenis.empty())
                        return;
                    if (var.jenis == "$ACADVER")
                        u.aturVersi(var.s(1));
                    else if (var.jenis == "$DWGCODEPAGE")
                        u.aturHalamanKode(var.s(3));
                    penerima.variabel(var.jenis, var);
                    var = EntitasDxf();
                };
                while (u.berikut(kode, nilai)) {
                    if (kode == 0) {
                        u.kembalikan(kode, nilai);
                        break;
                    }
                    if (kode == 9) {
                        setorVar();
                        var.jenis = besar(nilai);
                    } else {
                        var.kode.emplace_back(kode, nilai);
                    }
                }
                setorVar();
            }
            continue;
        }
        if (jenis == "ENDSEC") {
            setor();
            seksi.clear();
            continue;
        }

        EntitasDxf e;
        e.jenis = jenis;
        u.kumpulkan(e);

        if (seksi == "TABLES") {
            if (jenis == "LAYER")
                penerima.lapisan(e);
        } else if (seksi == "BLOCKS" || seksi == "ENTITIES") {
            if (jenis == "BLOCK") {
                setor();
                penerima.awalBlok(e);
            } else if (jenis == "ENDBLK") {
                setor();
                penerima.akhirBlok();
            } else if (jenis == "VERTEX" || jenis == "ATTRIB") {
                if (adaTertunda)
                    tertunda.anak.push_back(std::move(e));
            } else if (jenis == "SEQEND") {
                setor();
            } else {
                setor();
                tertunda = std::move(e);
                adaTertunda = true;
            }
        }
    }
    setor();

    if (!adaSeksi) {
        if (pesan)
            *pesan = QStringLiteral("Berkas bukan DXF.");
        return false;
    }
    if (u.rusak) {
        if (pesan)
            *pesan = QStringLiteral("Berkas DXF rusak di tengah.");
        return false;
    }
    return true;
}
