#include "indeks_objek.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

constexpr int UKURAN_KISI = 160;      // sel per sumbu
constexpr long BATAS_SEL_OBJEK = 400; // objek yang menempati lebih banyak sel masuk daftar "besar"

double jarakSegmen(const QPointF &p, const QPointF &a, const QPointF &b, QPointF *q)
{
    const double dx = b.x() - a.x(), dy = b.y() - a.y();
    const double l2 = dx * dx + dy * dy;
    double t = 0.0;
    if (l2 > 0)
        t = std::clamp(((p.x() - a.x()) * dx + (p.y() - a.y()) * dy) / l2, 0.0, 1.0);
    const QPointF r(a.x() + t * dx, a.y() + t * dy);
    if (q)
        *q = r;
    return std::hypot(p.x() - r.x(), p.y() - r.y());
}

double jarakKotak(const QRectF &r, const QPointF &p)
{
    const double dx = std::max({r.left() - p.x(), 0.0, p.x() - r.right()});
    const double dy = std::max({r.top() - p.y(), 0.0, p.y() - r.bottom()});
    return std::hypot(dx, dy);
}

// Apakah segmen a–b menyentuh kotak r (Liang–Barsky)
bool segmenKenaKotak(const QPointF &a, const QPointF &b, const QRectF &r)
{
    if (r.contains(a) || r.contains(b))
        return true;
    double t0 = 0.0, t1 = 1.0;
    const double dx = b.x() - a.x(), dy = b.y() - a.y();
    const double p[4] = {-dx, dx, -dy, dy};
    const double q[4] = {a.x() - r.left(), r.right() - a.x(), a.y() - r.top(), r.bottom() - a.y()};
    for (int i = 0; i < 4; ++i) {
        if (std::fabs(p[i]) < 1e-15) {
            if (q[i] < 0)
                return false;
            continue;
        }
        const double t = q[i] / p[i];
        if (p[i] < 0)
            t0 = std::max(t0, t);
        else
            t1 = std::min(t1, t);
        if (t0 > t1)
            return false;
    }
    return true;
}

bool jalurKenaKotak(const QPainterPath &j, const QRectF &r)
{
    QPointF sebelum, awal;
    for (int e = 0; e < j.elementCount(); ++e) {
        const QPainterPath::Element el = j.elementAt(e);
        const QPointF t(el.x, el.y);
        if (el.isMoveTo()) {
            if (r.contains(t))
                return true;
            sebelum = awal = t;
            continue;
        }
        if (segmenKenaKotak(sebelum, t, r))
            return true;
        sebelum = t;
    }
    return false;
}

bool kotakDiDalam(const QRectF &dalam, const QRectF &luar)
{
    return dalam.left() >= luar.left() && dalam.right() <= luar.right()
           && dalam.top() >= luar.top() && dalam.bottom() <= luar.bottom();
}

} // namespace

void IndeksObjek::dalamKotak(const QRectF &kotak, bool penuh, const Saring &terlihat,
                             std::vector<long> &keluar) const
{
    keluar.clear();
    std::vector<long> c;
    calon(kotak, c);
    for (long i : c) {
        const ObjekDatar &o = (*daftar)[static_cast<size_t>(i)];
        if (terlihat && !terlihat(o))
            continue;
        if (kotakDiDalam(o.batas, kotak)) {
            keluar.push_back(i);
            continue;
        }
        if (penuh)
            continue;
        if (!o.teks.isEmpty()) {
            if (o.batas.intersects(kotak))
                keluar.push_back(i);
        } else if (jalurKenaKotak(o.jalur, kotak)
                   || (o.isian && o.jalur.contains(kotak.center()))) {
            keluar.push_back(i);
        }
    }
}

long IndeksObjek::bidangTertutupDi(const QPointF &p, const Saring &terlihat) const
{
    std::vector<long> c;
    calon(QRectF(p.x() - 1e-6, p.y() - 1e-6, 2e-6, 2e-6), c);
    long hasil = -1;
    double luasTerkecil = std::numeric_limits<double>::max();
    for (long i : c) {
        const ObjekDatar &o = (*daftar)[static_cast<size_t>(i)];
        if (o.luas <= 0 || !o.teks.isEmpty() || (terlihat && !terlihat(o)))
            continue;
        if (!o.batas.contains(p))
            continue;
        QPainterPath j = o.jalur;
        j.setFillRule(Qt::OddEvenFill);
        if (!j.contains(p))
            continue;
        if (o.luas < luasTerkecil) {
            luasTerkecil = o.luas;
            hasil = i;
        }
    }
    return hasil;
}

