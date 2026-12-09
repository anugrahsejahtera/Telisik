#include "penyimpan_dxf.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "dx_data.h"
#include "dx_iface.h"

namespace {

struct Pasangan {
    int kode = -1;
    int barisKode = 0;   // indeks baris kode
    int barisNilai = 0;  // indeks baris nilai
};

struct BlokEntitas {
    int awal = 0;        // indeks pasangan pertama (kode 0 jenis)
    int akhir = 0;       // indeks pasangan sesudah blok (eksklusif)
    std::string jenis;
    std::uint32_t handle = 0;
    std::string lapisan;
    bool punyaTitik = false;
    QPointF titik;
    long urutan = 0;
};

QByteArray bersih(const QByteArray &b)
{
    return b.trimmed();
}

std::string besar(const QByteArray &b)
{
    std::string s = bersih(b).toStdString();
    for (char &c : s)
        if (c >= 'a' && c <= 'z')
            c = static_cast<char>(c - 'a' + 'A');
    return s;
}

bool asciiSaja(const std::string &t)
{
    for (unsigned char c : t)
        if (c >= 0x80)
            return false;
    return true;
}

QByteArray angkaDxf(double v)
{
    if (std::fabs(v) < 1e-12)
        v = 0.0;
    QByteArray s = QByteArray::number(v, 'f', 10);
    if (s.contains('.')) {
        while (s.endsWith('0'))
            s.chop(1);
        if (s.endsWith('.'))
            s.chop(1);
    }
    if (s == "-0")
        s = "0";
    return s;
}

bool samaKira(double a, double b)
{
    return std::fabs(a - b) <= 1e-6 * std::max(1.0, std::max(std::fabs(a), std::fabs(b))) + 1e-7;
}

// Kode X titik yang ikut digeser untuk tiap jenis (Y = X + 10)
bool kodeTitikGeser(const std::string &jenis, const std::string &sub, int kode)
{
    if (kode < 10 || kode > 18)
        return false;
    if (sub == "VERTEX")
        return kode == 10;
    if (sub == "ATTRIB")
        return kode == 10 || kode == 11;
    if (jenis == "POLYLINE")
        return false;                 // titik 10 POLYLINE = titik elevasi semu
    if (jenis == "MTEXT" || jenis == "ELLIPSE" || jenis == "RAY" || jenis == "XLINE")
        return kode == 10;            // 11 adalah vektor arah
    if (jenis == "SPLINE")
        return kode == 10 || kode == 11;   // 12/13 vektor singgung
    return true;
}

class Tambal {
public:
    explicit Tambal(const QByteArray &isi)
    {
        crlf = isi.contains("\r\n");
        baris = isi.split('\n');
        if (!baris.isEmpty() && baris.back().isEmpty())
            baris.removeLast(), akhiranBarisBaru = true;
        for (int i = 0; i + 1 < baris.size(); i += 2) {
            bool ok = false;
            const int kode = bersih(baris[i]).toInt(&ok);
            if (!ok) {
                rusak = true;
                break;
            }
            pasangan.push_back({kode, i, i + 1});
        }
    }

    QByteArray nilai(int p) const { return bersih(baris[pasangan[static_cast<size_t>(p)].barisNilai]); }
    double angka(int p) const { return nilai(p).toDouble(); }

    void aturNilai(int p, const QByteArray &v)
    {
        QByteArray &b = baris[pasangan[static_cast<size_t>(p)].barisNilai];
        const bool cr = b.endsWith('\r');
        b = v;
        if (cr)
            b.append('\r');
    }

    // Menulis angka; teks asli dipertahankan bila nilainya tidak berubah
    void aturAngka(int p, double v)
    {
        if (std::fabs(angka(p) - v) <= 1e-9 * std::max(1.0, std::fabs(v)))
            return;
        aturNilai(p, angkaDxf(v));
    }

    bool cariEntitas()
    {
        if (rusak)
            return false;
        int mulai = -1;
        for (size_t p = 0; p + 1 < pasangan.size(); ++p) {
            if (pasangan[p].kode == 0 && besar(nilai(static_cast<int>(p))) == "SECTION"
                && pasangan[p + 1].kode == 2 && besar(nilai(static_cast<int>(p + 1))) == "ENTITIES") {
                mulai = static_cast<int>(p + 2);
                break;
            }
        }
        if (mulai < 0)
            return false;
        long urutan = 0;
        BlokEntitas *kini = nullptr;
        bool dalamSub = false;
        for (int p = mulai; p < static_cast<int>(pasangan.size()); ++p) {
            const int kode = pasangan[static_cast<size_t>(p)].kode;
            if (kode == 0) {
                const std::string j = besar(nilai(p));
                if (j == "ENDSEC") {
                    if (kini)
                        kini->akhir = p;
                    akhirSeksi = p;
                    return true;
                }
                if (j == "VERTEX" || j == "SEQEND" || j == "ATTRIB") {
                    dalamSub = true;
                    continue;
                }
                if (kini)
                    kini->akhir = p;
                blok.emplace_back();
                kini = &blok.back();
                kini->awal = p;
                kini->jenis = j;
                kini->urutan = urutan++;
                dalamSub = false;
                continue;
            }
            if (!kini || dalamSub)
                continue;
            if (kode == 5 && kini->handle == 0)
                kini->handle = static_cast<std::uint32_t>(nilai(p).toULong(nullptr, 16));
            else if (kode == 8 && kini->lapisan.empty())
                kini->lapisan = besar(nilai(p));
            else if (kode == 10 && !kini->punyaTitik && p + 1 < static_cast<int>(pasangan.size())
                     && pasangan[static_cast<size_t>(p + 1)].kode == 20) {
                kini->punyaTitik = true;
                kini->titik = QPointF(angka(p), angka(p + 1));
            }
        }
        return false;
    }

