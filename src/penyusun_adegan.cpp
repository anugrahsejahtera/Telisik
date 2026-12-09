#include "penyusun_adegan.h"
#include "warna_aci.h"

#include <QLineF>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <tuple>

namespace {

constexpr int KEDALAMAN_MAKS = 24;   // batas blok bersarang
constexpr int PETAK = 24;            // jumlah petak per sumbu

using Terpasang = ObjekDatar;

bool tanpaKurva(const char *jenis)
{
    static const char *daftar[] = {"SOLID", "TRACE", "3DFACE", "LEADER", "MLINE"};
    for (const char *d : daftar)
        if (std::strcmp(jenis, d) == 0)
            return true;
    return false;
}

// Luas poligon (rumus tali sepatu) dari jalur hasil sampel
double luasJalur(const QPainterPath &j)
{
    double total = 0.0;
    for (const QPolygonF &q : j.toSubpathPolygons()) {
        double a = 0.0;
        for (int i = 0; i < q.size(); ++i) {
            const QPointF &u = q[i], &w = q[(i + 1) % q.size()];
            a += u.x() * w.y() - w.x() * u.y();
        }
        total += std::fabs(a) / 2.0;
    }
    return total;
}

double panjangJalur(const QPainterPath &j)
{
    double total = 0.0;
    for (const QPolygonF &q : j.toSubpathPolygons())
        for (int i = 1; i < q.size(); ++i)
            total += QLineF(q[i - 1], q[i]).length();
    return total;
}

class Perata {
public:
    explicit Perata(const Dokumen &d) : dok(d) {}

    std::vector<Terpasang> hasil;
    std::map<std::string, long> blokHilang;
    std::map<std::string, long> sisipanPerBlok;

    // Ruang model: tiap entitas tingkat atas diberi nomor entitas (indeks di ruangModel)
    void ratakanTingkatAtas(const std::vector<Primitif> &daftar)
    {
        for (size_t i = 0; i < daftar.size(); ++i)
            ratakanIndeks(daftar, static_cast<long>(i));
    }

    void ratakanIndeks(const std::vector<Primitif> &daftar, long i)
    {
        const Primitif &p = daftar[static_cast<size_t>(i)];
        if (p.dihapus)
            return;
        const long ent = p.induk >= 0 ? p.induk : i;
        satu(p, QTransform(), "0", aci::keRgb(7), false, 0, false, nullptr, ent);
    }

    void ratakan(const std::vector<Primitif> &daftar, const QTransform &t,
                 const std::string &lapisanInduk, const QColor &warnaInduk,
                 bool dalamBlok, int kedalaman, bool dalamDimensi,
                 const std::string *blokInduk, long entitas)
    {
        for (const Primitif &p : daftar)
            satu(p, t, lapisanInduk, warnaInduk, dalamBlok, kedalaman, dalamDimensi, blokInduk, entitas);
    }