void IndeksObjek::kosongkan()
{
    daftar = nullptr;
    kisi.clear();
    besar.clear();
    cap.clear();
    n = 0;
}

int IndeksObjek::sel(double v, double awal, double ukuran) const
{
    return std::clamp(static_cast<int>(std::floor((v - awal) / ukuran)), 0, n - 1);
}

void IndeksObjek::bangun(const std::vector<ObjekDatar> *objek, const QRectF &batas)
{
    kosongkan();
    daftar = objek;
    if (!objek || objek->empty())
        return;
    n = UKURAN_KISI;
    batasKisi = batas.isValid() && batas.width() > 0 && batas.height() > 0
                    ? batas
                    : QRectF(batas.topLeft() - QPointF(1, 1), QSizeF(2, 2));
    lebarSel = batasKisi.width() / n;
    tinggiSel = batasKisi.height() / n;
    kisi.assign(static_cast<size_t>(n) * n, {});
    cap.assign(objek->size(), 0);
    for (size_t i = 0; i < objek->size(); ++i) {
        const QRectF &r = (*objek)[i].batas;
        const int x0 = sel(r.left(), batasKisi.left(), lebarSel);
        const int x1 = sel(r.right(), batasKisi.left(), lebarSel);
        const int y0 = sel(r.top(), batasKisi.top(), tinggiSel);
        const int y1 = sel(r.bottom(), batasKisi.top(), tinggiSel);
        const long jumlah = static_cast<long>(x1 - x0 + 1) * (y1 - y0 + 1);
        if (jumlah > BATAS_SEL_OBJEK) {
            besar.push_back(static_cast<long>(i));
            continue;
        }
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
                kisi[static_cast<size_t>(y) * n + x].push_back(static_cast<long>(i));
    }
}

void IndeksObjek::tambah(long i)
{
    if (!daftar || n == 0 || i < 0 || i >= static_cast<long>(daftar->size()))
        return;
    cap.resize(daftar->size(), 0);
    const QRectF &r = (*daftar)[static_cast<size_t>(i)].batas;
    const int x0 = sel(r.left(), batasKisi.left(), lebarSel);
    const int x1 = sel(r.right(), batasKisi.left(), lebarSel);
    const int y0 = sel(r.top(), batasKisi.top(), tinggiSel);
    const int y1 = sel(r.bottom(), batasKisi.top(), tinggiSel);
    const long jumlah = static_cast<long>(x1 - x0 + 1) * (y1 - y0 + 1);
    if (jumlah > BATAS_SEL_OBJEK) {
        besar.push_back(i);
        return;
    }
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            kisi[static_cast<size_t>(y) * n + x].push_back(i);
}

void IndeksObjek::calon(const QRectF &r, std::vector<long> &keluar) const
{
    keluar.clear();
    if (!daftar || n == 0)
        return;
    if (++putaran == 0) {
        std::fill(cap.begin(), cap.end(), 0);
        putaran = 1;
    }
    const int x0 = sel(r.left(), batasKisi.left(), lebarSel);
    const int x1 = sel(r.right(), batasKisi.left(), lebarSel);
    const int y0 = sel(r.top(), batasKisi.top(), tinggiSel);
    const int y1 = sel(r.bottom(), batasKisi.top(), tinggiSel);
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            for (long i : kisi[static_cast<size_t>(y) * n + x])
                if (cap[static_cast<size_t>(i)] != putaran) {
                    cap[static_cast<size_t>(i)] = putaran;
                    if ((*daftar)[static_cast<size_t>(i)].batas.intersects(r)
                        || (*daftar)[static_cast<size_t>(i)].batas.contains(r.center())
                        || (*daftar)[static_cast<size_t>(i)].batas.width() == 0
                        || (*daftar)[static_cast<size_t>(i)].batas.height() == 0)
                        keluar.push_back(i);
                }
    for (long i : besar)
        if ((*daftar)[static_cast<size_t>(i)].batas.adjusted(-r.width(), -r.height(), r.width(), r.height())
                .contains(r.center()))
            keluar.push_back(i);
}