    bool cocokTanda(const BlokEntitas &b, const SuntinganEntitas &s) const
    {
        if (b.jenis != s.jenis)
            return false;
        // Nama lapisan berkas memakai halaman kode berkas; hanya dibandingkan bila ASCII
        if (!s.lapisan.empty() && !b.lapisan.empty() && asciiSaja(s.lapisan) && asciiSaja(b.lapisan)
            && b.lapisan != s.lapisan)
            return false;
        if (s.punyaTitikAsli && b.punyaTitik)
            return samaKira(b.titik.x(), s.titikAsli.x()) && samaKira(b.titik.y(), s.titikAsli.y());
        return s.punyaTitikAsli == b.punyaTitik;
    }

    int cocokkan(const SuntinganEntitas &s, bool pakaiHandle, bool abaikanTerpakai = false)
    {
        if (pakaiHandle && s.handle != 0) {
            for (size_t i = 0; i < blok.size(); ++i)
                if (blok[i].handle == s.handle && (abaikanTerpakai || !terpakai.count(i)))
                    return blok[i].jenis == s.jenis ? static_cast<int>(i) : -1;
        }
        int terbaik = -1;
        long jarak = 0;
        for (size_t i = 0; i < blok.size(); ++i) {
            if ((!abaikanTerpakai && terpakai.count(i)) || !cocokTanda(blok[i], s))
                continue;
            const long d = std::labs(blok[i].urutan - s.urutan);
            if (terbaik < 0 || d < jarak) {
                terbaik = static_cast<int>(i);
                jarak = d;
            }
        }
        return terbaik;
    }

    void terapkan(const BlokEntitas &b, const SuntinganEntitas &s)
    {
        if (s.hapus) {
            for (int p = b.awal; p < b.akhir; ++p) {
                hapusBaris.insert(pasangan[static_cast<size_t>(p)].barisKode);
                hapusBaris.insert(pasangan[static_cast<size_t>(p)].barisNilai);
            }
            return;
        }
        if (s.pakaiTransformasi) {
            terapkanTransformasi(b, s.transformasi);
            return;
        }
        if (s.tulisTonjolan && b.jenis == "LWPOLYLINE")
            tulisTonjolanLw(b, s.tonjolan);
        if (s.tulisSudut && b.jenis == "ARC") {
            for (int p = b.awal + 1; p < b.akhir; ++p) {
                const int kode = pasangan[static_cast<size_t>(p)].kode;
                if (kode == 0)
                    break;
                if (kode == 50)
                    aturAngka(p, s.sudutAwal);
                else if (kode == 51)
                    aturAngka(p, s.sudutAkhir);
            }
        }
        std::string sub;
        int indeksSimpul = 0;
        bool sudahJari = false;
        for (int p = b.awal + 1; p < b.akhir; ++p) {
            const int kode = pasangan[static_cast<size_t>(p)].kode;
            if (kode == 0) {
                sub = besar(nilai(p));
                continue;
            }
            const bool adaY = p + 1 < b.akhir && pasangan[static_cast<size_t>(p + 1)].kode == kode + 10;
            if (sub.empty() && s.tulisJari && kode == 40 && !sudahJari) {
                aturAngka(p, s.jari);
                sudahJari = true;
                continue;
            }
            if (kode < 10 || kode > 18 || !adaY)
                continue;
            // Simpul/pusat mutlak
            if (sub.empty() && s.tulisSimpul) {
                if (b.jenis == "LINE" && (kode == 10 || kode == 11)) {
                    const size_t k = kode == 10 ? 0 : 1;
                    if (k < s.simpul.size()) {
                        aturAngka(p, s.simpul[k].x());
                        aturAngka(p + 1, s.simpul[k].y());
                    }
                    ++p;
                    continue;
                }
                if (b.jenis == "LWPOLYLINE" && kode == 10) {
                    if (static_cast<size_t>(indeksSimpul) < s.simpul.size()) {
                        aturAngka(p, s.simpul[static_cast<size_t>(indeksSimpul)].x());
                        aturAngka(p + 1, s.simpul[static_cast<size_t>(indeksSimpul)].y());
                    }
                    ++indeksSimpul;
                    ++p;
                    continue;
                }
            }
            if (sub.empty() && s.tulisPusat && kode == 10) {
                aturAngka(p, s.pusat.x());
                aturAngka(p + 1, s.pusat.y());
                ++p;
                continue;
            }
            if ((s.geser.x() != 0.0 || s.geser.y() != 0.0) && kodeTitikGeser(b.jenis, sub, kode)) {
                aturAngka(p, angka(p) + s.geser.x());
                aturAngka(p + 1, angka(p + 1) + s.geser.y());
                ++p;
            }
        }
    }

