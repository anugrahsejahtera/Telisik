#include "pembaca_drw.h"
#include "geometri.h"

#include <drw_entities.h>
#include <drw_header.h>
#include <drw_objects.h>

#include <QFont>
#include <QFontMetricsF>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

constexpr double PI = 3.14159265358979323846;

// ---------------------------------------------------------------
// Bantuan geometri
// ---------------------------------------------------------------

// Cermin sumbu X untuk entitas ber-OCS dengan ekstrusi (0,0,-1)
const QTransform &cerminX()
{
    static const QTransform t(-1, 0, 0, 1, 0, 0);
    return t;
}

// Mencerminkan jalur dan titik tangkap sebuah primitif (ekstrusi z<0)
void cerminkan(Primitif &p)
{
    const QTransform &t = cerminX();
    p.jalur = t.map(p.jalur);
    for (QPointF &q : p.titikUjung)
        q = t.map(q);
    for (QPointF &q : p.titikTengah)
        q = t.map(q);
    p.pusat = t.map(p.pusat);
    for (QPointF &q : p.simpul)
        q = t.map(q);
    for (double &b : p.tonjolan)
        b = -b;
    p.ocsCermin = true;
}


// Evaluasi kurva NURBS (algoritma de Boor) pada parameter u
QPointF evaluasiNurbs(int derajat, const std::vector<double> &simpul,
                      const std::vector<QPointF> &kendali,
                      const std::vector<double> &bobot, double u)
{
    const int n = static_cast<int>(kendali.size());
    int k = derajat;
    while (k < n - 1 && u >= simpul[static_cast<size_t>(k + 1)])
        ++k;

    std::vector<double> wx(static_cast<size_t>(derajat + 1));
    std::vector<double> wy(wx.size());
    std::vector<double> ww(wx.size());
    for (int j = 0; j <= derajat; ++j) {
        const int idx = k - derajat + j;
        const double w = bobot.empty() ? 1.0 : bobot[static_cast<size_t>(idx)];
        wx[static_cast<size_t>(j)] = kendali[static_cast<size_t>(idx)].x() * w;
        wy[static_cast<size_t>(j)] = kendali[static_cast<size_t>(idx)].y() * w;
        ww[static_cast<size_t>(j)] = w;
    }
    for (int r = 1; r <= derajat; ++r) {
        for (int j = derajat; j >= r; --j) {
            const int i = k - derajat + j;
            const double kiri = simpul[static_cast<size_t>(i)];
            const double kanan = simpul[static_cast<size_t>(i + derajat - r + 1)];
            const double alfa = (kanan - kiri) > 1e-15 ? (u - kiri) / (kanan - kiri) : 0.0;
            const size_t a = static_cast<size_t>(j);
            wx[a] = (1.0 - alfa) * wx[a - 1] + alfa * wx[a];
            wy[a] = (1.0 - alfa) * wy[a - 1] + alfa * wy[a];
            ww[a] = (1.0 - alfa) * ww[a - 1] + alfa * ww[a];
        }
    }
    const size_t d = static_cast<size_t>(derajat);
    if (std::fabs(ww[d]) < 1e-15)
        return QPointF(wx[d], wy[d]);
    return QPointF(wx[d] / ww[d], wy[d] / ww[d]);
}

// ---------------------------------------------------------------
// Bantuan teks
// ---------------------------------------------------------------

const QFont &hurufTeks()
{
    static const QFont f = [] {
        QFont h(QStringLiteral("Arial"));
        h.setPixelSize(100);
        h.setStyleStrategy(QFont::PreferOutline);
        return h;
    }();
    return f;
}

// Kode khusus TEXT: %%c (Ø), %%d (°), %%p (±), %%u/%%o (garis bawah/atas, dibuang)
QString bersihkanKodePersen(QString s)
{
    s.replace(QStringLiteral("%%c"), QStringLiteral("Ø"), Qt::CaseInsensitive);
    s.replace(QStringLiteral("%%d"), QStringLiteral("°"), Qt::CaseInsensitive);
    s.replace(QStringLiteral("%%p"), QStringLiteral("±"), Qt::CaseInsensitive);
    s.replace(QStringLiteral("%%u"), QString(), Qt::CaseInsensitive);
    s.replace(QStringLiteral("%%o"), QString(), Qt::CaseInsensitive);
    s.replace(QStringLiteral("%%%"), QStringLiteral("%"));
    return s;
}

// Membuang kode format MTEXT dan mengubah \P menjadi baris baru
QString bersihkanMText(const QString &mentah)
{
    QString hasil;
    hasil.reserve(mentah.size());
    const int n = mentah.size();
    for (int i = 0; i < n; ++i) {
        const QChar c = mentah.at(i);
        if (c == QLatin1Char('{') || c == QLatin1Char('}'))
            continue;
        if (c != QLatin1Char('\\') || i + 1 >= n) {
            hasil.append(c);
            continue;
        }
        const QChar kode = mentah.at(i + 1);
        switch (kode.toLatin1()) {
        case 'P':
        case 'X':
            hasil.append(QLatin1Char('\n'));
            ++i;
            break;
        case '~':
            hasil.append(QLatin1Char(' '));
            ++i;
            break;
        case '\\':
        case '{':
        case '}':
            hasil.append(kode);
            ++i;
            break;
        case 'L': case 'l': case 'O': case 'o': case 'K': case 'k':
            ++i;               // garis bawah/atas/coret: dibuang
            break;
        case 'S': {            // pecahan bertumpuk: \Sa^b;  ->  a/b
            int akhir = mentah.indexOf(QLatin1Char(';'), i + 2);
            if (akhir < 0)
                akhir = n;
            QString isi = mentah.mid(i + 2, akhir - (i + 2));
            isi.replace(QLatin1Char('^'), QLatin1Char('/'));
            isi.replace(QLatin1Char('#'), QLatin1Char('/'));
            hasil.append(isi);
            i = akhir;
            break;
        }
        case 'f': case 'F': case 'H': case 'W': case 'Q': case 'T':
        case 'A': case 'C': case 'c': case 'p': {
            // kode berparameter yang diakhiri titik koma
            int akhir = mentah.indexOf(QLatin1Char(';'), i + 2);
            i = (akhir < 0) ? n : akhir;
            break;
        }
        default:
            ++i;
            break;
        }
    }
    return bersihkanKodePersen(hasil);
}

