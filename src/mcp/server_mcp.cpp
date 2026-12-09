// telisik-mcp — server MCP (Model Context Protocol) TELISIK lewat stdio.
// Memakai inti pembaca yang sama dengan aplikasi. Hanya membaca gambar;
// tidak mengubah berkas apa pun.
//
// Protokol: JSON-RPC 2.0, satu pesan per baris (stdin/stdout).
#include "dokumen.h"
#include "lisensi.h"
#include "penyusun_adegan.h"
#include "warna_aci.h"

#include <QBuffer>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QStringList>

#include <cmath>
#include <cstdio>
#include <iostream>
#include <set>
#include <string>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {

// ------------------------------------------------------------------
// Keadaan server: satu gambar aktif
// ------------------------------------------------------------------
struct Keadaan {
    std::shared_ptr<Dokumen> dokumen;
    HasilDatar datar;
    QRectF batasUtama;
    QRectF batasSemua;
};
Keadaan g;

// Persinggungan kotak yang tetap benar untuk garis datar/tegak (lebar atau tinggi nol)
bool bersinggungan(const QRectF &a, const QRectF &b)
{
    return a.left() <= b.right() && b.left() <= a.right()
           && a.top() <= b.bottom() && b.top() <= a.bottom();
}

// Faktor satuan gambar -> meter (0 bila tidak diketahui)
double faktorMeter(int insunits)
{
    switch (insunits) {
    case 1: return 0.0254;
    case 2: return 0.3048;
    case 4: return 0.001;
    case 5: return 0.01;
    case 6: return 1.0;
    case 7: return 1000.0;
    case 14: return 0.1;
    default: return 0.0;
    }
}

QString angka(double v, int desimal = 3)
{
    return QString::number(v, 'f', desimal);
}

QString jarakTerbaca(double v)
{
    const double f = g.dokumen ? faktorMeter(g.dokumen->satuanSisip) : 0.0;
    QString s = angka(v) + QStringLiteral(" ") + (g.dokumen ? namaSatuan(g.dokumen->satuanSisip) : QString());
    if (f > 0 && f != 1.0)
        s += QStringLiteral(" (%1 m)").arg(angka(v * f));
    return s;
}

QString luasTerbaca(double v)
{
    const double f = g.dokumen ? faktorMeter(g.dokumen->satuanSisip) : 0.0;
    QString s = angka(v) + QStringLiteral(" ") + (g.dokumen ? namaSatuan(g.dokumen->satuanSisip) : QString())
                + QStringLiteral("²");
    if (f > 0 && f != 1.0)
        s += QStringLiteral(" (%1 m²)").arg(angka(v * f * f));
    return s;
}

QRectF batasGabung()
{
    QRectF b;
    for (const ObjekDatar &o : g.datar.objek) {
        const QRectF r = o.jalur.controlPointRect();
        b = b.isNull() ? r : b.united(r);
    }
    return b;
}

// Batas utama tanpa pencilan (sama dengan "Tampilkan Semua" di aplikasi)
QRectF batasTanpaPencilan()
{
    const auto &ob = g.datar.objek;
    if (ob.size() < 50)
        return g.batasSemua;
    std::vector<double> xs, ys;
    for (const ObjekDatar &o : ob) {
        const QPointF c = o.jalur.controlPointRect().center();
        xs.push_back(c.x());
        ys.push_back(c.y());
    }
    auto pers = [](std::vector<double> v, double p) {
        const size_t i = static_cast<size_t>(p * (v.size() - 1));
        std::nth_element(v.begin(), v.begin() + static_cast<long>(i), v.end());
        return v[i];
    };
    const double x0 = pers(xs, 0.01), x1 = pers(xs, 0.99), y0 = pers(ys, 0.01), y1 = pers(ys, 0.99);
    const double mx = (x1 - x0) * 0.25 + 1e-9, my = (y1 - y0) * 0.25 + 1e-9;
    QRectF b;
    for (const ObjekDatar &o : ob) {
        const QRectF r = o.jalur.controlPointRect();
        const QPointF c = r.center();
        if (c.x() < x0 - mx || c.x() > x1 + mx || c.y() < y0 - my || c.y() > y1 + my)
            continue;
        b = b.isNull() ? r : b.united(r);
    }
    return b.isNull() ? g.batasSemua : b;
}