    QByteArray hasil() const
    {
        QByteArray out;
        out.reserve(static_cast<int>(baris.size()) * 12);
        const QByteArray akhirBaris = crlf ? QByteArrayLiteral("\r\n") : QByteArrayLiteral("\n");
        for (int i = 0; i < baris.size(); ++i) {
            auto sb = sebelumBaris.find(i);
            if (sb != sebelumBaris.end())
                for (const QByteArray &l : sb->second)
                    out.append(l).append(akhirBaris);
            if (!hapusBaris.count(i)) {
                out.append(baris[i]);
                out.append('\n');
            }
            auto sa = setelahBaris.find(i);
            if (sa != setelahBaris.end())
                for (const QByteArray &l : sa->second)
                    out.append(l).append(akhirBaris);
        }
        if (!akhiranBarisBaru && out.endsWith('\n'))
            out.chop(1);
        return out;
    }

    QList<QByteArray> baris;
    std::vector<Pasangan> pasangan;
    std::vector<BlokEntitas> blok;
    std::set<size_t> terpakai;
    std::set<int> hapusBaris;
    int akhirSeksi = -1;
    bool rusak = false;
    bool akhiranBarisBaru = false;
    bool crlf = false;
    std::map<int, QList<QByteArray>> sebelumBaris;   // baris tambahan sebelum baris ke-i
    std::map<int, QList<QByteArray>> setelahBaris;   // baris tambahan sesudah baris ke-i

    // Kepala berkas dan penomoran handle untuk entitas baru
    QByteArray versi;                 // $ACADVER
    int pasanganHandseed = -1;        // pasangan nilai $HANDSEED
    quint64 handleBerikut = 1;
    bool adaHandle = false;
    QByteArray pemilik;               // handle BLOCK_RECORD *Model_Space

    bool r12() const { return versi.isEmpty() || versi <= QByteArrayLiteral("AC1009"); }

    void bacaKepala()
    {
        quint64 maks = 0;
        for (size_t p = 0; p + 1 < pasangan.size(); ++p) {
            const int kode = pasangan[p].kode;
            if (kode == 9) {
                const QByteArray v = nilai(static_cast<int>(p));
                if (v == "$ACADVER" && pasangan[p + 1].kode == 1)
                    versi = besar(nilai(static_cast<int>(p + 1))).c_str();
                else if (v == "$HANDSEED" && pasangan[p + 1].kode == 5)
                    pasanganHandseed = static_cast<int>(p + 1);
            } else if (kode == 5 || kode == 105) {
                bool ok = false;
                const quint64 h = nilai(static_cast<int>(p)).toULongLong(&ok, 16);
                if (ok)
                    maks = std::max(maks, h);
            } else if (kode == 0 && besar(nilai(static_cast<int>(p))) == "BLOCK_RECORD" && pemilik.isEmpty()) {
                QByteArray h, nama;
                for (size_t q = p + 1; q < pasangan.size() && pasangan[q].kode != 0; ++q) {
                    if (pasangan[q].kode == 5)
                        h = nilai(static_cast<int>(q));
                    else if (pasangan[q].kode == 2)
                        nama = nilai(static_cast<int>(q)).toUpper();
                }
                if (nama == "*MODEL_SPACE")
                    pemilik = h;
            }
        }
        quint64 benih = 0;
        if (pasanganHandseed >= 0)
            benih = nilai(pasanganHandseed).toULongLong(nullptr, 16);
        handleBerikut = std::max<quint64>({benih, maks + 1, 1});
        adaHandle = pasanganHandseed >= 0 || !r12();
        if (pemilik.isEmpty() && !r12()) {
            // Cadangan: pemilik entitas ruang model pertama
            for (const BlokEntitas &b : blok) {
                bool kertas = false;
                QByteArray h;
                for (int p = b.awal + 1; p < b.akhir && pasangan[static_cast<size_t>(p)].kode != 0; ++p) {
                    const int kode = pasangan[static_cast<size_t>(p)].kode;
                    if (kode == 67 && nilai(p).toInt() == 1)
                        kertas = true;
                    else if (kode == 330 && h.isEmpty())
                        h = nilai(p);
                }
                if (!kertas && !h.isEmpty()) {
                    pemilik = h;
                    break;
                }
            }
        }
    }

