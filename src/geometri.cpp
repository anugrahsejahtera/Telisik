#include "geometri.h"

#include <algorithm>
#include <cmath>

namespace { constexpr double PI = GEO_PI; }

// Simpul polyline sebagai titik ujung; tengah segmen lurus sebagai titik tengah
void tangkapPolyline(Primitif &p, const std::vector<QPointF> &titik,
                     const std::vector<double> &tonjolan, bool tertutup)
{
    p.titikUjung = titik;
    const size_t n = titik.size();
    const size_t seg = tertutup ? n : (n > 0 ? n - 1 : 0);
    for (size_t i = 0; i < seg; ++i) {
        const QPointF a = titik[i], b = titik[(i + 1) % n];
        const double bl = i < tonjolan.size() ? tonjolan[i] : 0.0;
        if (std::fabs(bl) < 1e-9) {
            p.titikTengah.push_back((a + b) / 2.0);
        } else {
            // Titik tengah busur: dari tengah tali sejauh sagita, tegak lurus
            const double dx = b.x() - a.x(), dy = b.y() - a.y();
            const double tali = std::hypot(dx, dy);
            if (tali < 1e-12)
                continue;
            const double sagita = bl * tali / 2.0;
            p.titikTengah.push_back((a + b) / 2.0 + QPointF(dy / tali, -dx / tali) * sagita);
        }
    }
}

int jumlahSegmenBusur(double sapuan)
{
    // ±1 segmen tiap 5°, minimal 8
    const int n = static_cast<int>(std::ceil(std::fabs(sapuan) / (PI / 36.0)));
    return std::max(8, n);
}

// Busur berpusat c, jari-jari r, dari sudut a0 menyapu sebesar sapuan (radian, CCW positif)
void tambahBusur(QPainterPath &jalur, const QPointF &c, double r, double a0,
                 double sapuan, bool mulaiBaru)
{
    const int n = jumlahSegmenBusur(sapuan);
    for (int i = 0; i <= n; ++i) {
        const double a = a0 + sapuan * i / n;
        const QPointF p(c.x() + r * std::cos(a), c.y() + r * std::sin(a));
        if (i == 0 && mulaiBaru)
            jalur.moveTo(p);
        else
            jalur.lineTo(p);
    }
}

// Segmen polyline dengan tonjolan (bulge) dari p1 ke p2
void tambahSegmenTonjolan(QPainterPath &jalur, const QPointF &p1,
                          const QPointF &p2, double tonjolan)
{
    if (std::fabs(tonjolan) < 1e-9) {
        jalur.lineTo(p2);
        return;
    }
    const double sapuan = 4.0 * std::atan(tonjolan);       // sudut busur
    const double dx = p2.x() - p1.x();
    const double dy = p2.y() - p1.y();
    const double tali = std::hypot(dx, dy);
    if (tali < 1e-12) {
        jalur.lineTo(p2);
        return;
    }
    const double r = tali / (2.0 * std::sin(sapuan / 2.0));
    // Pusat busur: dari titik tengah tali, tegak lurus sejauh h
    const double h = r * std::cos(sapuan / 2.0);
    const QPointF tengah((p1.x() + p2.x()) / 2.0, (p1.y() + p2.y()) / 2.0);
    const QPointF normal(-dy / tali, dx / tali);
    const QPointF c = tengah + normal * h;
    const double a0 = std::atan2(p1.y() - c.y(), p1.x() - c.x());
    tambahBusur(jalur, c, std::fabs(r), a0, sapuan, false);
}

// Luas (rumus Green) dan keliling polyline bertonjolan secara tepat.
// tonjolan[i] berlaku untuk segmen titik[i] -> titik[i+1].
void ukurPolyline(const std::vector<QPointF> &titik, const std::vector<double> &tonjolan,
                  bool tertutup, double *luas, double *panjang)
{
    double a = 0.0, k = 0.0;
    const size_t n = titik.size();
    const size_t jumlahSegmen = tertutup ? n : (n > 0 ? n - 1 : 0);
    for (size_t i = 0; i < jumlahSegmen; ++i) {
        const QPointF p1 = titik[i];
        const QPointF p2 = titik[(i + 1) % n];
        const double b = i < tonjolan.size() ? tonjolan[i] : 0.0;
        const double dx = p2.x() - p1.x(), dy = p2.y() - p1.y();
        const double tali = std::hypot(dx, dy);
        if (std::fabs(b) < 1e-9 || tali < 1e-12) {
            a += p1.x() * p2.y() - p2.x() * p1.y();
            k += tali;
            continue;
        }
        const double sapuan = 4.0 * std::atan(b);
        const double r = tali / (2.0 * std::sin(sapuan / 2.0));
        const double h = r * std::cos(sapuan / 2.0);
        const QPointF c = QPointF((p1.x() + p2.x()) / 2.0, (p1.y() + p2.y()) / 2.0)
                          + QPointF(-dy / tali, dx / tali) * h;
        const double rr = std::fabs(r);
        const double t0 = std::atan2(p1.y() - c.y(), p1.x() - c.x());
        const double t1 = t0 + sapuan;
        a += rr * c.x() * (std::sin(t1) - std::sin(t0)) - rr * c.y() * (std::cos(t1) - std::cos(t0))
             + rr * rr * sapuan;
        k += rr * std::fabs(sapuan);
    }
    if (luas)
        *luas = tertutup ? std::fabs(a) / 2.0 : -1.0;
    if (panjang)
        *panjang = k;
}

void bangunUlangPolyline(Primitif &p)
{
    p.jalur = QPainterPath();
    p.titikUjung.clear();
    p.titikTengah.clear();
    if (p.simpul.empty())
        return;
    const auto &v = p.simpul;
    p.jalur.moveTo(v[0]);
    for (size_t i = 1; i < v.size(); ++i)
        tambahSegmenTonjolan(p.jalur, v[i - 1], v[i], i - 1 < p.tonjolan.size() ? p.tonjolan[i - 1] : 0.0);
    if (p.simpulTertutup && v.size() > 1)
        tambahSegmenTonjolan(p.jalur, v.back(), v[0], v.size() - 1 < p.tonjolan.size() ? p.tonjolan[v.size() - 1] : 0.0);
    p.tertutup = p.simpulTertutup && v.size() > 2;
    ukurPolyline(v, p.tonjolan, p.tertutup, &p.luas, &p.keliling);
    tangkapPolyline(p, v, p.tonjolan, p.simpulTertutup && v.size() > 1);
}