QString teksKotak(const QRectF &r)
{
    return QStringLiteral("x %1..%2, y %3..%4")
        .arg(angka(r.left(), 1), angka(r.right(), 1), angka(r.top(), 1), angka(r.bottom(), 1));
}

// ------------------------------------------------------------------
// Bantuan argumen
// ------------------------------------------------------------------
bool bacaArea(const QJsonObject &arg, QRectF *keluar)
{
    const QJsonArray a = arg.value(QStringLiteral("area")).toArray();
    if (a.size() != 4)
        return false;
    *keluar = QRectF(QPointF(a[0].toDouble(), a[1].toDouble()),
                     QPointF(a[2].toDouble(), a[3].toDouble())).normalized();
    return true;
}

std::vector<QPointF> bacaTitik(const QJsonObject &arg)
{
    std::vector<QPointF> t;
    for (const QJsonValue &v : arg.value(QStringLiteral("titik")).toArray()) {
        const QJsonArray p = v.toArray();
        if (p.size() >= 2)
            t.emplace_back(p[0].toDouble(), p[1].toDouble());
    }
    return t;
}

bool cocokLapisan(const ObjekDatar &o, const QString &lapisan)
{
    return lapisan.isEmpty()
           || QString::fromStdString(o.lapisan).compare(lapisan, Qt::CaseInsensitive) == 0;
}

// ------------------------------------------------------------------
// Hasil alat
// ------------------------------------------------------------------
QJsonObject hasilTeks(const QString &teks, bool galat = false)
{
    QJsonObject isi{{QStringLiteral("type"), QStringLiteral("text")},
                    {QStringLiteral("text"), teks}};
    QJsonObject h{{QStringLiteral("content"), QJsonArray{isi}}};
    if (galat)
        h.insert(QStringLiteral("isError"), true);
    return h;
}

QString perluGambar()
{
    return QStringLiteral("Belum ada gambar yang dibuka. Panggil buka_gambar dengan jalur berkas DWG/DXF terlebih dahulu.");
}

// ------------------------------------------------------------------
// Alat-alat
// ------------------------------------------------------------------
QString ringkasan()
{
    const Dokumen &d = *g.dokumen;
    QString s;
    s += QStringLiteral("Berkas: %1\n").arg(d.jalurBerkas);
    s += QStringLiteral("Jenis: %1 | Satuan: %2\n").arg(d.jenisBerkas, namaSatuan(d.satuanSisip));
    s += QStringLiteral("Entitas terbaca: %1 (belum ditampilkan: %2)\n").arg(d.jumlahEntitas).arg(d.jumlahDilewati);
    s += QStringLiteral("Objek ruang model setelah blok diuraikan: %1\n").arg(g.datar.objek.size());
    s += QStringLiteral("Lapisan: %1 | Blok: %2 | Objek ruang kertas: %3\n")
             .arg(d.lapisan.size()).arg(d.blok.size()).arg(d.ruangKertas.size());
    s += QStringLiteral("Batas utama (tanpa pencilan): %1\n").arg(teksKotak(g.batasUtama));
    s += QStringLiteral("Batas seluruh geometri: %1\n").arg(teksKotak(g.batasSemua));
    s += QStringLiteral("Jenis entitas: ");
    QStringList jenis;
    for (const auto &kv : d.jenisTerbaca)
        jenis << QStringLiteral("%1=%2").arg(QString::fromStdString(kv.first)).arg(kv.second);
    s += jenis.join(QStringLiteral(", "));
    return s;
}

QJsonObject alatBukaGambar(const QJsonObject &arg)
{
    const QString jalur = arg.value(QStringLiteral("jalur")).toString().trimmed();
    if (jalur.isEmpty())
        return hasilTeks(QStringLiteral("Parameter 'jalur' wajib diisi."), true);
    HasilMuat m = muatBerkas(jalur);
    if (!m.berhasil)
        return hasilTeks(m.pesan, true);
    g.dokumen = m.dokumen;
    g.datar = ratakanRuangModel(*g.dokumen);
    g.batasSemua = batasGabung();
    g.batasUtama = batasTanpaPencilan();
    QString s = QStringLiteral("Gambar terbuka.\n") + ringkasan();
    if (!m.pesan.isEmpty())
        s += QStringLiteral("\nPerhatian: ") + m.pesan;
    return hasilTeks(s);
}

