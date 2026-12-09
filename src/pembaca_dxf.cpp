#include "pembaca_dxf.h"
#include "geometri.h"

#include <QFont>
#include <QFontMetricsF>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <set>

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


constexpr double DERAJAT = PI / 180.0;

// Semua nilai satu kode, berurutan (simpul SPLINE, bobot, ...)
std::vector<double> semuaAngka(const EntitasDxf &e, int kode)
{
    std::vector<double> hasil;
    for (const auto &p : e.kode)
        if (p.first == kode)
            hasil.push_back(angkaDxf(p.second));
    return hasil;
}

// Semua titik (kx, kx+10) berurutan
std::vector<QPointF> semuaTitik(const EntitasDxf &e, int kx)
{
    std::vector<QPointF> hasil;
    for (int n = 0; e.cari(kx, n) && e.cari(kx + 10, n); ++n)
        hasil.push_back(e.titik(kx, n));
    return hasil;
}

// Pembaca berurutan atas pasangan kode (untuk HATCH)
struct Kursor {
    const std::vector<std::pair<int, std::string>> &k;
    size_t i = 0;
    bool lihat(int kode) const { return i < k.size() && k[i].first == kode; }
    double ambil(int kode, double bawaan = 0.0)
    {
        if (!lihat(kode))
            return bawaan;
        return angkaDxf(k[i++].second);
    }
    int bulat(int kode, int bawaan = 0) { return static_cast<int>(ambil(kode, bawaan)); }
    // Maju sampai kode tertentu (belum terambil); false bila tidak ada
    bool cari(int kode)
    {
        while (i < k.size() && k[i].first != kode)
            ++i;
        return i < k.size();
    }
};

} // namespace

// =================================================================

PembacaDxf::PembacaDxf(Dokumen &dokumen) : dok(dokumen) {}

void PembacaDxf::lewati(const char *jenis)
{
    if (!blokAktif && std::strcmp(jenis, "ATTRIB") != 0)
        ++urutanEntitas;
    ++dok.jumlahEntitas;
    ++dok.jumlahDilewati;
    ++dok.jenisTerbaca[jenis];
    ++dok.jenisDilewati[jenis];
}

void PembacaDxf::simpan(Primitif &&p, const EntitasDxf &e, const char *jenis)
{
    ++dok.jumlahEntitas;
    ++dok.jenisTerbaca[jenis];
    const std::string lapisan = e.s(8);
    p.lapisan = lapisan.empty() ? std::string("0") : lapisan;
    p.jenisEntitas = jenis;
    p.warna = e.i(62, 256);
    p.warna24 = e.i(420, -1);
    p.handle = e.handle();
    if (!blokAktif) {
        if (std::strcmp(jenis, "ATTRIB") == 0) {
            p.urutan = urutanEntitas - 1;          // milik INSERT sebelumnya
            p.induk = indeksSisipanTerakhir;
        } else {
            p.urutan = urutanEntitas++;
        }
    }
    const bool sisipan = std::strcmp(jenis, "INSERT") == 0;
    const bool kertas = e.ruangKertas();
    if (blokAktif)
        blokAktif->isi.push_back(std::move(p));
    else if (kertas)
        dok.ruangKertas.push_back(std::move(p));
    else
        dok.ruangModel.push_back(std::move(p));
    if (!blokAktif && sisipan && !kertas)
        indeksSisipanTerakhir = static_cast<long>(dok.ruangModel.size()) - 1;
}

// --- Header, tabel, dan blok ---------------------------------------

void PembacaDxf::variabel(const std::string &nama, const EntitasDxf &nilai)
{
    if (nama == "$INSUNITS" && nilai.ada(70))
        dok.satuanSisip = nilai.i(70);
}

void PembacaDxf::lapisan(const EntitasDxf &e)
{
    const std::string nama = e.s(2);
    const int warna = e.i(62, 7);
    Lapisan l;
    l.nama = nama;
    l.warna = std::abs(warna);
    l.warna24 = e.i(420, -1);
    l.padam = warna < 0;
    l.beku = (e.i(70) & 0x01) != 0;
    dok.lapisan[hurufBesar(nama)] = l;
}