    QByteArray handleBaru() { return QByteArray::number(handleBerikut++, 16).toUpper(); }

    void perbaruiHandseed()
    {
        if (pasanganHandseed >= 0)
            aturNilai(pasanganHandseed, QByteArray::number(handleBerikut, 16).toUpper());
    }

    // Teks DXF: karakter non-ASCII ditulis \U+XXXX (sah untuk semua versi DXF)
    static QByteArray teksDxf(const QString &t)
    {
        QByteArray out;
        for (const QChar c : t) {
            const ushort u = c.unicode();
            if (u >= 0x20 && u < 0x7F)
                out.append(static_cast<char>(u));
            else if (u >= 0x80)
                out.append(QStringLiteral("\\U+%1").arg(u, 4, 16, QLatin1Char('0')).toUpper().toLatin1());
        }
        return out;
    }

    QByteArray namaLapisan(const std::string &nama) const
    {
        const QString q = QString::fromStdString(nama);
        if (asciiSaja(nama))
            return QByteArray::fromStdString(nama);
        if (versi >= QByteArrayLiteral("AC1021"))
            return q.toUtf8();                 // DXF 2007+ berkodekan UTF-8
        return teksDxf(q);
    }

    void tambahSebelumAkhirEntitas(const QList<QByteArray> &l)
    {
        const int barisAkhir = pasangan[static_cast<size_t>(akhirSeksi)].barisKode;
        sebelumBaris[barisAkhir].append(l);
    }

    // --- Entitas baru dari data -------------------------------------
    bool tulisBaru(const SuntinganEntitas &s)
    {
        QList<QByteArray> l;
        auto kv = [&](int kode, const QByteArray &v) {
            l << QByteArray::number(kode).rightJustified(3, ' ') << v;
        };
        auto kvA = [&](int kode, double v) { kv(kode, angkaDxf(v)); };
        const QByteArray lapisan = namaLapisan(s.lapisanAsli.empty() ? std::string("0") : s.lapisanAsli);
        auto kepala = [&](const char *jenis, const char *subkelas) {
            kv(0, jenis);
            if (adaHandle)
                kv(5, handleBaru());
            if (!r12()) {
                if (!pemilik.isEmpty())
                    kv(330, pemilik);
                kv(100, "AcDbEntity");
            }
            kv(8, lapisan);
            if (!r12() && subkelas)
                kv(100, subkelas);
        };
        if (s.jenis == "LINE" && s.simpul.size() >= 2) {
            kepala("LINE", "AcDbLine");
            kvA(10, s.simpul[0].x()); kvA(20, s.simpul[0].y()); kvA(30, 0);
            kvA(11, s.simpul[1].x()); kvA(21, s.simpul[1].y()); kvA(31, 0);
        } else if (s.jenis == "LWPOLYLINE" && s.simpul.size() >= 2) {
            if (r12()) {
                kepala("POLYLINE", nullptr);
                kv(66, "1");
                kvA(10, 0); kvA(20, 0); kvA(30, 0);
                kv(70, s.tertutup ? "1" : "0");
                for (size_t i = 0; i < s.simpul.size(); ++i) {
                    kv(0, "VERTEX");
                    if (adaHandle)
                        kv(5, handleBaru());
                    kv(8, lapisan);
                    kvA(10, s.simpul[i].x()); kvA(20, s.simpul[i].y()); kvA(30, 0);
                    const double b = i < s.tonjolan.size() ? s.tonjolan[i] : 0.0;
                    if (std::fabs(b) > 1e-12)
                        kvA(42, b);
                }
                kv(0, "SEQEND");
                if (adaHandle)
                    kv(5, handleBaru());
                kv(8, lapisan);
            } else {
                kepala("LWPOLYLINE", "AcDbPolyline");
                kv(90, QByteArray::number(static_cast<qulonglong>(s.simpul.size())));
                kv(70, s.tertutup ? "1" : "0");
                kvA(43, 0);
                for (size_t i = 0; i < s.simpul.size(); ++i) {
                    kvA(10, s.simpul[i].x()); kvA(20, s.simpul[i].y());
                    const double b = i < s.tonjolan.size() ? s.tonjolan[i] : 0.0;
                    if (std::fabs(b) > 1e-12)
                        kvA(42, b);
                }
            }
        } else if (s.jenis == "CIRCLE") {
            kepala("CIRCLE", "AcDbCircle");
            kvA(10, s.pusat.x()); kvA(20, s.pusat.y()); kvA(30, 0);
            kvA(40, s.jari);
        } else if (s.jenis == "ARC") {
            kepala("ARC", "AcDbCircle");
            kvA(10, s.pusat.x()); kvA(20, s.pusat.y()); kvA(30, 0);
            kvA(40, s.jari);
            if (!r12())
                kv(100, "AcDbArc");
            kvA(50, normalDerajat(s.sudutAwal));
            kvA(51, normalDerajat(s.sudutAkhir));
        } else if (s.jenis == "TEXT" && !s.teks.isEmpty()) {
            kepala("TEXT", "AcDbText");
            kvA(10, s.titik.x()); kvA(20, s.titik.y()); kvA(30, 0);
            kvA(40, s.tinggi);
            kv(1, teksDxf(s.teks));
            if (std::fabs(s.sudutTeks) > 1e-9)
                kvA(50, normalDerajat(s.sudutTeks));
            if (!r12())
                kv(100, "AcDbText");
        } else {
            return false;
        }
        tambahSebelumAkhirEntitas(l);
        return true;
    }