QJsonObject alatInfo(const QJsonObject &)
{
    if (!g.dokumen)
        return hasilTeks(perluGambar(), true);
    return hasilTeks(ringkasan());
}

QJsonObject alatDaftarLapisan(const QJsonObject &)
{
    if (!g.dokumen)
        return hasilTeks(perluGambar(), true);
    std::map<std::string, long> hitung;
    for (const ObjekDatar &o : g.datar.objek)
        ++hitung[hurufBesar(o.lapisan)];
    QString s = QStringLiteral("nama | ACI | status | objek tampil\n");
    for (const auto &kv : g.dokumen->lapisan) {
        const Lapisan &l = kv.second;
        QStringList st;
        if (l.padam) st << QStringLiteral("padam");
        if (l.beku) st << QStringLiteral("beku");
        auto it = hitung.find(kv.first);
        s += QStringLiteral("%1 | %2 | %3 | %4\n")
                 .arg(QString::fromStdString(l.nama)).arg(l.warna)
                 .arg(st.isEmpty() ? QStringLiteral("aktif") : st.join(QStringLiteral(",")))
                 .arg(it != hitung.end() ? it->second : 0);
    }
    return hasilTeks(s);
}

QJsonObject alatDaftarBlok(const QJsonObject &arg)
{
    if (!g.dokumen)
        return hasilTeks(perluGambar(), true);
    const int maks = arg.value(QStringLiteral("maks")).toInt(100);
    std::vector<std::pair<long, std::string>> urut;
    for (const auto &kv : g.datar.sisipanPerBlok)
        if (!kv.first.empty() && kv.first[0] != '*')
            urut.emplace_back(kv.second, kv.first);
    std::sort(urut.rbegin(), urut.rend());
    QString s = QStringLiteral("Blok bernama yang dipakai (nama | jumlah sisipan):\n");
    int n = 0;
    for (const auto &u : urut) {
        if (n++ >= maks)
            break;
        s += QStringLiteral("%1 | %2\n").arg(QString::fromStdString(u.second)).arg(u.first);
    }
    s += QStringLiteral("Total blok bernama terpakai: %1").arg(urut.size());
    return hasilTeks(s);
}

QJsonObject alatCariTeks(const QJsonObject &arg)
{
    if (!g.dokumen)
        return hasilTeks(perluGambar(), true);
    const QString kata = arg.value(QStringLiteral("kata")).toString();
    const int maks = arg.value(QStringLiteral("maks")).toInt(50);
    QString s;
    int n = 0, total = 0;
    for (const ObjekDatar &o : g.datar.objek) {
        if (o.teks.isEmpty() || (!kata.isEmpty() && !o.teks.contains(kata, Qt::CaseInsensitive)))
            continue;
        ++total;
        if (n >= maks)
            continue;
        ++n;
        s += QStringLiteral("\"%1\" | lapisan %2 | titik (%3, %4)\n")
                 .arg(o.teks.left(200), QString::fromStdString(o.lapisan),
                      angka(o.titikTeks.x(), 1), angka(o.titikTeks.y(), 1));
    }
    if (total == 0)
        return hasilTeks(QStringLiteral("Tidak ada teks yang memuat \"%1\".").arg(kata));
    s.prepend(QStringLiteral("Ditemukan %1 teks%2:\n").arg(total)
                  .arg(total > n ? QStringLiteral(" (ditampilkan %1)").arg(n) : QString()));
    return hasilTeks(s);
}