// Jalur glif satu baris teks di titik (0,0) garis dasar, sumbu Y ke atas,
// tinggi huruf kapital = tinggi. Mengembalikan juga lebar baris.
QPainterPath jalurBaris(const QString &teks, double tinggi, double faktorLebar,
                        double *lebarKeluar)
{
    const QFont &f = hurufTeks();
    QFontMetricsF fm(f);
    const double kapital = fm.capHeight() > 0 ? fm.capHeight() : fm.ascent() * 0.7;
    const double skala = tinggi / kapital;
    const double fx = (faktorLebar > 0.01 ? faktorLebar : 1.0) * skala;

    QPainterPath glif;
    glif.addText(QPointF(0, 0), f, teks);
    QTransform t;
    t.scale(fx, -skala);                 // balik sumbu Y (layar -> CAD)
    if (lebarKeluar)
        *lebarKeluar = fm.horizontalAdvance(teks) * fx;
    return t.map(glif);
}

QPointF keQ(const DRW_Coord &c) { return QPointF(c.x, c.y); }

} // namespace

// =================================================================

PembacaDrw::PembacaDrw(Dokumen &dokumen) : dok(dokumen) {}

void PembacaDrw::lewati(const char *jenis)
{
    if (!blokAktif && std::strcmp(jenis, "ATTRIB") != 0)
        ++urutanEntitas;
    ++dok.jumlahEntitas;
    ++dok.jumlahDilewati;
    ++dok.jenisTerbaca[jenis];
    ++dok.jenisDilewati[jenis];
}

void PembacaDrw::simpan(Primitif &&p, const DRW_Entity &e, const char *jenis)
{
    ++dok.jumlahEntitas;
    ++dok.jenisTerbaca[jenis];
    p.lapisan = e.layer.empty() ? std::string("0") : e.layer;
    p.jenisEntitas = jenis;
    p.warna = e.color;
    p.warna24 = e.color24;
    p.handle = e.handle != DRW::NoHandle ? static_cast<std::uint32_t>(e.handle) : 0;
    if (!blokAktif) {
        if (std::strcmp(jenis, "ATTRIB") == 0) {
            p.urutan = urutanEntitas - 1;          // milik INSERT sebelumnya
            p.induk = indeksSisipanTerakhir;
        } else {
            p.urutan = urutanEntitas++;
        }
    }
    const bool sisipan = std::strcmp(jenis, "INSERT") == 0;
    if (blokAktif)
        blokAktif->isi.push_back(std::move(p));
    else if (e.space == DRW::PaperSpace)
        dok.ruangKertas.push_back(std::move(p));
    else
        dok.ruangModel.push_back(std::move(p));
    if (!blokAktif && sisipan && e.space != DRW::PaperSpace)
        indeksSisipanTerakhir = static_cast<long>(dok.ruangModel.size()) - 1;
}

// --- Tabel dan header ----------------------------------------------

void PembacaDrw::addHeader(const DRW_Header *data)
{
    if (!data)
        return;
    for (const char *kunci : {"$INSUNITS", "INSUNITS"}) {
        auto it = data->vars.find(kunci);
        if (it != data->vars.end() && it->second
            && it->second->type() == DRW_Variant::INTEGER) {
            dok.satuanSisip = it->second->content.i;
            break;
        }
    }
}

void PembacaDrw::addLayer(const DRW_Layer &data)
{
    Lapisan l;
    l.nama = data.name;
    l.warna = std::abs(data.color);
    l.warna24 = data.color24;
    l.padam = data.color < 0;
    l.beku = (data.flags & 0x01) != 0;
    dok.lapisan[hurufBesar(data.name)] = l;
}

// --- Blok ----------------------------------------------------------

void PembacaDrw::addBlock(const DRW_Block &data)
{
    std::string kunci = hurufBesar(data.name);
    // Isi ruang model/kertas tidak diperlakukan sebagai blok biasa
    if (kunci.rfind("*MODEL_SPACE", 0) == 0 || kunci.rfind("*PAPER_SPACE", 0) == 0) {
        blokAktif = nullptr;
        return;
    }
    // Di berkas DWG, blok anonim (*U, *D, *E, *X) tersimpan tanpa nomor
    // sehingga namanya tidak unik: beri kunci unik berbasis handle.
    const std::uint32_t handleRekaman =
        data.parentHandle != DRW::NoHandle ? data.parentHandle : data.handle;
    if (!kunci.empty() && kunci[0] == '*' && handleRekaman != DRW::NoHandle
        && dok.blok.count(kunci))
        kunci += "#" + std::to_string(handleRekaman);
    else if (!kunci.empty() && kunci[0] == '*' && handleRekaman != DRW::NoHandle
             && kunci.size() <= 2)
        kunci += "#" + std::to_string(handleRekaman);
    if (data.parentHandle != DRW::NoHandle)
        dok.blokPerHandle[data.parentHandle] = kunci;
    if (data.handle != DRW::NoHandle)
        dok.blokPerHandle[data.handle] = kunci;
    Blok &b = dok.blok[kunci];
    b.nama = data.name;
    if ((data.flags & 0x04) || !data.xrefPath.empty())
        dok.blokXref[data.name] = data.xrefPath;
    b.titikDasar = keQ(data.basePoint);
    b.isi.clear();
    blokAktif = &b;
}

void PembacaDrw::endBlock()
{
    blokAktif = nullptr;
}

// --- Entitas dasar -------------------------------------------------