    static double normalDerajat(double a)
    {
        while (a < 0)
            a += 360.0;
        while (a >= 360.0)
            a -= 360.0;
        return a;
    }

    // --- Salinan mentah entitas berkas ------------------------------
    bool tulisSalinan(const BlokEntitas &b, const SuntinganEntitas &s, QList<QByteArray> *keluarBaris)
    {
        struct P { int kode; QByteArray nilai; };
        std::vector<P> ps;
        for (int p = b.awal; p < b.akhir; ++p)
            ps.push_back({pasangan[static_cast<size_t>(p)].kode, nilai(p)});
        std::vector<P> keluar;
        std::map<QByteArray, QByteArray> petaHandle;
        bool dalamSub = false;
        bool hatch = b.jenis == "HATCH";
        bool sudah71 = false;
        int lewati330 = 0;
        for (size_t i = 0; i < ps.size(); ++i) {
            P q = ps[i];
            if (q.kode == 102 && q.nilai.startsWith('{')) {
                // Buang reaktor & kamus tambahan: milik entitas asal
                while (i < ps.size() && !(ps[i].kode == 102 && ps[i].nilai.startsWith('}')))
                    ++i;
                continue;
            }
            if (q.kode == 360 && !dalamSub)
                continue;
            if (q.kode == 0 && i > 0)
                dalamSub = true;
            if (q.kode == 5) {
                if (!adaHandle)
                    continue;
                const QByteArray h = handleBaru();
                petaHandle[q.nilai.toUpper()] = h;
                q.nilai = h;
            } else if (q.kode == 330) {
                if (lewati330 > 0) {
                    --lewati330;
                    continue;
                }
                if (dalamSub) {
                    auto it = petaHandle.find(q.nilai.toUpper());
                    if (it != petaHandle.end())
                        q.nilai = it->second;
                }
            } else if (hatch && !dalamSub && q.kode == 71 && !sudah71) {
                q.nilai = "0";                 // salinan arsir tidak asosiatif
                sudah71 = true;
            } else if (hatch && q.kode == 97) {
                lewati330 = q.nilai.toInt();
                q.nilai = "0";
            }
            keluar.push_back(q);
        }
        QByteArray teks;
        const QByteArray akhirBaris = crlf ? QByteArrayLiteral("\r\n") : QByteArrayLiteral("\n");
        for (const P &q : keluar)
            teks.append(QByteArray::number(q.kode).rightJustified(3, ' ')).append(akhirBaris).append(q.nilai).append(akhirBaris);

        Tambal t(teks);
        if (t.rusak || t.pasangan.empty())
            return false;
        BlokEntitas bb;
        bb.awal = 0;
        bb.akhir = static_cast<int>(t.pasangan.size());
        bb.jenis = b.jenis;
        SuntinganEntitas s2;
        s2.jenis = s.jenis;
        s2.geser = s.geser;
        s2.pakaiTransformasi = s.pakaiTransformasi;
        s2.transformasi = s.transformasi;
        t.terapkan(bb, s2);
        QByteArray hasilTeks = t.hasil();
        if (hasilTeks.endsWith('\n'))
            hasilTeks.chop(1);
        if (hasilTeks.endsWith('\r'))
            hasilTeks.chop(1);
        QList<QByteArray> l = hasilTeks.split('\n');
        for (QByteArray &x : l)
            if (x.endsWith('\r'))
                x.chop(1);
        *keluarBaris = l;
        return true;
    }

    // --- LWPOLYLINE: tulis ulang tonjolan ---------------------------
    void tulisTonjolanLw(const BlokEntitas &b, const std::vector<double> &tonjolan)
    {
        int k = -1;
        int barisY = -1;      // baris nilai kode 20 simpul aktif
        bool ada42 = false;
        auto tutup = [&] {
            if (k >= 0 && !ada42 && static_cast<size_t>(k) < tonjolan.size() && std::fabs(tonjolan[static_cast<size_t>(k)]) > 1e-12)
                setelahBaris[barisY] << QByteArrayLiteral(" 42") << angkaDxf(tonjolan[static_cast<size_t>(k)]);
        };
        for (int p = b.awal + 1; p < b.akhir; ++p) {
            const int kode = pasangan[static_cast<size_t>(p)].kode;
            if (kode == 0)
                break;
            if (kode == 10) {
                tutup();
                ++k;
                ada42 = false;
                barisY = pasangan[static_cast<size_t>(p)].barisNilai;
            } else if (kode == 20 && k >= 0) {
                barisY = pasangan[static_cast<size_t>(p)].barisNilai;
            } else if (kode == 42 && k >= 0) {
                ada42 = true;
                if (static_cast<size_t>(k) < tonjolan.size())
                    aturAngka(p, tonjolan[static_cast<size_t>(k)]);
            }
        }
        tutup();
    }