QJsonObject alatCariEntitas(const QJsonObject &arg)
{
    if (!g.dokumen)
        return hasilTeks(perluGambar(), true);
    const QString lapisan = arg.value(QStringLiteral("lapisan")).toString();
    const QString jenis = arg.value(QStringLiteral("jenis")).toString();
    const int maks = arg.value(QStringLiteral("maks")).toInt(100);
    QRectF area;
    const bool pakaiArea = bacaArea(arg, &area);
    QString s;
    int n = 0, total = 0;
    for (const ObjekDatar &o : g.datar.objek) {
        if (!cocokLapisan(o, lapisan))
            continue;
        if (!jenis.isEmpty() && QString::fromLatin1(o.jenis).compare(jenis, Qt::CaseInsensitive) != 0)
            continue;
        const QRectF r = o.jalur.controlPointRect();
        if (pakaiArea && !bersinggungan(area, r))
            continue;
        ++total;
        if (n >= maks)
            continue;
        ++n;
        s += QStringLiteral("%1 | %2 | kotak %3").arg(QString::fromLatin1(o.jenis),
                                                      QString::fromStdString(o.lapisan), teksKotak(r));
        if (o.tertutup && o.luas >= 0)
            s += QStringLiteral(" | luas %1").arg(luasTerbaca(o.luas));
        if (o.panjang >= 0)
            s += QStringLiteral(" | %1 %2").arg(o.tertutup ? QStringLiteral("keliling") : QStringLiteral("panjang"),
                                                jarakTerbaca(o.panjang));
        if (!o.teks.isEmpty())
            s += QStringLiteral(" | teks \"%1\"").arg(o.teks.left(80));
        s += QLatin1Char('\n');
    }
    s.prepend(QStringLiteral("Cocok: %1 objek%2\n").arg(total)
                  .arg(total > n ? QStringLiteral(" (ditampilkan %1)").arg(n) : QString()));
    return hasilTeks(s);
}

QJsonObject alatUkurJarak(const QJsonObject &arg)
{
    const std::vector<QPointF> t = bacaTitik(arg);
    if (t.size() < 2)
        return hasilTeks(QStringLiteral("Beri minimal dua titik pada 'titik', misalnya [[0,0],[1000,0]]."), true);
    double total = 0.0;
    QString s;
    for (size_t i = 1; i < t.size(); ++i) {
        const double d = QLineF(t[i - 1], t[i]).length();
        total += d;
        s += QStringLiteral("Segmen %1: %2 (dx %3, dy %4)\n").arg(i).arg(jarakTerbaca(d))
                 .arg(angka(t[i].x() - t[i - 1].x()), angka(t[i].y() - t[i - 1].y()));
    }
    s += QStringLiteral("Total: %1").arg(jarakTerbaca(total));
    return hasilTeks(s);
}

QJsonObject alatUkurLuas(const QJsonObject &arg)
{
    const std::vector<QPointF> t = bacaTitik(arg);
    if (t.size() < 3)
        return hasilTeks(QStringLiteral("Beri minimal tiga titik sudut pada 'titik'."), true);
    double a = 0.0, k = 0.0;
    for (size_t i = 0; i < t.size(); ++i) {
        const QPointF &p = t[i], &q = t[(i + 1) % t.size()];
        a += p.x() * q.y() - q.x() * p.y();
        k += QLineF(p, q).length();
    }
    return hasilTeks(QStringLiteral("Luas: %1\nKeliling: %2").arg(luasTerbaca(std::fabs(a) / 2.0), jarakTerbaca(k)));
}

QJsonObject alatLuasTertutup(const QJsonObject &arg)
{
    if (!g.dokumen)
        return hasilTeks(perluGambar(), true);
    const QString lapisan = arg.value(QStringLiteral("lapisan")).toString();
    if (lapisan.isEmpty())
        return hasilTeks(QStringLiteral("Parameter 'lapisan' wajib diisi (lihat daftar_lapisan)."), true);
    const int maks = arg.value(QStringLiteral("maks")).toInt(200);
    QRectF area;
    const bool pakaiArea = bacaArea(arg, &area);
    QString s;
    int n = 0, total = 0;
    double jumlahLuas = 0.0, jumlahKeliling = 0.0;
    for (const ObjekDatar &o : g.datar.objek) {
        if (!o.tertutup || o.luas < 0 || !cocokLapisan(o, lapisan))
            continue;
        const QRectF r = o.jalur.controlPointRect();
        if (pakaiArea && !area.contains(r.center()))
            continue;
        ++total;
        jumlahLuas += o.luas;
        if (o.panjang > 0)
            jumlahKeliling += o.panjang;
        if (n >= maks)
            continue;
        ++n;
        s += QStringLiteral("%1. %2 | luas %3 | keliling %4 | pusat (%5, %6)\n")
                 .arg(n).arg(QString::fromLatin1(o.jenis), luasTerbaca(o.luas),
                             o.panjang > 0 ? jarakTerbaca(o.panjang) : QStringLiteral("-"),
                             angka(r.center().x(), 1), angka(r.center().y(), 1));
    }
    if (total == 0)
        return hasilTeks(QStringLiteral("Tidak ada bentuk tertutup pada lapisan \"%1\".").arg(lapisan));
    s += QStringLiteral("Jumlah: %1 bentuk | total luas %2 | total keliling %3")
             .arg(total).arg(luasTerbaca(jumlahLuas), jarakTerbaca(jumlahKeliling));
    return hasilTeks(s);
}