void PembacaDxf::awalBlok(const EntitasDxf &e)
{
    const std::string nama = e.ada(2) ? e.s(2) : e.s(3);
    std::string kunci = hurufBesar(nama);
    // Isi ruang model/kertas tidak diperlakukan sebagai blok biasa
    if (kunci.rfind("*MODEL_SPACE", 0) == 0 || kunci.rfind("*PAPER_SPACE", 0) == 0) {
        blokAktif = nullptr;
        return;
    }
    // Blok anonim tanpa nomor (*U, *D, ...) atau bernama ganda: beri kunci unik berbasis handle
    const std::uint32_t handle = e.handle();
    const std::uint32_t handleRekaman =
        e.ada(330) ? static_cast<std::uint32_t>(std::strtoul(e.s(330).c_str(), nullptr, 16)) : 0;
    const std::uint32_t handleKunci = handleRekaman ? handleRekaman : handle;
    if (!kunci.empty() && kunci[0] == '*' && handleKunci && (dok.blok.count(kunci) || kunci.size() <= 2))
        kunci += "#" + std::to_string(handleKunci);
    if (handleRekaman)
        dok.blokPerHandle[handleRekaman] = kunci;
    if (handle)
        dok.blokPerHandle[handle] = kunci;
    Blok &b = dok.blok[kunci];
    b.nama = nama;
    const std::string xref = e.s(1);
    if ((e.i(70) & 0x04) || !xref.empty())
        dok.blokXref[nama] = xref;
    b.titikDasar = e.titik(10);
    b.isi.clear();
    blokAktif = &b;
}

void PembacaDxf::akhirBlok()
{
    blokAktif = nullptr;
}

void PembacaDxf::entitas(const EntitasDxf &e)
{
    const std::string &j = e.jenis;
    if (j == "LINE") garis(e);
    else if (j == "ARC") busur(e);
    else if (j == "CIRCLE") lingkaran(e);
    else if (j == "ELLIPSE") elips(e);
    else if (j == "LWPOLYLINE") lwPolyline(e);
    else if (j == "POLYLINE") polyline(e);
    else if (j == "SPLINE") spline(e);
    else if (j == "INSERT") sisipan(e);
    else if (j == "SOLID") isianSegiEmpat(e, "SOLID");
    else if (j == "TRACE") isianSegiEmpat(e, "TRACE");
    else if (j == "3DFACE") muka3d(e);
    else if (j == "TEXT") tambahTeks(e, false, "TEXT");
    else if (j == "MTEXT") mteks(e);
    else if (j == "DIMENSION") dimensi(e);
    else if (j == "LEADER") leader(e);
    else if (j == "MLINE") mline(e);
    else if (j == "HATCH") arsir(e);
    else if (j == "ATTDEF" || j == "VIEWPORT") {
        if (!blokAktif)
            ++urutanEntitas;
    }
    else if (j == "ACAD_PROXY_ENTITY") lewati("PROXY (ACAD_PROXY_ENTITY)");
    else if (j == "PDFUNDERLAY" || j == "DWFUNDERLAY" || j == "DGNUNDERLAY") lewati("UNDERLAY (PDF/DGN)");
    else if (j == "REGION" || j == "3DSOLID" || j == "BODY") lewati("REGION/3DSOLID");
    else {
        // POINT, RAY, XLINE, SHAPE, IMAGE, WIPEOUT, MESH, ...: dihitung tetapi belum ditampilkan.
        // Nama disimpan agar penunjuk teks untuk peta jenis tetap sah.
        static std::set<std::string> nama;
        lewati(nama.insert(j).first->c_str());
    }
}

// --- Entitas dasar -------------------------------------------------

void PembacaDxf::garis(const EntitasDxf &e)
{
    const QPointF a = e.titik(10), b = e.titik(11);
    Primitif p;
    p.jalur.moveTo(a);
    p.jalur.lineTo(b);
    p.keliling = std::hypot(b.x() - a.x(), b.y() - a.y());
    p.titikUjung = {a, b};
    p.simpul = {a, b};
    p.titikTengah = {(a + b) / 2.0};
    p.punyaTitikAsli = true;
    p.titikAsli = a;
    simpan(std::move(p), e, "LINE");
}