double IndeksObjek::jarakKe(const ObjekDatar &o, const QPointF &p, QPointF *terdekat)
{
    // Teks: jarak ke kotak batasnya
    if (!o.teks.isEmpty()) {
        const double d = jarakKotak(o.batas, p);
        if (terdekat)
            *terdekat = QPointF(std::clamp(p.x(), o.batas.left(), o.batas.right()),
                                std::clamp(p.y(), o.batas.top(), o.batas.bottom()));
        return d;
    }
    double terbaik = std::numeric_limits<double>::max();
    QPointF q, qTerbaik = p;
    const QPainterPath &j = o.jalur;
    QPointF awalSub, sebelum;
    bool punya = false;
    for (int e = 0; e < j.elementCount(); ++e) {
        const QPainterPath::Element el = j.elementAt(e);
        const QPointF t(el.x, el.y);
        if (el.isMoveTo()) {
            if (punya && o.isian) {      // tutup sub-jalur isian
                const double d = jarakSegmen(p, sebelum, awalSub, &q);
                if (d < terbaik) { terbaik = d; qTerbaik = q; }
            }
            awalSub = t;
            sebelum = t;
            punya = true;
            if (j.elementCount() == 1) {
                terbaik = std::hypot(p.x() - t.x(), p.y() - t.y());
                qTerbaik = t;
            }
            continue;
        }
        const double d = jarakSegmen(p, sebelum, t, &q);
        if (d < terbaik) { terbaik = d; qTerbaik = q; }
        sebelum = t;
    }
    if (punya && o.isian) {
        const double d = jarakSegmen(p, sebelum, awalSub, &q);
        if (d < terbaik) { terbaik = d; qTerbaik = q; }
        if (j.contains(p))
            terbaik = 0.0;           // di dalam isian
    }
    if (terdekat)
        *terdekat = qTerbaik;
    return terbaik;
}

long IndeksObjek::pilih(const QPointF &p, double tol, const Saring &terlihat) const
{
    std::vector<long> c;
    calon(QRectF(p.x() - tol, p.y() - tol, 2 * tol, 2 * tol), c);
    long hasil = -1;
    double skor = std::numeric_limits<double>::max();
    for (long i : c) {
        const ObjekDatar &o = (*daftar)[static_cast<size_t>(i)];
        if (terlihat && !terlihat(o))
            continue;
        const double d = jarakKe(o, p);
        if (d > tol)
            continue;
        // Utamakan garis daripada isian arsir/latar
        const double s = d + (o.latar ? tol * 0.9 : (o.isian && o.teks.isEmpty() ? tol * 0.5 : 0.0));
        if (s < skor) {
            skor = s;
            hasil = i;
        }
    }
    return hasil;
}

TitikTangkap IndeksObjek::tangkap(const QPointF &p, double tol, const ModeTangkap &mode,
                                  const Saring &terlihat) const
{
    TitikTangkap hasil;
    if (!mode.aktif || !daftar)
        return hasil;
    std::vector<long> c;
    calon(QRectF(p.x() - tol, p.y() - tol, 2 * tol, 2 * tol), c);
    double terbaik = tol;
    auto coba = [&](const QPointF &q, TitikTangkap::Jenis jenis, long i) {
        const double d = std::hypot(p.x() - q.x(), p.y() - q.y());
        if (d <= terbaik) {
            terbaik = d;
            hasil.jenis = jenis;
            hasil.titik = q;
            hasil.objek = i;
        }
    };
    std::vector<long> dekat;   // objek yang tepinya dekat kursor
    for (long i : c) {
        const ObjekDatar &o = (*daftar)[static_cast<size_t>(i)];
        if (o.latar || (terlihat && !terlihat(o)))
            continue;
        if (mode.ujung)
            for (const QPointF &q : o.titikUjung)
                coba(q, TitikTangkap::Jenis::Ujung, i);
        if (mode.tengah)
            for (const QPointF &q : o.titikTengah)
                coba(q, TitikTangkap::Jenis::Tengah, i);
        if (mode.pusat && o.punyaPusat)
            coba(o.pusat, TitikTangkap::Jenis::Pusat, i);
        if (mode.sisip && !o.teks.isEmpty())
            coba(o.titikTeks, TitikTangkap::Jenis::Sisip, i);
        dekat.push_back(i);
    }
    if (hasil.ada())
        return hasil;

    // Kursor di tepi lingkaran/busur: tangkap pusatnya; selain itu titik terdekat
    double dTerdekat = tol;
    for (long i : dekat) {
        const ObjekDatar &o = (*daftar)[static_cast<size_t>(i)];
        QPointF q;
        const double d = jarakKe(o, p, &q);
        if (d > tol)
            continue;
        if (mode.pusat && o.punyaPusat && o.jari > 0) {
            hasil.jenis = TitikTangkap::Jenis::Pusat;
            hasil.titik = o.pusat;
            hasil.objek = i;
            return hasil;
        }
        if (mode.terdekat && o.teks.isEmpty() && d <= dTerdekat) {
            dTerdekat = d;
            hasil.jenis = TitikTangkap::Jenis::Terdekat;
            hasil.titik = q;
            hasil.objek = i;
        }
    }
    return hasil;
}