QJsonObject alatTangkapGambar(const QJsonObject &arg)
{
    if (!g.dokumen)
        return hasilTeks(perluGambar(), true);
    QRectF area = g.batasUtama;
    bacaArea(arg, &area);
    if (area.isEmpty())
        return hasilTeks(QStringLiteral("Area kosong."), true);
    const int lebar = std::clamp(arg.value(QStringLiteral("lebar")).toInt(1600), 200, 4000);
    const int tinggi = std::clamp(arg.value(QStringLiteral("tinggi")).toInt(1100), 200, 4000);
    const bool gelap = arg.value(QStringLiteral("latar_gelap")).toBool(false);
    std::set<std::string> hanya;
    for (const QJsonValue &v : arg.value(QStringLiteral("lapisan")).toArray())
        hanya.insert(hurufBesar(v.toString().toStdString()));

    QImage img(lebar, tinggi, QImage::Format_RGB32);
    img.fill(gelap ? QColor(0x10, 0x12, 0x14) : QColor(0xFF, 0xFD, 0xF7));
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = area.adjusted(-area.width() * 0.01, -area.height() * 0.01,
                                   area.width() * 0.01, area.height() * 0.01);
    const double sk = std::min(lebar / r.width(), tinggi / r.height());
    p.translate(lebar / 2.0, tinggi / 2.0);
    p.scale(sk, -sk);
    p.translate(-r.center().x(), -r.center().y());

    // Objek lapisan padam/beku disembunyikan seperti di aplikasi
    for (int lintas = 0; lintas < 3; ++lintas) {
        for (const ObjekDatar &o : g.datar.objek) {
            const int urutan = o.latar ? 0 : (o.isian ? 2 : 1);
            if (urutan != lintas)
                continue;
            if (!hanya.empty() && !hanya.count(hurufBesar(o.lapisan)))
                continue;
            const Lapisan *l = g.dokumen->cariLapisan(o.lapisan);
            if (hanya.empty() && l && (l->padam || l->beku))
                continue;
            if (!bersinggungan(o.jalur.controlPointRect(), r))
                continue;
            const QColor asli = QColor::fromRgb(o.warna);
            const QColor w = gelap ? aci::sesuaikanLatarGelap(asli) : aci::sesuaikanLatarTerang(asli);
            if (o.isian) {
                p.setPen(Qt::NoPen);
                p.setBrush(w);
            } else {
                QPen pena(w, 0);
                pena.setCosmetic(true);
                p.setPen(pena);
                p.setBrush(Qt::NoBrush);
            }
            p.drawPath(o.jalur);
        }
    }
    p.end();

    QByteArray png;
    QBuffer buf(&png);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");

    const double kiri = r.center().x() - lebar / (2 * sk), kanan = r.center().x() + lebar / (2 * sk);
    const double bawah = r.center().y() - tinggi / (2 * sk), atas = r.center().y() + tinggi / (2 * sk);
    const QString ket = QStringLiteral(
        "Render %1×%2 px. Tepi gambar = x %3..%4 (kiri→kanan), y %5..%6 (bawah→atas). "
        "1 px = %7 satuan gambar. Koordinat titik di gambar: x = %3 + px_x·%7, y = %6 − px_y·%7.")
        .arg(lebar).arg(tinggi).arg(angka(kiri, 1), angka(kanan, 1), angka(bawah, 1), angka(atas, 1),
                                    angka(1.0 / sk, 4));

    QJsonObject gambar{{QStringLiteral("type"), QStringLiteral("image")},
                       {QStringLiteral("data"), QString::fromLatin1(png.toBase64())},
                       {QStringLiteral("mimeType"), QStringLiteral("image/png")}};
    QJsonObject teks{{QStringLiteral("type"), QStringLiteral("text")}, {QStringLiteral("text"), ket}};
    return QJsonObject{{QStringLiteral("content"), QJsonArray{teks, gambar}}};
}