void PembacaDrw::addLine(const DRW_Line &data)
{
    Primitif p;
    p.jalur.moveTo(keQ(data.basePoint));
    p.jalur.lineTo(keQ(data.secPoint));
    p.keliling = std::hypot(data.secPoint.x - data.basePoint.x, data.secPoint.y - data.basePoint.y);
    p.titikUjung = {keQ(data.basePoint), keQ(data.secPoint)};
    p.simpul = {keQ(data.basePoint), keQ(data.secPoint)};
    p.titikTengah = {(keQ(data.basePoint) + keQ(data.secPoint)) / 2.0};
    p.punyaTitikAsli = true;
    p.titikAsli = QPointF(data.basePoint.x, data.basePoint.y);
    simpan(std::move(p), data, "LINE");
}

void PembacaDrw::addArc(const DRW_Arc &data)
{
    double sapuan = data.endangle - data.staangle;
    while (sapuan <= 0)
        sapuan += 2 * PI;
    Primitif p;
    tambahBusur(p.jalur, keQ(data.basePoint), data.radious, data.staangle, sapuan, true);
    p.keliling = data.radious * sapuan;
    {
        const QPointF c = keQ(data.basePoint);
        const double r = data.radious;
        auto titikPada = [&](double a) { return QPointF(c.x() + r * std::cos(a), c.y() + r * std::sin(a)); };
        p.titikUjung = {titikPada(data.staangle), titikPada(data.staangle + sapuan)};
        p.titikTengah = {titikPada(data.staangle + sapuan / 2.0)};
        p.punyaPusat = true;
        p.pusat = c;
        p.jari = r;
        p.sapuan = sapuan;
    }
    if (data.extPoint.z < 0)
        cerminkan(p);
    p.punyaTitikAsli = true;
    p.titikAsli = QPointF(data.basePoint.x, data.basePoint.y);
    simpan(std::move(p), data, "ARC");
}

void PembacaDrw::addCircle(const DRW_Circle &data)
{
    Primitif p;
    tambahBusur(p.jalur, keQ(data.basePoint), data.radious, 0.0, 2 * PI, true);
    p.jalur.closeSubpath();
    p.tertutup = true;
    p.luas = PI * data.radious * data.radious;
    p.keliling = 2 * PI * data.radious;
    p.punyaPusat = true;
    p.pusat = keQ(data.basePoint);
    p.jari = data.radious;
    p.sapuan = 2 * PI;
    {
        const QPointF c = p.pusat;
        const double r = data.radious;
        p.titikUjung = {c + QPointF(r, 0), c + QPointF(0, r), c + QPointF(-r, 0), c + QPointF(0, -r)};
    }
    if (data.extPoint.z < 0)
        cerminkan(p);
    p.punyaTitikAsli = true;
    p.titikAsli = QPointF(data.basePoint.x, data.basePoint.y);
    simpan(std::move(p), data, "CIRCLE");
}

void PembacaDrw::addEllipse(const DRW_Ellipse &data)
{
    const QPointF c = keQ(data.basePoint);
    const QPointF a = keQ(data.secPoint);                 // sumbu mayor (vektor)
    const QPointF b(-a.y() * data.ratio, a.x() * data.ratio); // sumbu minor
    double t0 = data.staparam;
    double t1 = data.endparam;
    if (std::fabs(t1 - t0) < 1e-9 || std::fabs(t1 - t0 - 2 * PI) < 1e-9) {
        t0 = 0.0;
        t1 = 2 * PI;
    }
    while (t1 <= t0)
        t1 += 2 * PI;
    const int n = jumlahSegmenBusur(t1 - t0);
    Primitif p;
    if (std::fabs(t1 - t0 - 2 * PI) < 1e-9) {
        const double sa = std::hypot(a.x(), a.y()), sb = sa * std::fabs(data.ratio);
        const double hh = ((sa - sb) * (sa - sb)) / ((sa + sb) * (sa + sb));
        p.tertutup = true;
        p.luas = PI * sa * sb;
        p.keliling = PI * (sa + sb) * (1 + 3 * hh / (10 + std::sqrt(4 - 3 * hh)));
    }
    for (int i = 0; i <= n; ++i) {
        const double t = t0 + (t1 - t0) * i / n;
        const QPointF q = c + a * std::cos(t) + b * std::sin(t);
        if (i == 0)
            p.jalur.moveTo(q);
        else
            p.jalur.lineTo(q);
    }
    p.punyaPusat = true;
    p.pusat = c;
    p.punyaTitikAsli = true;
    p.titikAsli = QPointF(data.basePoint.x, data.basePoint.y);
    simpan(std::move(p), data, "ELLIPSE");
}

void PembacaDrw::addLWPolyline(const DRW_LWPolyline &data)
{
    const auto &v = data.vertlist;
    if (v.empty()) {
        lewati("LWPOLYLINE");
        return;
    }
    const bool tertutup = (data.flags & 0x01) != 0;
    Primitif p;
    p.jalur.moveTo(v[0]->x, v[0]->y);
    for (size_t i = 1; i < v.size(); ++i)
        tambahSegmenTonjolan(p.jalur, QPointF(v[i - 1]->x, v[i - 1]->y),
                             QPointF(v[i]->x, v[i]->y), v[i - 1]->bulge);
    if (tertutup && v.size() > 1)
        tambahSegmenTonjolan(p.jalur, QPointF(v.back()->x, v.back()->y),
                             QPointF(v[0]->x, v[0]->y), v.back()->bulge);
    {
        std::vector<QPointF> titik;
        std::vector<double> tonjolan;
        for (const auto &vx : v) {
            titik.emplace_back(vx->x, vx->y);
            tonjolan.push_back(vx->bulge);
        }
        p.tertutup = tertutup && v.size() > 2;
        ukurPolyline(titik, tonjolan, p.tertutup, &p.luas, &p.keliling);
        tangkapPolyline(p, titik, tonjolan, tertutup && v.size() > 1);
        p.simpul = titik;
        p.tonjolan = tonjolan;
        p.simpulTertutup = tertutup;
    }
    if (data.extPoint.z < 0)
        cerminkan(p);
    p.punyaTitikAsli = true;
    p.titikAsli = QPointF(v[0]->x, v[0]->y);
    simpan(std::move(p), data, "LWPOLYLINE");
}