void PembacaDxf::busur(const EntitasDxf &e)
{
    const QPointF c = e.titik(10);
    const double r = e.d(40);
    const double a0 = e.d(50) * DERAJAT;
    double sapuan = e.d(51) * DERAJAT - a0;
    while (sapuan <= 0)
        sapuan += 2 * PI;
    Primitif p;
    tambahBusur(p.jalur, c, r, a0, sapuan, true);
    p.keliling = r * sapuan;
    auto titikPada = [&](double a) { return QPointF(c.x() + r * std::cos(a), c.y() + r * std::sin(a)); };
    p.titikUjung = {titikPada(a0), titikPada(a0 + sapuan)};
    p.titikTengah = {titikPada(a0 + sapuan / 2.0)};
    p.punyaPusat = true;
    p.pusat = c;
    p.jari = r;
    p.sapuan = sapuan;
    if (e.ocsCermin())
        cerminkan(p);
    p.punyaTitikAsli = true;
    p.titikAsli = c;
    simpan(std::move(p), e, "ARC");
}

void PembacaDxf::lingkaran(const EntitasDxf &e)
{
    const QPointF c = e.titik(10);
    const double r = e.d(40);
    Primitif p;
    tambahBusur(p.jalur, c, r, 0.0, 2 * PI, true);
    p.jalur.closeSubpath();
    p.tertutup = true;
    p.luas = PI * r * r;
    p.keliling = 2 * PI * r;
    p.punyaPusat = true;
    p.pusat = c;
    p.jari = r;
    p.sapuan = 2 * PI;
    p.titikUjung = {c + QPointF(r, 0), c + QPointF(0, r), c + QPointF(-r, 0), c + QPointF(0, -r)};
    if (e.ocsCermin())
        cerminkan(p);
    p.punyaTitikAsli = true;
    p.titikAsli = c;
    simpan(std::move(p), e, "CIRCLE");
}