// ------------------------------------------------------------------
// Daftar alat (skema masukan)
// ------------------------------------------------------------------
QJsonObject skema(const QJsonObject &properti, const QStringList &wajib = {})
{
    QJsonObject s{{QStringLiteral("type"), QStringLiteral("object")},
                  {QStringLiteral("properties"), properti}};
    if (!wajib.isEmpty())
        s.insert(QStringLiteral("required"), QJsonArray::fromStringList(wajib));
    return s;
}

QJsonObject prop(const char *tipe, const QString &ket)
{
    return QJsonObject{{QStringLiteral("type"), QString::fromLatin1(tipe)},
                       {QStringLiteral("description"), ket}};
}

QJsonObject propArea()
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("array")},
                       {QStringLiteral("items"), QJsonObject{{QStringLiteral("type"), QStringLiteral("number")}}},
                       {QStringLiteral("description"), QStringLiteral("Area [x1, y1, x2, y2] dalam koordinat gambar")}};
}

QJsonObject propTitik()
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("array")},
                       {QStringLiteral("items"), QJsonObject{{QStringLiteral("type"), QStringLiteral("array")},
                                                            {QStringLiteral("items"), QJsonObject{{QStringLiteral("type"), QStringLiteral("number")}}}}},
                       {QStringLiteral("description"), QStringLiteral("Daftar titik [[x, y], ...] dalam koordinat gambar")}};
}