    void satu(const Primitif &p, const QTransform &t,
              const std::string &lapisanInduk, const QColor &warnaInduk,
              bool dalamBlok, int kedalaman, bool dalamDimensi,
              const std::string *blokInduk, long entitas)
    {
        {
            const std::string lapisan =
                (dalamBlok && (p.lapisan == "0")) ? lapisanInduk : p.lapisan;
            const QColor warna = tentukanWarna(p, lapisan, warnaInduk);

            if (p.jenis == Primitif::Jenis::Sisipan) {
                if (kedalaman >= KEDALAMAN_MAKS)
                    return;
                const Blok *blok = dok.cariBlok(p);
                if (!blok || blok->isi.empty()) {
                    ++blokHilang[p.namaBlok.empty() ? std::string("(tanpa nama)") : p.namaBlok];
                    return;
                }
                if (std::find(tumpukan.begin(), tumpukan.end(), blok) != tumpukan.end())
                    return; // rujukan melingkar
                tumpukan.push_back(blok);
                ++sisipanPerBlok[blok->nama];
                const QPointF dasar = blok->titikDasar;
                const QTransform geserDasar = QTransform::fromTranslate(-dasar.x(), -dasar.y());
                for (int b = 0; b < p.jumlahBaris; ++b)
                    for (int k = 0; k < p.jumlahKolom; ++k)
                        ratakan(blok->isi, geserDasar * p.transformasiLarik(k, b) * t,
                                lapisan, warna, true, kedalaman + 1,
                                dalamDimensi || p.jenisEntitas == std::string("DIMENSION"),
                                blokInduk ? blokInduk : &blok->nama, entitas);
                tumpukan.pop_back();
                return;
            }

            if (p.jalur.isEmpty())
                return;
            Terpasang tp;
            tp.lapisan = lapisan;
            tp.warna = warna.rgb();     // warna asli; disesuaikan saat ditampilkan
            tp.isian = (p.jenis == Primitif::Jenis::Isian);
            tp.latar = p.latar;
            tp.jalur = t.isIdentity() ? p.jalur : t.map(p.jalur);
            tp.jenis = p.jenisEntitas;
            tp.tertutup = p.tertutup;
            if (!p.teks.isEmpty()) {
                tp.teks = p.teks;
                tp.titikTeks = t.map(p.titikTeks);
            }
            // Ukuran tepat diskalakan; bila transformasi tidak seragam, ukur dari jalur
            const double det = t.m11() * t.m22() - t.m12() * t.m21();
            const double sa = std::hypot(t.m11(), t.m12()), sb = std::hypot(t.m21(), t.m22());
            const bool seragam = std::fabs(sa - sb) < 1e-9 * std::max(1.0, sa)
                                 && std::fabs(t.m11() * t.m21() + t.m12() * t.m22()) < 1e-9 * std::max(1.0, sa * sb);
            if (p.luas >= 0)
                tp.luas = p.luas * std::fabs(det);
            if (p.keliling >= 0)
                tp.panjang = seragam ? p.keliling * sa : panjangJalur(tp.jalur);
            if (!seragam && p.tertutup && p.jenisEntitas != std::string("HATCH"))
                tp.luas = luasJalur(tp.jalur);

            // Titik tangkap
            tp.dimensi = dalamDimensi;
            tp.blokInduk = blokInduk;
            tp.entitas = entitas;
            tp.batas = tp.jalur.controlPointRect();
            const bool identitas = t.isIdentity();
            tp.titikUjung.reserve(p.titikUjung.size());
            for (const QPointF &q : p.titikUjung)
                tp.titikUjung.push_back(identitas ? q : t.map(q));
            for (const QPointF &q : p.titikTengah)
                tp.titikTengah.push_back(identitas ? q : t.map(q));
            if (p.titikUjung.empty() && tanpaKurva(p.jenisEntitas)) {
                // SOLID/TRACE/3DFACE/LEADER/MLINE: semua simpul jalur adalah titik ujung
                for (int e = 0; e < tp.jalur.elementCount(); ++e)
                    tp.titikUjung.push_back(QPointF(tp.jalur.elementAt(e).x, tp.jalur.elementAt(e).y));
            }
            if (p.punyaPusat) {
                tp.punyaPusat = true;
                tp.pusat = identitas ? p.pusat : t.map(p.pusat);
                if (p.jari > 0 && seragam)
                    tp.jari = p.jari * sa;
                tp.sapuan = p.sapuan;
            }
            hasil.push_back(std::move(tp));
        }
    }

private:
    QColor warnaLapisan(const std::string &nama) const
    {
        const Lapisan *l = dok.cariLapisan(nama);
        if (!l)
            return aci::keRgb(7);
        if (l->warna24 >= 0)
            return aci::dari24bit(l->warna24);
        return aci::keRgb(l->warna);
    }

    QColor tentukanWarna(const Primitif &p, const std::string &lapisan,
                         const QColor &warnaInduk) const
    {
        if (p.warna24 >= 0)
            return aci::dari24bit(p.warna24);
        if (p.warna == WARNA_IKUT_LAPISAN || p.warna > 256 || p.warna < 0)
            return warnaLapisan(lapisan);
        if (p.warna == WARNA_IKUT_BLOK)
            return warnaInduk;
        return aci::keRgb(p.warna);
    }

    const Dokumen &dok;
    std::vector<const Blok *> tumpukan;
};

double persentil(std::vector<double> v, double p)
{
    if (v.empty())
        return 0.0;
    const size_t i = static_cast<size_t>(p * (v.size() - 1));
    std::nth_element(v.begin(), v.begin() + static_cast<long>(i), v.end());
    return v[i];
}

} // namespace

KunciEmber buatKunciEmber(const ObjekDatar &o, const QRectF &b)
{
    const double lebarPetak = std::max(b.width(), 1e-9) / PETAK;
    const double tinggiPetak = std::max(b.height(), 1e-9) / PETAK;
    const QPointF c = o.batas.center();
    KunciEmber k;
    k.lapisan = hurufBesar(o.lapisan);
    k.warna = o.warna;
    k.isian = o.isian;
    k.latar = o.latar;
    k.dimensi = o.dimensi;
    k.px = std::clamp(static_cast<int>((c.x() - b.left()) / lebarPetak), 0, PETAK - 1);
    k.py = std::clamp(static_cast<int>((c.y() - b.top()) / tinggiPetak), 0, PETAK - 1);
    return k;
}