    // --- Transformasi umum: TEXT, MTEXT, INSERT (+ATTRIB) -------------
    void terapkanTransformasi(const BlokEntitas &b, const QTransform &t)
    {
        const double det = t.m11() * t.m22() - t.m12() * t.m21();
        const bool cermin = det < 0;
        const double sk = std::sqrt(std::fabs(det));
        const double teta = std::atan2(t.m12(), t.m11());          // radian
        const double tetaDerajat = teta * 180.0 / 3.14159265358979323846;
        const QTransform linier(t.m11(), t.m12(), t.m21(), t.m22(), 0, 0);

        struct Bagian {
            std::string jenis;
            int p40 = -1, p41 = -1, p42 = -1, p43 = -1, p44 = -1, p45 = -1, p46 = -1, p50 = -1, p11 = -1;
            int barisTitik = -1;   // baris nilai terakhir titik dasar (untuk menyisipkan kode)
        };
        auto selesaikan = [&](const Bagian &g) {
            auto setAtauSisip = [&](int p, int kode, double v, int barisSetelah) {
                if (p >= 0)
                    aturAngka(p, v);
                else if (barisSetelah >= 0)
                    setelahBaris[barisSetelah] << QByteArray::number(kode).rightJustified(3, ' ') << angkaDxf(v);
            };
            const int setelah40 = g.p40 >= 0 ? pasangan[static_cast<size_t>(g.p40)].barisNilai : g.barisTitik;
            if (g.jenis == "TEXT" || g.jenis == "ATTRIB" || g.jenis == "ATTDEF") {
                if (g.p40 >= 0)
                    aturAngka(g.p40, angka(g.p40) * sk);
                if (!cermin && std::fabs(tetaDerajat) > 1e-12) {
                    const double r = (g.p50 >= 0 ? angka(g.p50) : 0.0) + tetaDerajat;
                    setAtauSisip(g.p50, 50, normalDerajat(r), setelah40);
                }
            } else if (g.jenis == "MTEXT") {
                if (g.p40 >= 0)
                    aturAngka(g.p40, angka(g.p40) * sk);
                if (g.p41 >= 0)
                    aturAngka(g.p41, angka(g.p41) * sk);
                if (g.p46 >= 0)
                    aturAngka(g.p46, angka(g.p46) * sk);
                if (!cermin && std::fabs(teta) > 1e-12) {
                    if (g.p11 >= 0) {
                        const QPointF v(angka(g.p11), angka(g.p11 + 1));
                        const double l = std::hypot(v.x(), v.y());
                        const double a = std::atan2(v.y(), v.x()) + teta;
                        aturAngka(g.p11, l * std::cos(a));
                        aturAngka(g.p11 + 1, l * std::sin(a));
                    } else {
                        // MTEXT kode 50 dibaca dalam derajat oleh AutoCAD, ezdxf, dan libdxfrw
                        const double r = (g.p50 >= 0 ? angka(g.p50) : 0.0) + tetaDerajat;
                        setAtauSisip(g.p50, 50, normalDerajat(r), setelah40);
                    }
                }
            } else if (g.jenis == "INSERT") {
                const double sx = g.p41 >= 0 ? angka(g.p41) : 1.0;
                const double sy = g.p42 >= 0 ? angka(g.p42) : 1.0;
                const double r = (g.p50 >= 0 ? angka(g.p50) : 0.0) * 3.14159265358979323846 / 180.0;
                const QPointF sumbuX = linier.map(QPointF(std::cos(r), std::sin(r)) * sx);
                const QPointF sumbuY = linier.map(QPointF(-std::sin(r), std::cos(r)) * sy);
                const double rBaru = std::atan2(sumbuX.y(), sumbuX.x());
                const double sxBaru = std::hypot(sumbuX.x(), sumbuX.y());
                const double silang = sumbuX.x() * sumbuY.y() - sumbuX.y() * sumbuY.x();
                const double syBaru = (silang < 0 ? -1.0 : 1.0) * std::hypot(sumbuY.x(), sumbuY.y());
                setAtauSisip(g.p41, 41, sxBaru, g.barisTitik);
                setAtauSisip(g.p42, 42, syBaru, g.barisTitik);
                if (g.p43 >= 0)
                    aturAngka(g.p43, angka(g.p43) * sk);
                setAtauSisip(g.p50, 50, normalDerajat(rBaru * 180.0 / 3.14159265358979323846), g.barisTitik);
                if (g.p44 >= 0)
                    aturAngka(g.p44, angka(g.p44) * sk);
                if (g.p45 >= 0)
                    aturAngka(g.p45, angka(g.p45) * sk);
            }
        };

        std::string sub;
        Bagian g;
        g.jenis = b.jenis;
        for (int p = b.awal + 1; p < b.akhir; ++p) {
            const int kode = pasangan[static_cast<size_t>(p)].kode;
            if (kode == 0) {
                selesaikan(g);
                sub = besar(nilai(p));
                g = Bagian();
                g.jenis = sub;
                continue;
            }
            const bool adaY = p + 1 < b.akhir && pasangan[static_cast<size_t>(p + 1)].kode == kode + 10;
            const std::string &jenisKini = sub.empty() ? b.jenis : sub;
            if (kode >= 10 && kode <= 18 && adaY && kodeTitikGeser(b.jenis, sub, kode)) {
                const QPointF q = t.map(QPointF(angka(p), angka(p + 1)));
                aturAngka(p, q.x());
                aturAngka(p + 1, q.y());
                g.barisTitik = pasangan[static_cast<size_t>(p + 1)].barisNilai;
                if (p + 2 < b.akhir && pasangan[static_cast<size_t>(p + 2)].kode == kode + 20)
                    g.barisTitik = pasangan[static_cast<size_t>(p + 2)].barisNilai;
                ++p;
                continue;
            }
            if (jenisKini == "MTEXT" && kode == 11 && adaY) {
                g.p11 = p;
                ++p;
                continue;
            }
            switch (kode) {
            case 40: if (g.p40 < 0) g.p40 = p; break;
            case 41: if (g.p41 < 0) g.p41 = p; break;
            case 42: if (g.p42 < 0) g.p42 = p; break;
            case 43: if (g.p43 < 0) g.p43 = p; break;
            case 44: if (g.p44 < 0) g.p44 = p; break;
            case 45: if (g.p45 < 0) g.p45 = p; break;
            case 46: if (g.p46 < 0) g.p46 = p; break;
            case 50: if (g.p50 < 0) g.p50 = p; break;
            default: break;
            }
        }
        selesaikan(g);
    }
};

} // namespace