QJsonArray daftarAlat()
{
    auto alat = [](const char *nama, const QString &ket, const QJsonObject &sk) {
        return QJsonObject{{QStringLiteral("name"), QString::fromLatin1(nama)},
                           {QStringLiteral("description"), ket},
                           {QStringLiteral("inputSchema"), sk}};
    };
    QJsonObject lapisanArr{{QStringLiteral("type"), QStringLiteral("array")},
                           {QStringLiteral("items"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}},
                           {QStringLiteral("description"), QStringLiteral("Hanya tampilkan lapisan ini (opsional)")}};
    return QJsonArray{
        alat("buka_gambar", QStringLiteral("Membuka berkas gambar DWG (2000–2018) atau DXF di komputer pengguna dan menampilkan ringkasannya. Wajib dipanggil sebelum alat lain."),
             skema(QJsonObject{{QStringLiteral("jalur"), prop("string", QStringLiteral("Jalur lengkap berkas, mis. E:\\\\Proyek\\\\denah.dwg"))}}, {QStringLiteral("jalur")})),
        alat("info_gambar", QStringLiteral("Ringkasan gambar yang sedang terbuka: satuan, batas koordinat, jumlah entitas per jenis."),
             skema(QJsonObject{})),
        alat("daftar_lapisan", QStringLiteral("Daftar lapisan (layer) beserta warna, status padam/beku, dan jumlah objek tampil."),
             skema(QJsonObject{})),
        alat("daftar_blok", QStringLiteral("Daftar blok bernama yang dipakai di ruang model beserta jumlah sisipannya (mis. pintu, jendela, kloset)."),
             skema(QJsonObject{{QStringLiteral("maks"), prop("integer", QStringLiteral("Jumlah baris maksimum (bawaan 100)"))}})),
        alat("cari_teks", QStringLiteral("Mencari teks di gambar (tanpa membedakan huruf besar/kecil) dan mengembalikan isi, lapisan, serta koordinatnya. Kata kosong = semua teks."),
             skema(QJsonObject{{QStringLiteral("kata"), prop("string", QStringLiteral("Kata yang dicari"))},
                               {QStringLiteral("maks"), prop("integer", QStringLiteral("Jumlah hasil maksimum (bawaan 50)"))}})),
        alat("cari_entitas", QStringLiteral("Menyaring objek ruang model menurut lapisan, jenis entitas (LINE, LWPOLYLINE, CIRCLE, HATCH, TEXT, ...), dan/atau area. Menampilkan kotak batas, luas/keliling/panjang bila ada."),
             skema(QJsonObject{{QStringLiteral("lapisan"), prop("string", QStringLiteral("Nama lapisan"))},
                               {QStringLiteral("jenis"), prop("string", QStringLiteral("Jenis entitas"))},
                               {QStringLiteral("area"), propArea()},
                               {QStringLiteral("maks"), prop("integer", QStringLiteral("Jumlah hasil maksimum (bawaan 100)"))}})),
        alat("ukur_jarak", QStringLiteral("Mengukur jarak berantai antar titik koordinat gambar; menampilkan juga nilai dalam meter bila satuan gambar diketahui."),
             skema(QJsonObject{{QStringLiteral("titik"), propTitik()}}, {QStringLiteral("titik")})),
        alat("ukur_luas", QStringLiteral("Mengukur luas dan keliling poligon dari titik-titik sudut koordinat gambar."),
             skema(QJsonObject{{QStringLiteral("titik"), propTitik()}}, {QStringLiteral("titik")})),
        alat("luas_tertutup", QStringLiteral("Menghitung luas dan keliling semua bentuk tertutup (polyline tertutup, lingkaran, elips, arsir) pada satu lapisan, dengan total. Berguna untuk volume RAB."),
             skema(QJsonObject{{QStringLiteral("lapisan"), prop("string", QStringLiteral("Nama lapisan"))},
                               {QStringLiteral("area"), propArea()},
                               {QStringLiteral("maks"), prop("integer", QStringLiteral("Jumlah baris maksimum (bawaan 200)"))}},
                   {QStringLiteral("lapisan")})),
        alat("tangkap_gambar", QStringLiteral("Merender seluruh gambar atau satu area menjadi PNG agar bisa dilihat, beserta rumus konversi piksel ke koordinat gambar."),
             skema(QJsonObject{{QStringLiteral("area"), propArea()},
                               {QStringLiteral("lebar"), prop("integer", QStringLiteral("Lebar piksel (bawaan 1600)"))},
                               {QStringLiteral("tinggi"), prop("integer", QStringLiteral("Tinggi piksel (bawaan 1100)"))},
                               {QStringLiteral("latar_gelap"), prop("boolean", QStringLiteral("Latar hitam seperti AutoCAD"))},
                               {QStringLiteral("lapisan"), lapisanArr}})),
    };
}

QJsonObject jalankanAlat(const QString &nama, const QJsonObject &arg)
{
    if (nama == QLatin1String("buka_gambar")) return alatBukaGambar(arg);
    if (nama == QLatin1String("info_gambar")) return alatInfo(arg);
    if (nama == QLatin1String("daftar_lapisan")) return alatDaftarLapisan(arg);
    if (nama == QLatin1String("daftar_blok")) return alatDaftarBlok(arg);
    if (nama == QLatin1String("cari_teks")) return alatCariTeks(arg);
    if (nama == QLatin1String("cari_entitas")) return alatCariEntitas(arg);
    if (nama == QLatin1String("ukur_jarak")) return alatUkurJarak(arg);
    if (nama == QLatin1String("ukur_luas")) return alatUkurLuas(arg);
    if (nama == QLatin1String("luas_tertutup")) return alatLuasTertutup(arg);
    if (nama == QLatin1String("tangkap_gambar")) return alatTangkapGambar(arg);
    return hasilTeks(QStringLiteral("Alat tidak dikenal: %1").arg(nama), true);
}