void PembacaDxf::elips(const EntitasDxf &e)
{
    // Pusat dan sumbu mayor ELLIPSE dalam WCS; ekstrusi z<0 membalik arah sumbu minor
    const QPointF c = e.titik(10);
    const QPointF a = e.titik(11);
    const double rasio = e.d(40, 1.0);
    const double arah = e.ocsCermin() ? -1.0 : 1.0;
    const QPointF b(-a.y() * rasio * arah, a.x() * rasio * arah);
    double t0 = e.d(41, 0.0);
    double t1 = e.d(42, 2 * PI);
    if (std::fabs(t1 - t0) < 1e-9 || std::fabs(t1 - t0 - 2 * PI) < 1e-9) {
        t0 = 0.0;
        t1 = 2 * PI;
    }
    while (t1 <= t0)
        t1 += 2 * PI;
    const int n = jumlahSegmenBusur(t1 - t0);
    Primitif p;
    if (std::fabs(t1 - t0 - 2 * PI) < 1e-9) {
        const double sa = std::hypot(a.x(), a.y()), sb = sa * std::fabs(rasio);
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
    p.titikAsli = c;
    simpan(std::move(p), e, "ELLIPSE");
}

void PembacaDxf::lwPolyline(const EntitasDxf &e)
{
    // Simpul: 10/20 berurutan; tonjolan 42 milik simpul terakhir sebelumnya
    std::vector<QPointF> titik;
    std::vector<double> tonjolan;
    for (const auto &kv : e.kode) {
        if (kv.first == 10) {
            titik.emplace_back(angkaDxf(kv.second), 0.0);
            tonjolan.push_back(0.0);
        } else if (kv.first == 20 && !titik.empty()) {
            titik.back().setY(angkaDxf(kv.second));
        } else if (kv.first == 42 && !titik.empty()) {
            tonjolan.back() = angkaDxf(kv.second);
        }
    }
    if (titik.empty()) {
        lewati("LWPOLYLINE");
        return;
    }
    const bool tertutup = (e.i(70) & 0x01) != 0;
    Primitif p;
    p.jalur.moveTo(titik[0]);
    for (size_t i = 1; i < titik.size(); ++i)
        tambahSegmenTonjolan(p.jalur, titik[i - 1], titik[i], tonjolan[i - 1]);
    if (tertutup && titik.size() > 1)
        tambahSegmenTonjolan(p.jalur, titik.back(), titik[0], tonjolan.back());
    p.tertutup = tertutup && titik.size() > 2;
    ukurPolyline(titik, tonjolan, p.tertutup, &p.luas, &p.keliling);
    tangkapPolyline(p, titik, tonjolan, tertutup && titik.size() > 1);
    p.simpul = titik;
    p.tonjolan = tonjolan;
    p.simpulTertutup = tertutup;
    if (e.ocsCermin())
        cerminkan(p);
    p.punyaTitikAsli = true;
    p.titikAsli = titik[0];
    simpan(std::move(p), e, "LWPOLYLINE");
}

void PembacaDxf::polyline(const EntitasDxf &e)
{
    std::vector<const EntitasDxf *> v;
    for (const EntitasDxf &a : e.anak)
        if (a.jenis == "VERTEX")
            v.push_back(&a);
    if (v.empty()) {
        lewati("POLYLINE");
        return;
    }
    const int bendera = e.i(70);
    Primitif p;
    const bool polyface = (bendera & 64) != 0;
    const bool jaring = (bendera & 16) != 0;

    if (polyface) {
        // Titik lokasi (flag 64) dan rekaman muka (flag 128) dengan indeks 1-basis
        std::vector<QPointF> titik;
        for (const EntitasDxf *vx : v) {
            const int f = vx->i(70);
            if ((f & 128) == 0 || (f & 64) != 0)
                titik.push_back(vx->titik(10));
        }
        for (const EntitasDxf *vx : v) {
            const int f = vx->i(70);
            if ((f & 128) == 0 || (f & 64) != 0)
                continue;
            const int idx[4] = {vx->i(71), vx->i(72), vx->i(73), vx->i(74)};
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
        const bool tertutup = (bendera & 0x01) != 0;
        std::vector<QPointF> titik;
        std::vector<double> tonjolan;
        for (const EntitasDxf *vx : v) {
            titik.push_back(vx->titik(10));
            tonjolan.push_back(jaring ? 0.0 : vx->d(42));
        }
        p.jalur.moveTo(titik[0]);
        for (size_t i = 1; i < titik.size(); ++i)
            tambahSegmenTonjolan(p.jalur, titik[i - 1], titik[i], tonjolan[i - 1]);
        if (tertutup && titik.size() > 1)
            tambahSegmenTonjolan(p.jalur, titik.back(), titik[0], tonjolan.back());
        if (!jaring) {
            p.tertutup = tertutup && titik.size() > 2;
            ukurPolyline(titik, tonjolan, p.tertutup, &p.luas, &p.keliling);
            tangkapPolyline(p, titik, tonjolan, tertutup && titik.size() > 1);
        }
    }

    const bool polyline3d = (bendera & 8) != 0;
    if (!polyline3d && !polyface && !jaring && e.ocsCermin())
        cerminkan(p);
    p.punyaTitikAsli = true;
    p.titikAsli = e.titik(10);
    simpan(std::move(p), e, "POLYLINE");
}

void PembacaDxf::spline(const EntitasDxf &e)
{
    Primitif p;
    const std::vector<QPointF> kendali = semuaTitik(e, 10);
    const std::vector<QPointF> pas = semuaTitik(e, 11);
    const std::vector<double> simpul = semuaAngka(e, 40);
    const std::vector<double> bobot = semuaAngka(e, 41);

    const int derajat = e.i(71);
    const size_t perluSimpul = kendali.size() + static_cast<size_t>(derajat) + 1;
    const bool nurbsSah = derajat >= 1 && kendali.size() > static_cast<size_t>(derajat)
                          && simpul.size() == perluSimpul
                          && (bobot.empty() || bobot.size() == kendali.size());

    if (nurbsSah) {
        const double u0 = simpul[static_cast<size_t>(derajat)];
        const double u1 = simpul[kendali.size()];
        const int n = std::max(32, static_cast<int>(kendali.size()) * 8);
        for (int i = 0; i <= n; ++i) {
            double u = u0 + (u1 - u0) * i / n;
            if (i == n)
                u = u1 - (u1 - u0) * 1e-9;
            const QPointF q = evaluasiNurbs(derajat, simpul, kendali, bobot, u);
            if (i == 0)
                p.jalur.moveTo(q);
            else
                p.jalur.lineTo(q);
        }
    } else {
        // Cadangan: kurva halus Catmull-Rom melalui titik pas (fit);
        // bila tidak ada, garis penghubung titik kendali
        std::vector<QPointF> titik = pas;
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
    p.punyaTitikAsli = !kendali.empty() || !pas.empty();
    if (!kendali.empty())
        p.titikAsli = kendali[0];
    else if (!pas.empty())
        p.titikAsli = pas[0];
    simpan(std::move(p), e, "SPLINE");
}

void PembacaDxf::sisipan(const EntitasDxf &e)
{
    // Titik dasar blok diterapkan saat perataan (blok bisa terbaca sesudah INSERT-nya)
    Primitif p;
    p.jenis = Primitif::Jenis::Sisipan;
    p.namaBlok = hurufBesar(e.s(2));
    const double sx0 = e.d(41, 1.0), sy0 = e.d(42, 1.0);
    const double sx = std::fabs(sx0) < 1e-12 ? 1.0 : sx0;
    const double sy = std::fabs(sy0) < 1e-12 ? 1.0 : sy0;
    const double sudut = e.d(50) * DERAJAT;
    const QPointF dasar = e.titik(10);
    p.transformasi = QTransform::fromScale(sx, sy)
                     * QTransform().rotateRadians(sudut)
                     * QTransform::fromTranslate(dasar.x(), dasar.y());
    p.sudut = sudut;
    p.jumlahKolom = std::max(1, e.i(70, 1));
    p.jumlahBaris = std::max(1, e.i(71, 1));
    p.jarakKolom = e.d(44);
    p.jarakBaris = e.d(45);
    p.cerminOcs = e.ocsCermin();
    p.punyaTitikAsli = true;
    p.titikAsli = dasar;
    simpan(std::move(p), e, "INSERT");

    // Atribut blok (koordinat sudah di ruang induk); bit 1 = tak terlihat
    for (const EntitasDxf &atr : e.anak)
        if (atr.jenis == "ATTRIB" && (atr.i(70) & 0x01) == 0)
            tambahTeks(atr, true, "ATTRIB");
}

void PembacaDxf::isianSegiEmpat(const EntitasDxf &e, const char *jenis)
{
    Primitif p;
    p.jenis = Primitif::Jenis::Isian;
    p.jalur.moveTo(e.titik(10));
    p.jalur.lineTo(e.titik(11));
    p.jalur.lineTo(e.titik(13));
    p.jalur.lineTo(e.titik(12));
    p.jalur.closeSubpath();
    if (e.ocsCermin())
        cerminkan(p);
    p.punyaTitikAsli = true;
    p.titikAsli = e.titik(10);
    simpan(std::move(p), e, jenis);
}

void PembacaDxf::muka3d(const EntitasDxf &e)
{
    Primitif p;
    p.jalur.moveTo(e.titik(10));
    p.jalur.lineTo(e.titik(11));
    p.jalur.lineTo(e.titik(12));
    p.jalur.lineTo(e.titik(13));
    p.jalur.closeSubpath();
    p.punyaTitikAsli = true;
    p.titikAsli = e.titik(10);
    simpan(std::move(p), e, "3DFACE");
}

// --- Teks ----------------------------------------------------------

void PembacaDxf::tambahTeks(const EntitasDxf &t, bool atribut, const char *jenis)
{
    const QString isi = bersihkanKodePersen(QString::fromStdString(t.s(1)));
    const double tinggi = t.d(40);
    if (isi.trimmed().isEmpty() || tinggi <= 0) {
        lewati(jenis);
        return;
    }
    double lebar = 0.0;
    const QPainterPath glif = jalurBaris(isi, tinggi, t.d(41, 1.0), &lebar);

    // Rata horizontal (72): 0 kiri, 1 tengah, 2 kanan, 3 aligned, 4 middle, 5 fit.
    // Rata vertikal: kode 73 pada TEXT, 74 pada ATTRIB: 0 garis dasar, 1 bawah, 2 tengah, 3 atas.
    const int rataH = t.i(72);
    const int rataV = t.i(atribut ? 74 : 73);
    double dx = 0.0, dy = 0.0;
    if (rataH == 1 || rataH == 4)
        dx = -lebar / 2.0;
    else if (rataH == 2)
        dx = -lebar;
    if (rataH == 4) {
        dy = -tinggi / 2.0;
    } else {
        switch (rataV) {
        case 2: dy = -tinggi / 2.0; break;
        case 3: dy = -tinggi;       break;
        case 1: dy = tinggi * 0.3;  break;
        default: break;
        }
    }

    const bool pakaiTitikKedua = !(rataH == 0 && rataV == 0) && rataH != 3 && rataH != 5;
    const QPointF sisip = pakaiTitikKedua ? t.titik(11) : t.titik(10);
    const bool cerminOcs = t.ocsCermin();

    QTransform tr = QTransform::fromTranslate(dx, dy)
                    * QTransform().rotate(t.d(50))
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
    p.titikAsli = t.titik(10);
    simpan(std::move(p), t, jenis);
}

void PembacaDxf::mteks(const EntitasDxf &e)
{
    // Isi MTEXT: potongan kode 3 lalu kode 1, berurutan
    std::string mentah;
    for (const auto &kv : e.kode)
        if (kv.first == 1 || kv.first == 3)
            mentah += kv.second;
    // Arah sumbu X teks (kode 11) bila ada; selain itu sudut kode 50 (derajat,
    // seperti yang ditulis AutoCAD meski referensi DXF menyebut radian)
    double sudut = e.d(50);
    const QPointF arah = e.titik(11);
    if (e.ada(11) && std::hypot(arah.x(), arah.y()) > 1e-12)
        sudut = std::atan2(arah.y(), arah.x()) / DERAJAT;

    const QStringList baris = bersihkanMText(QString::fromStdString(mentah)).split(QLatin1Char('\n'));
    const double h = e.d(40);
    if (h <= 0 || baris.join(QString()).trimmed().isEmpty()) {
        lewati("MTEXT");
        return;
    }
    const double jarak = e.d(44, 1.0);
    const double antarBaris = h * (5.0 / 3.0) * (jarak > 0 ? jarak : 1.0);
    const double tinggiTotal = h + antarBaris * (baris.size() - 1);

    // Titik kaitan 1–9: baris atas/tengah/bawah, kolom kiri/tengah/kanan
    const int kaitan = std::clamp(e.i(71, 1), 1, 9);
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

    const QPointF dasar = e.titik(10);
    QTransform tr = QTransform().rotate(sudut) * QTransform::fromTranslate(dasar.x(), dasar.y());
    if (e.ocsCermin())
        tr = tr * cerminX();

    Primitif p;
    p.jenis = Primitif::Jenis::Isian;
    p.jalur = tr.map(semua);
    p.teks = baris.join(QLatin1Char(' ')).simplified();
    p.titikTeks = dasar;
    if (e.ocsCermin()) {
        p.titikTeks.setX(-p.titikTeks.x());
        p.ocsCermin = true;
    }
    p.punyaTitikAsli = true;
    p.titikAsli = dasar;
    simpan(std::move(p), e, "MTEXT");
}

// --- Dimensi, leader, dan MLINE ------------------------------------

void PembacaDxf::dimensi(const EntitasDxf &e)
{
    // Tampilan dimensi tersimpan sebagai blok anonim (*D...) dalam WCS
    const std::string nama = e.s(2);
    if (nama.empty()) {
        lewati("DIMENSION");
        return;
    }
    Primitif p;
    p.jenis = Primitif::Jenis::Sisipan;
    p.namaBlok = hurufBesar(nama);
    p.punyaTitikAsli = true;
    p.titikAsli = e.titik(10);
    simpan(std::move(p), e, "DIMENSION");
}

void PembacaDxf::leader(const EntitasDxf &e)
{
    const std::vector<QPointF> v = semuaTitik(e, 10);
    if (v.size() < 2) {
        lewati("LEADER");
        return;
    }
    Primitif p;
    p.jalur.moveTo(v[0]);
    for (size_t i = 1; i < v.size(); ++i)
        p.jalur.lineTo(v[i]);
    p.punyaTitikAsli = true;
    p.titikAsli = v[0];
    simpan(std::move(p), e, "LEADER");
}

void PembacaDxf::mline(const EntitasDxf &e)
{
    // Tiap simpul: 11 posisi, 13 arah miter, lalu per elemen 74 n + n×41 (parameter)
    struct Simpul { QPointF posisi, miter; std::vector<double> geser; };
    std::vector<Simpul> v;
    bool elemenBaru = false;
    for (const auto &kv : e.kode) {
        const double a = angkaDxf(kv.second);
        switch (kv.first) {
        case 11: v.emplace_back(); v.back().posisi.setX(a); break;
        case 21: if (!v.empty()) v.back().posisi.setY(a); break;
        case 13: if (!v.empty()) v.back().miter.setX(a); break;
        case 23: if (!v.empty()) v.back().miter.setY(a); break;
        case 74: elemenBaru = true; break;
        case 41:
            if (!v.empty() && elemenBaru) {     // hanya parameter pertama tiap elemen
                v.back().geser.push_back(a);
                elemenBaru = false;
            }
            break;
        case 75: elemenBaru = false; break;
        default: break;
        }
    }
    if (v.size() < 2) {
        lewati("MLINE");
        return;
    }
    size_t jumlahElemen = 1;
    for (const Simpul &s : v)
        jumlahElemen = std::max(jumlahElemen, s.geser.size());
    const bool tertutup = (e.i(71) & 0x02) != 0;

    Primitif p;
    for (size_t k = 0; k < jumlahElemen; ++k) {
        std::vector<QPointF> titik;
        for (const Simpul &s : v) {
            const double g = k < s.geser.size() ? s.geser[k] : 0.0;
            titik.push_back(s.posisi + s.miter * g);
        }
        p.jalur.moveTo(titik[0]);
        for (size_t i = 1; i < titik.size(); ++i)
            p.jalur.lineTo(titik[i]);
        if (tertutup)
            p.jalur.lineTo(titik[0]);
    }
    p.punyaTitikAsli = true;
    p.titikAsli = e.titik(10);
    simpan(std::move(p), e, "MLINE");
}

// --- Arsir (HATCH) -------------------------------------------------

namespace {

struct GarisPola {
    double sudut = 0.0;            // derajat
    QPointF dasar, geser;
    std::vector<double> putus;     // panjang garis (+) / celah (-) / titik (0)
};

using Sambung = std::function<void(const QPointF &)>;

// Busur/elips tepi batas arsir; t0/t1 dalam radian, a/b sumbu mayor/minor
void tambahTepiBusur(const Sambung &sambung, const QPointF &c, const QPointF &a,
                     const QPointF &b, double t0, double t1, bool ccw)
{
    double sapuan;
    if (ccw) {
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
}

// Membangun batas arsir sebagai sub-jalur tertutup; kursor berhenti sesudah loop terakhir
QPainterPath batasArsir(Kursor &k)
{
    QPainterPath batas;
    batas.setFillRule(Qt::OddEvenFill);
    if (!k.cari(91))
        return batas;
    const int jumlahLoop = k.bulat(91);
    for (int l = 0; l < jumlahLoop && k.cari(92); ++l) {
        const int bendera = k.bulat(92);
        QPainterPath sub;
        bool awal = true;
        const Sambung sambung = [&](const QPointF &q) {
            if (awal) {
                sub.moveTo(q);
                awal = false;
            } else {
                sub.lineTo(q);
            }
        };
        if (bendera & 2) {
            // Loop polyline: 72 bertonjolan, 73 tertutup, 93 jumlah, lalu 10/20[/42]
            k.ambil(72);
            k.ambil(73);
            const int n = k.bulat(93);
            std::vector<QPointF> v;
            std::vector<double> tonjolan;
            for (int i = 0; i < n && k.lihat(10); ++i) {
                const double x = k.ambil(10);
                const double y = k.ambil(20);
                v.emplace_back(x, y);
                tonjolan.push_back(k.ambil(42));
            }
            if (!v.empty()) {
                sambung(v[0]);
                for (size_t i = 1; i < v.size(); ++i)
                    tambahSegmenTonjolan(sub, v[i - 1], v[i], tonjolan[i - 1]);
                if (v.size() > 1)
                    tambahSegmenTonjolan(sub, v.back(), v[0], tonjolan.back());
            }
        } else {
            const int jumlahTepi = k.bulat(93);
            for (int t = 0; t < jumlahTepi && k.lihat(72); ++t) {
                const int jenis = k.bulat(72);
                if (jenis == 1) {                  // garis
                    const double x1 = k.ambil(10), y1 = k.ambil(20);
                    const double x2 = k.ambil(11), y2 = k.ambil(21);
                    sambung(QPointF(x1, y1));
                    sambung(QPointF(x2, y2));
                } else if (jenis == 2) {           // busur (sudut derajat)
                    const double x = k.ambil(10), y = k.ambil(20), r = k.ambil(40);
                    const double a0 = k.ambil(50) * DERAJAT, a1 = k.ambil(51) * DERAJAT;
                    const bool ccw = k.bulat(73, 1) != 0;
                    tambahTepiBusur(sambung, QPointF(x, y), QPointF(r, 0), QPointF(0, r), a0, a1, ccw);
                } else if (jenis == 3) {           // elips (parameter derajat)
                    const double x = k.ambil(10), y = k.ambil(20);
                    const double ax = k.ambil(11), ay = k.ambil(21);
                    const double rasio = k.ambil(40, 1.0);
                    const double t0 = k.ambil(50) * DERAJAT, t1 = k.ambil(51) * DERAJAT;
                    const bool ccw = k.bulat(73, 1) != 0;
                    tambahTepiBusur(sambung, QPointF(x, y), QPointF(ax, ay),
                                    QPointF(-ay * rasio, ax * rasio), t0, t1, ccw);
                } else if (jenis == 4) {           // spline: titik pas bila ada, selain itu titik kendali
                    k.ambil(94);
                    k.ambil(73);
                    k.ambil(74);
                    const int nSimpul = k.bulat(95);
                    const int nKendali = k.bulat(96);
                    for (int i = 0; i < nSimpul && k.lihat(40); ++i)
                        k.ambil(40);
                    std::vector<QPointF> kendali, pas;
                    for (int i = 0; i < nKendali && k.lihat(10); ++i) {
                        const double x = k.ambil(10), y = k.ambil(20);
                        kendali.emplace_back(x, y);
                        k.ambil(42);
                    }
                    const int nPas = k.bulat(97);
                    for (int i = 0; i < nPas && k.lihat(11); ++i) {
                        const double x = k.ambil(11), y = k.ambil(21);
                        pas.emplace_back(x, y);
                    }
                    k.ambil(12); k.ambil(22); k.ambil(13); k.ambil(23);
                    for (const QPointF &q : pas.empty() ? kendali : pas)
                        sambung(q);
                } else {
                    break;
                }
            }
        }
        // Objek sumber batas: 97 jumlah, lalu 330 per objek
        const int sumber = k.bulat(97);
        for (int i = 0; i < sumber && k.lihat(330); ++i)
            ++k.i;
        if (!awal) {
            sub.closeSubpath();
            batas.addPath(sub);
        }
    }
    return batas;
}

std::vector<GarisPola> garisPola(Kursor &k)
{
    std::vector<GarisPola> hasil;
    if (!k.cari(78))
        return hasil;
    const int n = k.bulat(78);
    for (int i = 0; i < n && k.lihat(53); ++i) {
        GarisPola g;
        g.sudut = k.ambil(53);
        const double bx = k.ambil(43), by = k.ambil(44);
        const double gx = k.ambil(45), gy = k.ambil(46);
        g.dasar = QPointF(bx, by);
        g.geser = QPointF(gx, gy);
        const int m = k.bulat(79);
        for (int j = 0; j < m && k.lihat(49); ++j)
            g.putus.push_back(k.ambil(49));
        hasil.push_back(std::move(g));
    }
    return hasil;
}

// Garis-garis pola arsir yang dipotong oleh batas (aturan genap-ganjil)
QPainterPath polaArsir(const std::vector<GarisPola> &pola, const QPainterPath &batas, bool *terlaluRapat)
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

    for (const GarisPola &pl : pola) {
        const double a = pl.sudut * PI / 180.0;
        const QPointF d(std::cos(a), std::sin(a));
        const QPointF n(-d.y(), d.x());
        const QPointF dasar = pl.dasar;
        const QPointF geser = pl.geser;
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
        for (double v : pl.putus)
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
                if (pl.putus.empty() || periode < 1e-12) {
                    hasil.moveTo(asal + d * t1);
                    hasil.lineTo(asal + d * t2);
                    continue;
                }
                // Pola putus-putus: fase dihitung dari titik asal tiap garis
                const double fase0 = std::fmod(k * geserSepanjang, periode);
                double t = std::floor((t1 + fase0) / periode) * periode - fase0;
                long batasLangkah = 4000;
                while (t < t2 && batasLangkah-- > 0) {
                    for (double v : pl.putus) {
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

void PembacaDxf::arsir(const EntitasDxf &e)
{
    Kursor k{e.kode};
    const QPainterPath batas = batasArsir(k);
    if (batas.isEmpty()) {
        lewati("HATCH");
        return;
    }
    const std::vector<GarisPola> pola = garisPola(k);

    Primitif p;
    if (e.i(70) == 1 || e.i(450) != 0 || hurufBesar(e.s(2)) == "SOLID") {
        p.jenis = Primitif::Jenis::Isian;
        p.latar = true;
        p.jalur = batas;
        p.jalur.setFillRule(Qt::OddEvenFill);
    } else {
        bool rapat = false;
        p.jalur = polaArsir(pola, batas, &rapat);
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
    if (e.ocsCermin())
        cerminkan(p);
    p.punyaTitikAsli = true;
    p.titikAsli = e.titik(10);
    simpan(std::move(p), e, "HATCH");
}

QPainterPath jalurTeksSatuBaris(const QString &teks, double tinggi, double faktorLebar, double *lebarKeluar)
{
    return jalurBaris(teks, tinggi, faktorLebar, lebarKeluar);
}