HasilTambal tambalDxf(const QByteArray &asli, const std::vector<SuntinganEntitas> &suntingan,
                      bool pakaiHandle, QByteArray *keluar)
{
    HasilTambal h;
    if (asli.startsWith("AutoCAD Binary DXF")) {
        h.pesan = QStringLiteral("DXF biner belum didukung untuk disimpan. Simpan ulang sebagai DXF ASCII di aplikasi asalnya.");
        return h;
    }
    Tambal t(asli);
    if (!t.cariEntitas()) {
        h.pesan = QStringLiteral("Bagian ENTITIES pada DXF tidak dapat dibaca.");
        return h;
    }
    t.bacaKepala();
    // Salinan mentah dibaca dari teks asli sebelum entitas asalnya ditambal
    std::map<size_t, QList<QByteArray>> teksSalinan;
    for (size_t k = 0; k < suntingan.size(); ++k) {
        const SuntinganEntitas &s = suntingan[k];
        if (!s.salinan)
            continue;
        const int i = t.cocokkan(s, pakaiHandle, true);
        QList<QByteArray> l;
        if (i >= 0 && t.tulisSalinan(t.blok[static_cast<size_t>(i)], s, &l))
            teksSalinan[k] = l;
    }
    for (size_t k = 0; k < suntingan.size(); ++k) {
        const SuntinganEntitas &s = suntingan[k];
        if (s.salinan) {
            auto it = teksSalinan.find(k);
            if (it == teksSalinan.end()) {
                h.gagal << QStringLiteral("salinan %1 di lapisan %2")
                               .arg(QString::fromStdString(s.jenis), QString::fromStdString(s.lapisan));
                continue;
            }
            t.tambahSebelumAkhirEntitas(it->second);
            ++h.ditambah;
            continue;
        }
        if (s.baru) {
            if (t.tulisBaru(s))
                ++h.ditambah;
            else
                h.gagal << QStringLiteral("%1 baru").arg(QString::fromStdString(s.jenis));
            continue;
        }
        const int i = t.cocokkan(s, pakaiHandle);
        if (i < 0) {
            h.gagal << QStringLiteral("%1 di lapisan %2 (urutan %3)")
                           .arg(QString::fromStdString(s.jenis), QString::fromStdString(s.lapisan))
                           .arg(s.urutan + 1);
            continue;
        }
        t.terpakai.insert(static_cast<size_t>(i));
        t.terapkan(t.blok[static_cast<size_t>(i)], s);
        ++h.diterapkan;
    }
    t.perbaruiHandseed();
    *keluar = t.hasil();
    h.berhasil = true;
    return h;
}