// ------------------------------------------------------------------
// JSON-RPC
// ------------------------------------------------------------------
void kirim(const QJsonObject &pesan)
{
    const QByteArray b = QJsonDocument(pesan).toJson(QJsonDocument::Compact);
    std::fwrite(b.constData(), 1, static_cast<size_t>(b.size()), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

void balas(const QJsonValue &id, const QJsonObject &hasil)
{
    kirim(QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                      {QStringLiteral("id"), id}, {QStringLiteral("result"), hasil}});
}

void balasGalat(const QJsonValue &id, int kode, const QString &pesan)
{
    kirim(QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                      {QStringLiteral("id"), id},
                      {QStringLiteral("error"), QJsonObject{{QStringLiteral("code"), kode},
                                                            {QStringLiteral("message"), pesan}}}});
}

void tanganiPesan(const QJsonObject &m)
{
    const QString metode = m.value(QStringLiteral("method")).toString();
    const bool punyaId = m.contains(QStringLiteral("id"));
    const QJsonValue id = m.value(QStringLiteral("id"));
    const QJsonObject param = m.value(QStringLiteral("params")).toObject();

    if (metode == QLatin1String("initialize")) {
        QString versi = param.value(QStringLiteral("protocolVersion")).toString();
        static const QStringList dikenal{QStringLiteral("2024-11-05"), QStringLiteral("2025-03-26"),
                                         QStringLiteral("2025-06-18")};
        if (!dikenal.contains(versi))
            versi = QStringLiteral("2025-06-18");
        balas(id, QJsonObject{
                      {QStringLiteral("protocolVersion"), versi},
                      {QStringLiteral("capabilities"), QJsonObject{{QStringLiteral("tools"), QJsonObject{}}}},
                      {QStringLiteral("serverInfo"), QJsonObject{{QStringLiteral("name"), QStringLiteral("telisik")},
                                                                 {QStringLiteral("version"), QStringLiteral(TELISIK_VERSI)}}},
                      {QStringLiteral("instructions"),
                       QStringLiteral("TELISIK membaca gambar DWG/DXF di komputer pengguna. Mulai dengan buka_gambar, "
                                      "lalu gunakan tangkap_gambar untuk melihat, cari_teks/cari_entitas untuk menemukan "
                                      "objek, dan ukur_jarak/ukur_luas/luas_tertutup untuk mengukur. Semua koordinat dalam "
                                      "satuan gambar; hasil ukur juga dikonversi ke meter bila satuan diketahui.")}});
        return;
    }
    if (!punyaId)
        return;   // notifikasi (mis. notifications/initialized) tidak dibalas
    if (metode == QLatin1String("ping")) {
        balas(id, QJsonObject{});
    } else if (metode == QLatin1String("tools/list")) {
        balas(id, QJsonObject{{QStringLiteral("tools"), daftarAlat()}});
    } else if (metode == QLatin1String("tools/call")) {
        const QString nama = param.value(QStringLiteral("name")).toString();
        const QJsonObject arg = param.value(QStringLiteral("arguments")).toObject();
        if (!lisensi::aktif()) {
            balas(id, hasilTeks(lisensi::pesanTerkunci(QStringLiteral("MCP TELISIK untuk Claude")), true));
            return;
        }
        try {
            balas(id, jalankanAlat(nama, arg));
        } catch (const std::exception &e) {
            balas(id, hasilTeks(QStringLiteral("Galat: %1").arg(QString::fromLocal8Bit(e.what())), true));
        }
    } else {
        balasGalat(id, -32601, QStringLiteral("Metode tidak dikenal: %1").arg(metode));
    }
}

void penanganPesanQt(QtMsgType, const QMessageLogContext &, const QString &pesan)
{
    std::fprintf(stderr, "%s\n", qPrintable(pesan));   // jauhkan dari stdout (jalur protokol)
}

} // namespace

int main(int argc, char *argv[])
{
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    qInstallMessageHandler(penanganPesanQt);
    QGuiApplication app(argc, argv);

    std::string baris;
    while (std::getline(std::cin, baris)) {
        while (!baris.empty() && (baris.back() == '\r' || baris.back() == '\n'))
            baris.pop_back();
        if (baris.empty())
            continue;
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(baris), &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) {
            balasGalat(QJsonValue(), -32700, QStringLiteral("JSON tidak sah"));
            continue;
        }
        tanganiPesan(doc.object());
    }
    return 0;
}
