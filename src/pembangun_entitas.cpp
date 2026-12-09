#include "pembangun_entitas.h"
#include "geometri.h"
#include "pembaca_dxf.h"

#include <cmath>
#include <cstring>

namespace {

constexpr double PI = GEO_PI;

bool jenisIs(const Primitif &p, const char *j)
{
    return std::strcmp(p.jenisEntitas, j) == 0;
}

Primitif dasar(const char *jenis, const std::string &lapisan)
{
    Primitif p;
    p.jenisEntitas = jenis;
    p.lapisan = lapisan.empty() ? std::string("0") : lapisan;
    p.warna = WARNA_IKUT_LAPISAN;
    p.baru = true;
    return p;
}

double normalSudut(double a)
{
    while (a < 0)
        a += 2 * PI;
    while (a >= 2 * PI)
        a -= 2 * PI;
    return a;
}

} // namespace

// ---------------------------------------------------------------
// Entitas baru
// ---------------------------------------------------------------

Primitif buatGaris(const QPointF &a, const QPointF &b, const std::string &lapisan)
{
    Primitif p = dasar("LINE", lapisan);
    p.simpul = {a, b};
    bangunUlangPolyline(p);
    p.tertutup = false;
    p.luas = -1.0;
    return p;
}

Primitif buatPolyline(const std::vector<QPointF> &titik, const std::vector<double> &tonjolan, bool tertutup,
                      const std::string &lapisan)
{
    Primitif p = dasar("LWPOLYLINE", lapisan);
    p.simpul = titik;
    p.tonjolan = tonjolan;
    p.tonjolan.resize(titik.size(), 0.0);
    p.simpulTertutup = tertutup;
    bangunUlangPolyline(p);
    return p;
}

Primitif buatLingkaran(const QPointF &pusat, double jari, const std::string &lapisan)
{
    Primitif p = dasar("CIRCLE", lapisan);
    p.punyaPusat = true;
    p.pusat = pusat;
    p.jari = jari;
    p.sapuan = 2 * PI;
    bangunUlangBusur(p, 0.0);
    return p;
}

Primitif buatBusur(const QPointF &pusat, double jari, double sudutAwal, double sapuan, const std::string &lapisan)
{
    Primitif p = dasar("ARC", lapisan);
    p.punyaPusat = true;
    p.pusat = pusat;
    p.jari = jari;
    p.sapuan = sapuan;
    bangunUlangBusur(p, sudutAwal);
    return p;
}

bool busurTigaTitik(const QPointF &a, const QPointF &b, const QPointF &c, QPointF *pusat, double *jari,
                    double *sudutAwal, double *sapuan)
{
    const double d = 2.0 * (a.x() * (b.y() - c.y()) + b.x() * (c.y() - a.y()) + c.x() * (a.y() - b.y()));
    const double skala = std::max({std::hypot(b.x() - a.x(), b.y() - a.y()), std::hypot(c.x() - a.x(), c.y() - a.y()), 1e-12});
    if (std::fabs(d) < 1e-9 * skala * skala)
        return false;
    const double a2 = a.x() * a.x() + a.y() * a.y();
    const double b2 = b.x() * b.x() + b.y() * b.y();
    const double c2 = c.x() * c.x() + c.y() * c.y();
    const QPointF o((a2 * (b.y() - c.y()) + b2 * (c.y() - a.y()) + c2 * (a.y() - b.y())) / d,
                    (a2 * (c.x() - b.x()) + b2 * (a.x() - c.x()) + c2 * (b.x() - a.x())) / d);
    const double r = std::hypot(a.x() - o.x(), a.y() - o.y());
    const double ta = std::atan2(a.y() - o.y(), a.x() - o.x());
    const double tb = std::atan2(b.y() - o.y(), b.x() - o.x());
    const double tc = std::atan2(c.y() - o.y(), c.x() - o.x());
    // Arah: berlawanan jarum jam bila b berada di antara a dan c ke arah CCW
    const double ab = normalSudut(tb - ta), ac = normalSudut(tc - ta);
    double awal, sapu;
    if (ab < ac) {
        awal = ta;
        sapu = ac;
    } else {
        awal = tc;
        sapu = normalSudut(ta - tc);
    }
    if (sapu < 1e-9)
        return false;
    *pusat = o;
    *jari = r;
    *sudutAwal = awal;
    *sapuan = sapu;
    return true;
}