long masukkanKeEmber(HasilSusun &hasil, const Dokumen &dok, const ObjekDatar &o, long indeksObjek)
{
    const KunciEmber k = buatKunciEmber(o, hasil.batasUtama);
    auto it = hasil.indeksEmber.find(k);
    if (it == hasil.indeksEmber.end()) {
        Ember e;
        const Lapisan *l = dok.cariLapisan(o.lapisan);
        e.lapisan = QString::fromStdString(l ? l->nama : o.lapisan);
        e.warna = QColor::fromRgb(o.warna);
        e.isian = o.isian;
        e.latar = o.latar;
        e.dimensi = o.dimensi;
        e.tersembunyi = l && (l->padam || l->beku);
        if (o.isian)
            e.jalur.setFillRule(Qt::WindingFill);
        hasil.ember.push_back(std::move(e));
        hasil.anggotaEmber.emplace_back();
        it = hasil.indeksEmber.emplace(k, static_cast<long>(hasil.ember.size()) - 1).first;
    }
    hasil.anggotaEmber[static_cast<size_t>(it->second)].push_back(indeksObjek);
    return it->second;
}

std::vector<ObjekDatar> ratakanEntitas(const Dokumen &dok, long indeks)
{
    Perata perata(dok);
    perata.ratakanIndeks(dok.ruangModel, indeks);
    // ATTRIB milik INSERT ini
    for (size_t i = 0; i < dok.ruangModel.size(); ++i)
        if (dok.ruangModel[i].induk == indeks)
            perata.ratakanIndeks(dok.ruangModel, static_cast<long>(i));
    return std::move(perata.hasil);
}

HasilDatar ratakanRuangModel(const Dokumen &dok)
{
    Perata perata(dok);
    perata.ratakanTingkatAtas(dok.ruangModel);
    HasilDatar h;
    h.objek = std::move(perata.hasil);
    h.blokHilang = std::move(perata.blokHilang);
    h.sisipanPerBlok = std::move(perata.sisipanPerBlok);
    return h;
}

HasilSusun susunRuangModel(const Dokumen &dok)
{
    HasilSusun hasil;

    HasilDatar datar = ratakanRuangModel(dok);
    std::vector<Terpasang> &semua = datar.objek;
    hasil.jumlahObjek = static_cast<long>(semua.size());
    hasil.blokHilang = datar.blokHilang;
    for (const Terpasang &tp : semua) {
        const Lapisan *l = dok.cariLapisan(tp.lapisan);
        ++hasil.objekPerLapisan[l ? l->nama : tp.lapisan];
    }
    if (semua.empty())
        return hasil;

    // --- Batas: seluruhnya dan tanpa pencilan --------------------------
    std::vector<QRectF> kotak;
    kotak.reserve(semua.size());
    std::vector<double> xs, ys;
    xs.reserve(semua.size());
    ys.reserve(semua.size());
    for (const Terpasang &tp : semua) {
        const QRectF r = tp.batas;
        kotak.push_back(r);
        hasil.batasSemua = hasil.batasSemua.isNull() ? r : hasil.batasSemua.united(r);
        xs.push_back(r.center().x());
        ys.push_back(r.center().y());
    }

    if (semua.size() < 50) {
        hasil.batasUtama = hasil.batasSemua;
    } else {
        const double x0 = persentil(xs, 0.01), x1 = persentil(xs, 0.99);
        const double y0 = persentil(ys, 0.01), y1 = persentil(ys, 0.99);
        const double mx = (x1 - x0) * 0.25 + 1e-9, my = (y1 - y0) * 0.25 + 1e-9;
        for (size_t i = 0; i < kotak.size(); ++i) {
            const QPointF c = kotak[i].center();
            if (c.x() < x0 - mx || c.x() > x1 + mx || c.y() < y0 - my || c.y() > y1 + my)
                continue;
            hasil.batasUtama = hasil.batasUtama.isNull() ? kotak[i]
                                                         : hasil.batasUtama.united(kotak[i]);
        }
        if (hasil.batasUtama.isNull())
            hasil.batasUtama = hasil.batasSemua;
    }

    // --- Kelompokkan per lapisan, warna, jenis, dan petak ---------------
    const QRectF &b = hasil.batasUtama;
    const double lebarPetak = std::max(b.width(), 1e-9) / PETAK;
    const double tinggiPetak = std::max(b.height(), 1e-9) / PETAK;

    (void)lebarPetak;
    (void)tinggiPetak;
    for (size_t i = 0; i < semua.size(); ++i) {
        const long e = masukkanKeEmber(hasil, dok, semua[i], static_cast<long>(i));
        hasil.ember[static_cast<size_t>(e)].jalur.addPath(semua[i].jalur);
    }
    hasil.objek = std::move(semua);
    return hasil;
}