namespace {
// Membaca handle blok dimensi (anggota terlindung) tanpa mengubah libdxfrw
struct AksesBlokDimensi : DRW_Dimension {
    static std::uint32_t handle(const DRW_Dimension *d) { return (d->*(&AksesBlokDimensi::blockH)).ref; }
};
} // namespace

bool konversiDwgKeDxf(const QString &jalurDwg, const QString &jalurDxf, QString *pesan)
{
    dx_data data;
    dx_iface io;
    const QByteArray masuk = QDir::toNativeSeparators(jalurDwg).toLocal8Bit();
    const QByteArray keluar = QDir::toNativeSeparators(jalurDxf).toLocal8Bit();
    const bool debug = qEnvironmentVariableIsSet("TELISIK_DEBUG_KONVERSI");
    if (!io.fileImport(masuk.toStdString(), &data, debug)) {
        if (pesan)
            *pesan = QStringLiteral("DWG tidak dapat dibaca untuk dikonversi.");
        return false;
    }
    // Dimensi DWG merujuk bloknya lewat handle; pastikan nama blok (*D..) ikut
    // tertulis (kode 2) agar tampilan dimensi tidak hilang di DXF hasil.
    {
        std::map<std::uint32_t, std::string> namaPerHandle;
        for (dx_ifaceBlock *b : data.blocks) {
            if (!b)
                continue;
            if (b->parentHandle != DRW::NoHandle)
                namaPerHandle[b->parentHandle] = b->name;
            if (b->handle != DRW::NoHandle)
                namaPerHandle[b->handle] = b->name;
        }
        auto perbaiki = [&](std::list<DRW_Entity *> &daftar) {
            for (DRW_Entity *e : daftar) {
                auto *dim = dynamic_cast<DRW_Dimension *>(e);
                if (!dim || !dim->getName().empty())
                    continue;
                auto it = namaPerHandle.find(AksesBlokDimensi::handle(dim));
                if (it != namaPerHandle.end() && !it->second.empty())
                    dim->setName(it->second);
            }
        };
        if (data.mBlock)
            perbaiki(data.mBlock->ent);
        for (dx_ifaceBlock *b : data.blocks)
            if (b)
                perbaiki(b->ent);
    }

    // libdxfrw menolak (fail-closed) data yang belum punya penulis DXF. Bila ekspor
    // gagal, buang bagian tersebut bertahap lalu ulangi; catat apa yang dibuang.
    QStringList dibuang;
    auto ekspor = [&] { return io.fileExport(keluar.toStdString(), DRW::AC1024, false, &data, debug); };
    bool ok = ekspor();
    if (!ok && !data.dynamicBlockObjects.empty()) {
        dibuang << QStringLiteral("parameter blok dinamis (%1 objek; bentuk blok tetap ada)")
                       .arg(data.dynamicBlockObjects.size());
        data.dynamicBlockObjects.clear();
        ok = ekspor();
    }
    if (!ok && (!data.dataStorageSections.empty() || !data.acshHistoryObjects.empty()
                || !data.evaluationGraphs.empty())) {
        dibuang << QStringLiteral("riwayat solid 3D (AcDs)");
        data.dataStorageSections.clear();
        data.acshHistoryObjects.clear();
        data.evaluationGraphs.clear();
        data.acdsHistoryDwgFrames.clear();
        ok = ekspor();
    }
    if (!ok && !data.rawProxyObjects.empty()) {
        dibuang << QStringLiteral("objek proksi (%1)").arg(data.rawProxyObjects.size());
        data.rawProxyObjects.clear();
        ok = ekspor();
    }
    if (!ok) {
        if (pesan)
            *pesan = QStringLiteral("Konversi DWG ke DXF gagal ditulis (libdxfrw menolak isi berkas ini).");
        return false;
    }
    if (pesan)
        *pesan = dibuang.isEmpty() ? QString()
                                   : QStringLiteral("Tidak ikut terkonversi: %1.").arg(dibuang.join(QStringLiteral("; ")));
    return true;
}

bool tulisBerkasAman(const QString &tujuan, const QByteArray &isi, bool buatCadangan, QString *pesan)
{
    if (buatCadangan && QFileInfo::exists(tujuan)) {
        const QString bak = tujuan + QStringLiteral(".bak");
        QFile::remove(bak);
        if (!QFile::copy(tujuan, bak)) {
            if (pesan)
                *pesan = QStringLiteral("Gagal membuat cadangan %1").arg(QFileInfo(bak).fileName());
            return false;
        }
    }
    QSaveFile f(tujuan);
    if (!f.open(QIODevice::WriteOnly)) {
        if (pesan)
            *pesan = f.errorString();
        return false;
    }
    f.write(isi);
    if (!f.commit()) {
        if (pesan)
            *pesan = f.errorString();
        return false;
    }
    return true;
}