Primitif buatTeks(const QPointF &titik, const QString &isi, double tinggi, double sudutDerajat,
                  const std::string &lapisan)
{
    Primitif p = dasar("TEXT", lapisan);
    p.jenis = Primitif::Jenis::Isian;
    p.teks = isi;
    p.titikTeks = titik;
    p.tinggiTeks = tinggi;
    p.sudutTeks = sudutDerajat;
    const QPainterPath glif = jalurTeksSatuBaris(isi, tinggi, 1.0, nullptr);
    const QTransform t = QTransform().rotate(sudutDerajat) * QTransform::fromTranslate(titik.x(), titik.y());
    p.jalur = t.map(glif);
    return p;
}

// ---------------------------------------------------------------
// Busur & lingkaran
// ---------------------------------------------------------------

double sudutAwalBusur(const Primitif &p)
{
    if (p.titikUjung.size() < 2)
        return 0.0;
    // Ekstrusi terbalik membalik arah busur di koordinat dunia
    const QPointF s = p.ocsCermin ? p.titikUjung[1] : p.titikUjung[0];
    return std::atan2(s.y() - p.pusat.y(), s.x() - p.pusat.x());
}

void bangunUlangBusur(Primitif &p, double a0)
{
    const QPointF c = p.pusat;
    const double r = p.jari;
    p.jalur = QPainterPath();
    p.titikUjung.clear();
    p.titikTengah.clear();
    auto titikPada = [&](double a) { return QPointF(c.x() + r * std::cos(a), c.y() + r * std::sin(a)); };
    if (jenisIs(p, "CIRCLE")) {
        tambahBusur(p.jalur, c, r, 0.0, 2 * PI, true);
        p.jalur.closeSubpath();
        p.tertutup = true;
        p.luas = PI * r * r;
        p.keliling = 2 * PI * r;
        p.sapuan = 2 * PI;
        p.titikUjung = {c + QPointF(r, 0), c + QPointF(0, r), c + QPointF(-r, 0), c + QPointF(0, -r)};
    } else {
        tambahBusur(p.jalur, c, r, a0, p.sapuan, true);
        p.tertutup = false;
        p.luas = -1.0;
        p.keliling = r * p.sapuan;
        p.titikUjung = {titikPada(a0), titikPada(a0 + p.sapuan)};
        p.titikTengah = {titikPada(a0 + p.sapuan / 2.0)};
    }
    p.punyaPusat = true;
    p.ocsCermin = false;   // geometri kini dinyatakan langsung di koordinat dunia
}

// ---------------------------------------------------------------
// Transformasi bentuk
// ---------------------------------------------------------------

UraianTransformasi uraikanTransformasi(const QTransform &t)
{
    UraianTransformasi u;
    // x' = m11 x + m21 y + dx ; y' = m12 x + m22 y + dy
    const double a = t.m11(), b = t.m12(), c = t.m21(), d = t.m22();
    const double det = a * d - b * c;
    u.cermin = det < 0;
    u.skala = std::sqrt(std::fabs(det));
    u.sudut = std::atan2(b, a);
    u.geser = QPointF(t.dx(), t.dy());
    const double sa = std::hypot(a, b), sb = std::hypot(c, d);
    u.seragam = std::fabs(sa - sb) <= 1e-9 * std::max(1.0, sa) && std::fabs(a * c + b * d) <= 1e-9 * std::max(1.0, sa * sb);
    u.geserSaja = std::fabs(a - 1.0) < 1e-12 && std::fabs(d - 1.0) < 1e-12 && std::fabs(b) < 1e-12 && std::fabs(c) < 1e-12;
    return u;
}

bool jenisDapatDiubahBentuk(const Primitif &p)
{
    static const char *daftar[] = {"LINE", "LWPOLYLINE", "CIRCLE", "ARC", "TEXT", "MTEXT", "INSERT", "ATTRIB"};
    for (const char *d : daftar)
        if (jenisIs(p, d))
            return true;
    return false;
}

bool jenisDitulisDariMemori(const Primitif &p)
{
    if (jenisIs(p, "LINE") || jenisIs(p, "LWPOLYLINE") || jenisIs(p, "CIRCLE") || jenisIs(p, "ARC"))
        return true;
    return jenisIs(p, "TEXT") && p.baru && p.sumberSalinan < 0;   // teks buatan TELISIK
}