void PembacaDrw::addPolyline(const DRW_Polyline &data)
{
    const auto &v = data.vertlist;
    if (v.empty()) {
        lewati("POLYLINE");
        return;
    }
    Primitif p;
    const bool polyface = (data.flags & 64) != 0;
    const bool jaring = (data.flags & 16) != 0;

    if (polyface) {
        // Titik lokasi (flag 64) dan rekaman muka (flag 128) dengan indeks 1-basis
        std::vector<QPointF> titik;
        for (const auto &vx : v)
            if ((vx->flags & 128) == 0 || (vx->flags & 64) != 0)
                titik.push_back(keQ(vx->basePoint));
        for (const auto &vx : v) {
            if ((vx->flags & 128) == 0 || (vx->flags & 64) != 0)
                continue;
            const int idx[4] = {vx->vindex1, vx->vindex2, vx->vindex3, vx->vindex4};
            for (int s = 0; s < 4; ++s) {
                const int a = idx[s];
                const int b = idx[(s + 1) % 4] != 0 ? idx[(s + 1) % 4] : idx[0];
                if (a <= 0 || b == 0)       // indeks negatif = sisi tak terlihat
                    continue;
                const size_t ia = static_cast<size_t>(std::abs(a) - 1);
                const size_t ib = static_cast<size_t>(std::abs(b) - 1);
                if (ia < titik.size() && ib < titik.size()) {
                    p.jalur.moveTo(titik[ia]);
                    p.jalur.lineTo(titik[ib]);
                }
            }
        }
    } else {
        const bool tertutup = (data.flags & 0x01) != 0;
        p.jalur.moveTo(keQ(v[0]->basePoint));
        for (size_t i = 1; i < v.size(); ++i)
            tambahSegmenTonjolan(p.jalur, keQ(v[i - 1]->basePoint),
                                 keQ(v[i]->basePoint), jaring ? 0.0 : v[i - 1]->bulge);
        if (tertutup && v.size() > 1)
            tambahSegmenTonjolan(p.jalur, keQ(v.back()->basePoint),
                                 keQ(v[0]->basePoint), jaring ? 0.0 : v.back()->bulge);
        if (!jaring) {
            std::vector<QPointF> titik;
            std::vector<double> tonjolan;
            for (const auto &vx : v) {
                titik.push_back(keQ(vx->basePoint));
                tonjolan.push_back(vx->bulge);
            }
            p.tertutup = tertutup && v.size() > 2;
            ukurPolyline(titik, tonjolan, p.tertutup, &p.luas, &p.keliling);
            tangkapPolyline(p, titik, tonjolan, tertutup && v.size() > 1);
        }
    }

    const bool polyline3d = (data.flags & 8) != 0;
    if (!polyline3d && !polyface && !jaring && data.extPoint.z < 0)
        cerminkan(p);
    p.punyaTitikAsli = true;
    p.titikAsli = QPointF(data.basePoint.x, data.basePoint.y);
    simpan(std::move(p), data, "POLYLINE");
}