bool terapkanBentuk(Primitif &p, const QTransform &t)
{
    const UraianTransformasi u = uraikanTransformasi(t);
    if (!u.seragam)
        return false;
    auto petakan = [&](std::vector<QPointF> &v) {
        for (QPointF &q : v)
            q = t.map(q);
    };

    if (u.geserSaja) {
        const QPointF d = u.geser;
        const QTransform g = QTransform::fromTranslate(d.x(), d.y());
        p.jalur = g.map(p.jalur);
        for (QPointF &q : p.titikUjung)
            q += d;
        for (QPointF &q : p.titikTengah)
            q += d;
        for (QPointF &q : p.simpul)
            q += d;
        p.pusat += d;
        p.titikTeks += d;
        if (p.jenis == Primitif::Jenis::Sisipan) {
            const QPointF dOcs = p.cerminOcs ? QPointF(-d.x(), d.y()) : d;
            p.transformasi = p.transformasi * QTransform::fromTranslate(dOcs.x(), dOcs.y());
        }
        p.geserTotal += d;
        p.ubahTotal = p.ubahTotal * g;
        return true;
    }

    if (!jenisDapatDiubahBentuk(p))
        return false;
    const bool berkasOcs = p.ocsCermin || p.cerminOcs;
    const bool dariMemori = jenisDitulisDariMemori(p);
    // Entitas berkas dengan ekstrusi terbalik hanya dapat diputar bila ditulis ulang dari memori
    if (berkasOcs && !(p.baru && dariMemori))
        return false;

    if (jenisIs(p, "LINE") || jenisIs(p, "LWPOLYLINE")) {
        petakan(p.simpul);
        if (u.cermin) {
            for (double &b : p.tonjolan)
                b = -b;
            p.tonjolanDiubah = true;
        }
        bangunUlangPolyline(p);
        if (jenisIs(p, "LINE")) {
            p.tertutup = false;
            p.luas = -1.0;
        }
        p.simpulDiubah = true;
        return true;
    }
    if (jenisIs(p, "CIRCLE") || jenisIs(p, "ARC")) {
        double a0 = 0.0;
        if (jenisIs(p, "ARC")) {
            QPointF s = t.map(QPointF(p.pusat.x() + p.jari * std::cos(sudutAwalBusur(p)),
                                      p.pusat.y() + p.jari * std::sin(sudutAwalBusur(p))));
            QPointF e = t.map(QPointF(p.pusat.x() + p.jari * std::cos(sudutAwalBusur(p) + p.sapuan),
                                      p.pusat.y() + p.jari * std::sin(sudutAwalBusur(p) + p.sapuan)));
            if (u.cermin)
                std::swap(s, e);
            const QPointF c = t.map(p.pusat);
            a0 = std::atan2(s.y() - c.y(), s.x() - c.x());
            p.sudutDiubah = true;
        }
        p.pusat = t.map(p.pusat);
        if (std::fabs(u.skala - 1.0) > 1e-12) {
            p.jari *= u.skala;
            p.jariDiubah = true;
        }
        bangunUlangBusur(p, a0);
        p.pusatDiubah = true;
        return true;
    }

    // TEXT, MTEXT, ATTRIB, INSERT: transformasi kumulatif terhadap keadaan berkas
    petakan(p.titikUjung);
    petakan(p.titikTengah);
    petakan(p.simpul);
    if (p.punyaPusat) {
        p.pusat = t.map(p.pusat);
        if (p.jari > 0)
            p.jari *= u.skala;
    }
    if (p.luas >= 0)
        p.luas *= u.skala * u.skala;
    if (p.keliling >= 0)
        p.keliling *= u.skala;
    if (p.jenis == Primitif::Jenis::Sisipan) {
        p.transformasi = p.transformasi * t;
        p.sudut += u.cermin ? 0.0 : u.sudut;
    } else if (!p.teks.isEmpty()) {
        const QPointF baru = t.map(p.titikTeks);
        if (u.cermin) {
            // Teks tetap terbaca (MIRRTEXT = 0): hanya posisinya yang dicerminkan
            const QPointF d = baru - p.titikTeks;
            p.jalur = QTransform::fromTranslate(d.x(), d.y()).map(p.jalur);
        } else {
            p.jalur = t.map(p.jalur);
            p.sudutTeks += u.sudut * 180.0 / PI;
        }
        p.titikTeks = baru;
        p.tinggiTeks *= u.skala;
    } else {
        p.jalur = t.map(p.jalur);
    }
    p.ubahTotal = p.ubahTotal * t;
    p.ubahUmum = true;
    return true;
}