void PembacaDrw::addSpline(const DRW_Spline *data)
{
    if (!data) {
        lewati("SPLINE");
        return;
    }
    Primitif p;
    std::vector<QPointF> kendali;
    for (const auto &c : data->controllist)
        if (c)
            kendali.emplace_back(c->x, c->y);

    const int derajat = data->degree;
    const size_t perluSimpul = kendali.size() + static_cast<size_t>(derajat) + 1;
    const bool nurbsSah = derajat >= 1 && kendali.size() > static_cast<size_t>(derajat)
                          && data->knotslist.size() == perluSimpul
                          && (data->weightlist.empty()
                              || data->weightlist.size() == kendali.size());

    if (nurbsSah) {
        const auto &s = data->knotslist;
        const double u0 = s[static_cast<size_t>(derajat)];
        const double u1 = s[kendali.size()];
        const int n = std::max(32, static_cast<int>(kendali.size()) * 8);
        for (int i = 0; i <= n; ++i) {
            double u = u0 + (u1 - u0) * i / n;
            if (i == n)
                u = u1 - (u1 - u0) * 1e-9;
            const QPointF q = evaluasiNurbs(derajat, s, kendali, data->weightlist, u);
            if (i == 0)
                p.jalur.moveTo(q);
            else
                p.jalur.lineTo(q);
        }
    } else {
        // Cadangan: kurva halus Catmull-Rom melalui titik pas (fit);
        // bila tidak ada, garis penghubung titik kendali
        std::vector<QPointF> titik;
        for (const auto &c : data->fitlist)
            if (c)
                titik.emplace_back(c->x, c->y);
        const bool halus = titik.size() >= 3;
        if (titik.empty())
            titik = kendali;
        if (titik.size() < 2) {
            lewati("SPLINE");
            return;
        }
        p.jalur.moveTo(titik[0]);
        if (!halus) {
            for (size_t i = 1; i < titik.size(); ++i)
                p.jalur.lineTo(titik[i]);
        } else {
            const size_t n = titik.size();
            for (size_t i = 0; i + 1 < n; ++i) {
                const QPointF p0 = titik[i == 0 ? 0 : i - 1];
                const QPointF p1 = titik[i];
                const QPointF p2 = titik[i + 1];
                const QPointF p3 = titik[i + 2 < n ? i + 2 : n - 1];
                for (int k = 1; k <= 16; ++k) {
                    const double t = k / 16.0, t2 = t * t, t3 = t2 * t;
                    const QPointF q = 0.5 * ((2.0 * p1) + (-p0 + p2) * t
                                             + (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * t2
                                             + (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * t3);
                    p.jalur.lineTo(q);
                }
            }
        }
    }
    p.punyaTitikAsli = true;
    if (!data->controllist.empty() && data->controllist[0])
        p.titikAsli = QPointF(data->controllist[0]->x, data->controllist[0]->y);
    else if (!data->fitlist.empty() && data->fitlist[0])
        p.titikAsli = QPointF(data->fitlist[0]->x, data->fitlist[0]->y);
    else
        p.punyaTitikAsli = false;
    simpan(std::move(p), *data, "SPLINE");
}

void PembacaDrw::addInsert(const DRW_Insert &data)
{
    const std::string kunci = hurufBesar(data.name);

    // Titik dasar blok diterapkan saat perataan (blok bisa terbaca
    // sesudah INSERT-nya pada sebagian berkas DWG)
    Primitif p;
    p.jenis = Primitif::Jenis::Sisipan;
    p.namaBlok = kunci;
    p.handleBlok = data.blockRecH.ref;
    const double sx = std::fabs(data.xscale) < 1e-12 ? 1.0 : data.xscale;
    const double sy = std::fabs(data.yscale) < 1e-12 ? 1.0 : data.yscale;
    p.transformasi = QTransform::fromScale(sx, sy)
                     * QTransform().rotateRadians(data.angle)
                     * QTransform::fromTranslate(data.basePoint.x, data.basePoint.y);
    p.sudut = data.angle;
    p.jumlahKolom = std::max(1, data.colcount);
    p.jumlahBaris = std::max(1, data.rowcount);
    p.jarakKolom = data.colspace;
    p.jarakBaris = data.rowspace;
    p.cerminOcs = data.extPoint.z < 0;
    p.punyaTitikAsli = true;
    p.titikAsli = QPointF(data.basePoint.x, data.basePoint.y);
    simpan(std::move(p), data, "INSERT");

    // Atribut blok (koordinat sudah di ruang induk)
    for (const auto &atr : data.attlist) {
        if (!atr || (atr->attribFlags & 0x01))
            continue;
        tambahTeks(*atr, atr->extPoint.z < 0, "ATTRIB");
    }
}

void PembacaDrw::addTrace(const DRW_Trace &data)
{
    const char *jenis = (data.eType == DRW::SOLID) ? "SOLID" : "TRACE";
    Primitif p;
    p.jenis = Primitif::Jenis::Isian;
    p.jalur.moveTo(keQ(data.basePoint));
    p.jalur.lineTo(keQ(data.secPoint));
    p.jalur.lineTo(keQ(data.fourPoint));
    p.jalur.lineTo(keQ(data.thirdPoint));
    p.jalur.closeSubpath();
    if (data.extPoint.z < 0)
        cerminkan(p);
    p.punyaTitikAsli = true;
    p.titikAsli = QPointF(data.basePoint.x, data.basePoint.y);
    simpan(std::move(p), data, jenis);
}

void PembacaDrw::addSolid(const DRW_Solid &data)
{
    addTrace(data);
}

void PembacaDrw::add3dFace(const DRW_3Dface &data)
{
    Primitif p;
    p.jalur.moveTo(keQ(data.basePoint));
    p.jalur.lineTo(keQ(data.secPoint));
    p.jalur.lineTo(keQ(data.thirdPoint));
    p.jalur.lineTo(keQ(data.fourPoint));
    p.jalur.closeSubpath();
    p.punyaTitikAsli = true;
    p.titikAsli = QPointF(data.basePoint.x, data.basePoint.y);
    simpan(std::move(p), data, "3DFACE");
}

// --- Teks ----------------------------------------------------------

void PembacaDrw::tambahTeks(const DRW_Text &t, bool cerminOcs, const char *jenis)
{
    const QString isi = bersihkanKodePersen(QString::fromStdString(t.text));
    if (isi.trimmed().isEmpty() || t.height <= 0) {
        lewati(jenis);
        return;
    }
    double lebar = 0.0;
    const QPainterPath glif = jalurBaris(isi, t.height, t.widthscale, &lebar);

    // Pergeseran rata horizontal/vertikal
    double dx = 0.0, dy = 0.0;
    switch (t.alignH) {
    case DRW_Text::HCenter:
    case DRW_Text::HMiddle:
        dx = -lebar / 2.0;
        break;
    case DRW_Text::HRight:
        dx = -lebar;
        break;
    default:
        break;
    }
    if (t.alignH == DRW_Text::HMiddle) {
        dy = -t.height / 2.0;
    } else {
        switch (t.alignV) {
        case DRW_Text::VMiddle: dy = -t.height / 2.0; break;
        case DRW_Text::VTop:    dy = -t.height;       break;
        case DRW_Text::VBottom: dy = t.height * 0.3;  break;
        default: break;
        }
    }

    const bool pakaiTitikKedua =
        !(t.alignH == DRW_Text::HLeft && t.alignV == DRW_Text::VBaseLine)
        && t.alignH != DRW_Text::HAligned && t.alignH != DRW_Text::HFit;
    const QPointF sisip = pakaiTitikKedua ? keQ(t.secPoint) : keQ(t.basePoint);

    QTransform tr = QTransform::fromTranslate(dx, dy)
                    * QTransform().rotate(t.angle)
                    * QTransform::fromTranslate(sisip.x(), sisip.y());
    if (cerminOcs)
        tr = tr * cerminX();

    Primitif p;
    p.jenis = Primitif::Jenis::Isian;
    p.jalur = tr.map(glif);
    p.teks = isi;
    p.titikTeks = cerminOcs ? QPointF(-sisip.x(), sisip.y()) : sisip;
    p.ocsCermin = cerminOcs;
    p.punyaTitikAsli = true;
    p.titikAsli = QPointF(t.basePoint.x, t.basePoint.y);
    simpan(std::move(p), t, jenis);
}

void PembacaDrw::addText(const DRW_Text &data)
{
    tambahTeks(data, data.extPoint.z < 0, "TEXT");
}

void PembacaDrw::addMText(const DRW_MText &data)
{
    const DRW_MText &salinan = data;
    // Arah sumbu X teks (kode 11) bila ada; selain itu sudut (derajat)
    double sudut = salinan.angle;
    if (std::hypot(salinan.secPoint.x, salinan.secPoint.y) > 1e-12)
        sudut = std::atan2(salinan.secPoint.y, salinan.secPoint.x) * 180.0 / PI;

    const QStringList baris = bersihkanMText(QString::fromStdString(salinan.text))
                                  .split(QLatin1Char('\n'));
    const double h = salinan.height;
    if (h <= 0 || baris.join(QString()).trimmed().isEmpty()) {
        lewati("MTEXT");
        return;
    }
    const double antarBaris = h * (5.0 / 3.0) * (salinan.interlin > 0 ? salinan.interlin : 1.0);
    const double tinggiTotal = h + antarBaris * (baris.size() - 1);

    // Titik kaitan 1–9: baris atas/tengah/bawah, kolom kiri/tengah/kanan
    const int kaitan = std::clamp(salinan.textgen, 1, 9);
    const int kolom = (kaitan - 1) % 3;     // 0 kiri, 1 tengah, 2 kanan
    const int lajur = (kaitan - 1) / 3;     // 0 atas, 1 tengah, 2 bawah
    const double geserAtas = (lajur == 0) ? 0.0 : (lajur == 1 ? tinggiTotal / 2.0 : tinggiTotal);

    QPainterPath semua;
    for (int i = 0; i < baris.size(); ++i) {
        if (baris[i].trimmed().isEmpty())
            continue;
        double lebar = 0.0;
        QPainterPath g = jalurBaris(baris[i], h, 1.0, &lebar);
        const double dx = (kolom == 0) ? 0.0 : (kolom == 1 ? -lebar / 2.0 : -lebar);
        const double dy = geserAtas - h - antarBaris * i;
        semua.addPath(QTransform::fromTranslate(dx, dy).map(g));
    }

    QTransform tr = QTransform().rotate(sudut)
                    * QTransform::fromTranslate(salinan.basePoint.x, salinan.basePoint.y);
    if (salinan.extPoint.z < 0)
        tr = tr * cerminX();

    Primitif p;
    p.jenis = Primitif::Jenis::Isian;
    p.jalur = tr.map(semua);
    p.teks = baris.join(QLatin1Char(' ')).simplified();
    p.titikTeks = QPointF(salinan.basePoint.x, salinan.basePoint.y);
    if (salinan.extPoint.z < 0) {
        p.titikTeks.setX(-p.titikTeks.x());
        p.ocsCermin = true;
    }
    p.punyaTitikAsli = true;
    p.titikAsli = QPointF(data.basePoint.x, data.basePoint.y);
    simpan(std::move(p), data, "MTEXT");
}

// --- Dimensi dan leader --------------------------------------------

namespace {
// Membaca handle blok dimensi (anggota terlindung) tanpa mengubah libdxfrw
struct AksesDimensi : DRW_Dimension {
    static std::uint32_t handleBlok(const DRW_Dimension *d)
    {
        return (d->*(&AksesDimensi::blockH)).ref;
    }
};
} // namespace

void PembacaDrw::tambahDimensi(const DRW_Dimension *d)
{
    if (!d) {
        lewati("DIMENSION");
        return;
    }
    // Tampilan dimensi tersimpan sebagai blok anonim (*D...) dalam WCS
    const std::string nama = const_cast<DRW_Dimension *>(d)->getName();
    if (nama.empty() && AksesDimensi::handleBlok(d) == 0) {
        lewati("DIMENSION");
        return;
    }
    Primitif p;
    p.jenis = Primitif::Jenis::Sisipan;
    p.namaBlok = hurufBesar(nama);
    p.handleBlok = AksesDimensi::handleBlok(d);
    p.punyaTitikAsli = true;
    p.titikAsli = QPointF(d->getDefPoint().x, d->getDefPoint().y);
    simpan(std::move(p), *d, "DIMENSION");
}

void PembacaDrw::addDimAlign(const DRW_DimAligned *data) { tambahDimensi(data); }
void PembacaDrw::addDimLinear(const DRW_DimLinear *data) { tambahDimensi(data); }
void PembacaDrw::addDimRadial(const DRW_DimRadial *data) { tambahDimensi(data); }
void PembacaDrw::addDimDiametric(const DRW_DimDiametric *data) { tambahDimensi(data); }
void PembacaDrw::addDimAngular(const DRW_DimAngular *data) { tambahDimensi(data); }
void PembacaDrw::addDimAngular3P(const DRW_DimAngular3p *data) { tambahDimensi(data); }
void PembacaDrw::addDimOrdinate(const DRW_DimOrdinate *data) { tambahDimensi(data); }
void PembacaDrw::addDimArc(const DRW_DimArc *data) { tambahDimensi(data); }

void PembacaDrw::addLeader(const DRW_Leader *data)
{
    if (!data || data->vertexlist.size() < 2) {
        lewati("LEADER");
        return;
    }
    Primitif p;
    bool pertama = true;
    for (const auto &v : data->vertexlist) {
        if (!v)
            continue;
        if (pertama)
            p.jalur.moveTo(v->x, v->y);
        else
            p.jalur.lineTo(v->x, v->y);
        pertama = false;
    }
    for (const auto &v : data->vertexlist)
        if (v) {
            p.punyaTitikAsli = true;
            p.titikAsli = QPointF(v->x, v->y);
            break;
        }
    simpan(std::move(p), *data, "LEADER");
}

// --- Multiline (MLINE) ---------------------------------------------

void PembacaDrw::addMLine(const DRW_MLine *data)
{
    if (!data || data->vertlist.size() < 2) {
        lewati("MLINE");
        return;
    }
    // Setiap elemen garis sejajar = titik dasar + arah miter × parameter pertama
    size_t jumlahElemen = 0;
    for (const auto &v : data->vertlist)
        jumlahElemen = std::max(jumlahElemen, v.segParms.size());
    if (jumlahElemen == 0)
        jumlahElemen = 1;
    const bool tertutup = (data->openClosed & 0x02) != 0;

    Primitif p;
    for (size_t k = 0; k < jumlahElemen; ++k) {
        std::vector<QPointF> titik;
        for (const auto &v : data->vertlist) {
            double geser = 0.0;
            if (k < v.segParms.size() && !v.segParms[k].empty())
                geser = v.segParms[k][0];
            titik.emplace_back(v.position.x + v.miterDir.x * geser,
                               v.position.y + v.miterDir.y * geser);
        }
        p.jalur.moveTo(titik[0]);
        for (size_t i = 1; i < titik.size(); ++i)
            p.jalur.lineTo(titik[i]);
        if (tertutup)
            p.jalur.lineTo(titik[0]);
    }
    p.punyaTitikAsli = true;
    p.titikAsli = QPointF(data->basePoint.x, data->basePoint.y);
    simpan(std::move(p), *data, "MLINE");
}

// --- Arsir (HATCH) -------------------------------------------------

namespace {

// Membangun batas arsir sebagai sub-jalur tertutup
QPainterPath batasArsir(const DRW_Hatch &h)
{
    QPainterPath batas;
    batas.setFillRule(Qt::OddEvenFill);
    for (const auto &loop : h.looplist) {
        if (!loop)
            continue;
        QPainterPath sub;
        bool awal = true;
        auto sambung = [&](const QPointF &q) {
            if (awal) {
                sub.moveTo(q);
                awal = false;
            } else {
                sub.lineTo(q);
            }
        };
        for (const auto &obj : loop->objlist) {
            if (!obj)
                continue;
            if (auto *lw = dynamic_cast<DRW_LWPolyline *>(obj.get())) {
                const auto &v = lw->vertlist;
                if (v.empty())
                    continue;
                sambung(QPointF(v[0]->x, v[0]->y));
                for (size_t i = 1; i < v.size(); ++i)
                    tambahSegmenTonjolan(sub, QPointF(v[i - 1]->x, v[i - 1]->y),
                                         QPointF(v[i]->x, v[i]->y), v[i - 1]->bulge);
                if (v.size() > 1)
                    tambahSegmenTonjolan(sub, QPointF(v.back()->x, v.back()->y),
                                         QPointF(v[0]->x, v[0]->y), v.back()->bulge);
            } else if (auto *busur = dynamic_cast<DRW_Arc *>(obj.get())) {
                double a0 = busur->staangle, a1 = busur->endangle;
                double sapuan;
                if (busur->isccw) {
                    sapuan = a1 - a0;
                    while (sapuan <= 0) sapuan += 2 * PI;
                } else {
                    a0 = -a0;
                    a1 = -a1;
                    sapuan = a1 - a0;
                    while (sapuan >= 0) sapuan -= 2 * PI;
                }
                const int n = jumlahSegmenBusur(sapuan);
                for (int i = 0; i <= n; ++i) {
                    const double a = a0 + sapuan * i / n;
                    sambung(QPointF(busur->basePoint.x + busur->radious * std::cos(a),
                                    busur->basePoint.y + busur->radious * std::sin(a)));
                }
            } else if (auto *el = dynamic_cast<DRW_Ellipse *>(obj.get())) {
                const QPointF c(el->basePoint.x, el->basePoint.y);
                const QPointF a(el->secPoint.x, el->secPoint.y);
                const QPointF b(-a.y() * el->ratio, a.x() * el->ratio);
                double t0 = el->staparam, t1 = el->endparam, sapuan;
                if (el->isccw) {
                    sapuan = t1 - t0;
                    while (sapuan <= 0) sapuan += 2 * PI;
                } else {
                    t0 = -t0;
                    t1 = -t1;
                    sapuan = t1 - t0;
                    while (sapuan >= 0) sapuan -= 2 * PI;
                }
                const int n = jumlahSegmenBusur(sapuan);
                for (int i = 0; i <= n; ++i) {
                    const double t = t0 + sapuan * i / n;
                    sambung(c + a * std::cos(t) + b * std::sin(t));
                }
            } else if (auto *gs = dynamic_cast<DRW_Line *>(obj.get())) {
                sambung(QPointF(gs->basePoint.x, gs->basePoint.y));
                sambung(QPointF(gs->secPoint.x, gs->secPoint.y));
            } else if (auto *sp = dynamic_cast<DRW_Spline *>(obj.get())) {
                const auto &daftar = sp->fitlist.empty() ? sp->controllist : sp->fitlist;
                for (const auto &c : daftar)
                    if (c)
                        sambung(QPointF(c->x, c->y));
            }
        }
        if (!awal) {
            sub.closeSubpath();
            batas.addPath(sub);
        }
    }
    return batas;
}

// Garis-garis pola arsir yang dipotong oleh batas (aturan genap-ganjil)
QPainterPath polaArsir(const DRW_Hatch &h, const QPainterPath &batas, bool *terlaluRapat)
{
    QPainterPath hasil;
    *terlaluRapat = false;
    const QList<QPolygonF> poligon = batas.toSubpathPolygons();
    const QRectF kotak = batas.boundingRect();
    if (poligon.isEmpty() || kotak.isEmpty())
        return hasil;
    const QPointF sudut[4] = {kotak.topLeft(), kotak.topRight(), kotak.bottomLeft(),
                              kotak.bottomRight()};

    constexpr long BATAS_GARIS = 20000;   // cegah arsir terlalu rapat membebani
    long jumlahGaris = 0;

    for (const auto &pl : h.patternLines) {
        const double a = pl.angle * PI / 180.0;
        const QPointF d(std::cos(a), std::sin(a));
        const QPointF n(-d.y(), d.x());
        const QPointF dasar(pl.baseX, pl.baseY);
        const QPointF geser(pl.offsetX, pl.offsetY);
        const double jarak = geser.x() * n.x() + geser.y() * n.y();
        if (std::fabs(jarak) < 1e-9)
            continue;
        const double geserSepanjang = geser.x() * d.x() + geser.y() * d.y();

        // Rentang indeks garis yang menyentuh kotak batas
        double sMin = 1e300, sMax = -1e300;
        for (const QPointF &c : sudut) {
            const QPointF r = c - dasar;
            const double sv = r.x() * n.x() + r.y() * n.y();
            sMin = std::min(sMin, sv);
            sMax = std::max(sMax, sv);
        }
        long k0 = static_cast<long>(std::floor(std::min(sMin, sMax) / std::fabs(jarak)));
        long k1 = static_cast<long>(std::ceil(std::max(sMin, sMax) / std::fabs(jarak)));
        if (jarak < 0) {
            std::swap(k0, k1);
            k0 = -k0;
            k1 = -k1;
            if (k0 > k1) std::swap(k0, k1);
        }
        if (k1 - k0 > BATAS_GARIS || jumlahGaris + (k1 - k0) > BATAS_GARIS * 3) {
            *terlaluRapat = true;
            return QPainterPath();
        }

        double periode = 0.0;
        for (double v : pl.dashList)
            periode += std::fabs(v);

        for (long k = k0; k <= k1; ++k) {
            ++jumlahGaris;
            const QPointF asal = dasar + geser * static_cast<double>(k);
            // Perpotongan garis asal + t·d dengan semua tepi poligon
            std::vector<double> ts;
            for (const QPolygonF &pg : poligon) {
                const int m = pg.size();
                for (int i = 0; i < m; ++i) {
                    const QPointF p1 = pg[i];
                    const QPointF p2 = pg[(i + 1) % m];
                    const double s1 = (p1.x() - asal.x()) * n.x() + (p1.y() - asal.y()) * n.y();
                    const double s2 = (p2.x() - asal.x()) * n.x() + (p2.y() - asal.y()) * n.y();
                    if ((s1 > 0) == (s2 > 0) || s1 == s2)
                        continue;
                    const double u = s1 / (s1 - s2);
                    const QPointF q = p1 + (p2 - p1) * u;
                    ts.push_back((q.x() - asal.x()) * d.x() + (q.y() - asal.y()) * d.y());
                }
            }
            if (ts.size() < 2)
                continue;
            std::sort(ts.begin(), ts.end());
            for (size_t i = 0; i + 1 < ts.size(); i += 2) {
                const double t1 = ts[i], t2 = ts[i + 1];
                if (pl.dashList.empty() || periode < 1e-12) {
                    hasil.moveTo(asal + d * t1);
                    hasil.lineTo(asal + d * t2);
                    continue;
                }
                // Pola putus-putus: fase dihitung dari titik asal tiap garis
                const double fase0 = std::fmod(k * geserSepanjang, periode);
                double t = std::floor((t1 + fase0) / periode) * periode - fase0;
                long batasLangkah = 4000;
                while (t < t2 && batasLangkah-- > 0) {
                    for (double v : pl.dashList) {
                        const double panjang = std::fabs(v);
                        const double a1 = t, a2 = t + panjang;
                        if (v >= 0) {
                            const double s1 = std::max(a1, t1), s2 = std::min(a2, t2);
                            if (v == 0 && a1 >= t1 && a1 <= t2) {      // titik
                                const double e = std::max(1e-3, periode * 0.02);
                                hasil.moveTo(asal + d * a1);
                                hasil.lineTo(asal + d * (a1 + e));
                            } else if (s2 > s1) {
                                hasil.moveTo(asal + d * s1);
                                hasil.lineTo(asal + d * s2);
                            }
                        }
                        t = a2;
                        if (t >= t2)
                            break;
                    }
                }
            }
        }
    }
    return hasil;
}

} // namespace

void PembacaDrw::addHatch(const DRW_Hatch *data)
{
    if (!data) {
        lewati("HATCH");
        return;
    }
    QPainterPath batas = batasArsir(*data);
    if (batas.isEmpty()) {
        lewati("HATCH");
        return;
    }
    const bool cermin = data->extPoint.z < 0;

    Primitif p;
    if (data->solid || data->isGradient || hurufBesar(data->name) == "SOLID") {
        p.jenis = Primitif::Jenis::Isian;
        p.latar = true;
        p.jalur = batas;
        p.jalur.setFillRule(Qt::OddEvenFill);
    } else {
        bool rapat = false;
        p.jalur = polaArsir(*data, batas, &rapat);
        if (rapat || p.jalur.isEmpty()) {
            // Pola terlalu rapat atau tanpa data pola: tampilkan garis batasnya
            p.jalur = batas;
        }
    }
    // Luas arsir: sub-batas di dalam jumlah ganjil batas lain dihitung sebagai lubang
    {
        const QList<QPolygonF> pg = batas.toSubpathPolygons();
        double total = 0.0;
        for (int i = 0; i < pg.size(); ++i) {
            double a = 0.0;
            const QPolygonF &q = pg[i];
            for (int j = 0; j < q.size(); ++j) {
                const QPointF &u = q[j], &w = q[(j + 1) % q.size()];
                a += u.x() * w.y() - w.x() * u.y();
            }
            a = std::fabs(a) / 2.0;
            int di = 0;
            for (int j = 0; j < pg.size(); ++j)
                if (j != i && !q.isEmpty() && pg[j].containsPoint(q.first(), Qt::OddEvenFill))
                    ++di;
            total += (di % 2 == 0) ? a : -a;
        }
        p.tertutup = true;
        p.luas = std::fabs(total);
    }
    if (cermin)
        cerminkan(p);
    p.punyaTitikAsli = true;
    p.titikAsli = QPointF(data->basePoint.x, data->basePoint.y);
    simpan(std::move(p), *data, "HATCH");
}

QPainterPath jalurTeksSatuBaris(const QString &teks, double tinggi, double faktorLebar, double *lebarKeluar)
{
    return jalurBaris(teks, tinggi, faktorLebar, lebarKeluar);
}
