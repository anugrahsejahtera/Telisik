#include "kanvas.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QFormLayout>
#include <QGuiApplication>
#include <QLineEdit>
#include <QPushButton>
#include <QDropEvent>
#include <QFileInfo>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QKeyEvent>
#include <QLocale>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

#include "geometri.h"
#include "pembangun_entitas.h"
#include "warna_aci.h"

namespace {
const QColor WARNA_LATAR(0xFF, 0xFD, 0xF7);       // gading
const QColor WARNA_LATAR_GELAP(0x10, 0x12, 0x14); // hitam CAD
const QColor WARNA_UJUNG(0x16, 0xA3, 0x4A);       // hijau — Ujung (SketchUp)
const QColor WARNA_TENGAH(0x06, 0xB6, 0xD4);      // biru muda — Tengah
const QColor WARNA_PADA_GARIS(0xDC, 0x26, 0x26);  // merah — Pada Garis
const QColor WARNA_PUSAT(0x16, 0xA3, 0x4A);       // hijau — Pusat
const QColor WARNA_SISIP(0xC0, 0x26, 0xD3);       // ungu — Titik Teks
const QColor WARNA_SUMBU_X(0xDC, 0x26, 0x26);     // sumbu merah
const QColor WARNA_SUMBU_Y(0x16, 0xA3, 0x4A);     // sumbu hijau
constexpr double BATAS_PIKSEL_ADEGAN = 4.0e8;     // cegah luapan bilangan bulat gulir
constexpr double TOLERANSI_PIKSEL = 9.0;
constexpr double TOLERANSI_SUMBU_PIKSEL = 7.0;
constexpr int AMBANG_SERET_PIKSEL = 4;
constexpr size_t MAKS_SOROTAN = 20000;            // batas objek tersorot yang digambar
constexpr double PI = 3.14159265358979323846;

// Data item adegan
constexpr int DATA_LAPISAN = 0;   // nama tampil lapisan
constexpr int DATA_WARNA = 1;     // warna asli
constexpr int DATA_ISIAN = 2;
constexpr int DATA_DIMENSI = 3;
constexpr int DATA_KUNCI = 4;     // kunci lapisan huruf besar

bool berkasDidukung(const QString &jalur)
{
    const QString akhiran = QFileInfo(jalur).suffix().toLower();
    return akhiran == QLatin1String("dwg") || akhiran == QLatin1String("dxf");
}

double luasPoligon(const std::vector<QPointF> &t)
{
    double a = 0.0;
    for (size_t i = 0; i < t.size(); ++i) {
        const QPointF &u = t[i], &w = t[(i + 1) % t.size()];
        a += u.x() * w.y() - w.x() * u.y();
    }
    return std::fabs(a) / 2.0;
}

double kelilingPoligon(const std::vector<QPointF> &t, bool tutup)
{
    double k = 0.0;
    for (size_t i = 1; i < t.size(); ++i)
        k += std::hypot(t[i].x() - t[i - 1].x(), t[i].y() - t[i - 1].y());
    if (tutup && t.size() > 2)
        k += std::hypot(t.front().x() - t.back().x(), t.front().y() - t.back().y());
    return k;
}

QPointF titikBerat(const std::vector<QPointF> &t)
{
    QPointF c;
    for (const QPointF &q : t)
        c += q;
    return t.empty() ? c : c / static_cast<double>(t.size());
}

double derajat(double rad) { return rad * 180.0 / PI; }

double sudutDuaLengan(const QPointF &o, const QPointF &a, const QPointF &b)
{
    const double a1 = std::atan2(a.y() - o.y(), a.x() - o.x());
    const double a2 = std::atan2(b.y() - o.y(), b.x() - o.x());
    double d = std::fabs(derajat(a2 - a1));
    while (d > 360.0)
        d -= 360.0;
    if (d > 180.0)
        d = 360.0 - d;
    return d;
}

} // namespace

Kanvas::Kanvas(QWidget *induk) : QGraphicsView(induk), adegan(new QGraphicsScene(this))
{
    setScene(adegan);
    setBackgroundBrush(WARNA_LATAR);
    setRenderHint(QPainter::Antialiasing, true);
    setViewportUpdateMode(QGraphicsView::SmartViewportUpdate);
    setOptimizationFlags(QGraphicsView::DontSavePainterState
                         | QGraphicsView::DontAdjustForAntialiasing);
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    setResizeAnchor(QGraphicsView::AnchorViewCenter);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setDragMode(QGraphicsView::NoDrag);
    setMouseTracking(true);
    setAcceptDrops(true);
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    setContextMenuPolicy(Qt::NoContextMenu);
    adegan->setItemIndexMethod(QGraphicsScene::BspTreeIndex);
}

void Kanvas::kosongkan()
{
    adegan->clear();
    punyaGambar = false;
    batasUtama = QRectF();
    daftarObjek.clear();
    indeks.kosongkan();
    daftarPilihan.clear();
    tandaPilihan.clear();
    objekPerEntitas.clear();
    indeksEmber.clear();
    anggotaEmber.clear();
    itemEmber.clear();
    emberObjek.clear();
    sunting.kosongkan();
    dok = nullptr;
    sedangSeretGrip = gripMengambang = false;
    gripSorot = -1;
    mulaiUlangUkur();
    resetTransform();
    viewport()->update();
}

QGraphicsPathItem *Kanvas::buatItemEmber(const Ember &e)
{
    auto *item = new QGraphicsPathItem(e.jalur);
    item->setData(DATA_LAPISAN, e.lapisan);
    item->setData(DATA_WARNA, e.warna);
    item->setData(DATA_ISIAN, e.isian);
    item->setData(DATA_DIMENSI, e.dimensi);
    item->setData(DATA_KUNCI, QString::fromStdString(hurufBesar(e.lapisan.toStdString())));
    warnaiItem(item);
    item->setZValue(e.latar ? -1.0 : (e.isian ? 0.5 : 0.0));
    adegan->addItem(item);
    return item;
}

void Kanvas::tampilkan(HasilSusun &&susun, Dokumen &dokumen)
{
    adegan->clear();
    daftarPilihan.clear();
    sedangSeretGrip = false;
    mulaiUlangUkur();
    dok = &dokumen;
    sunting.aturDokumen(dok);
    lapisanMati.clear();
    semuaLapisan.clear();
    for (const auto &[kunci, l] : dokumen.lapisan) {
        semuaLapisan.insert(kunci);
        if (l.padam || l.beku)
            lapisanMati.insert(kunci);
    }

    itemEmber.clear();
    for (const Ember &e : susun.ember)
        itemEmber.push_back(buatItemEmber(e));
    indeksEmber = std::move(susun.indeksEmber);
    anggotaEmber = std::move(susun.anggotaEmber);
    emberObjek.assign(susun.objek.size(), -1);
    for (size_t b = 0; b < anggotaEmber.size(); ++b)
        for (long i : anggotaEmber[b])
            emberObjek[static_cast<size_t>(i)] = static_cast<long>(b);
    perbaruiTampilItem();

    batasUtama = susun.batasUtama;
    QRectF batasAdegan = susun.batasSemua.united(batasUtama);
    const double ukuran = std::max(batasAdegan.width(), batasAdegan.height());
    const double tepi = std::max(ukuran * 5.0, 1.0);
    adegan->setSceneRect(batasAdegan.adjusted(-tepi, -tepi, tepi, tepi));

    daftarObjek = std::move(susun.objek);
    tandaPilihan.assign(dokumen.ruangModel.size(), 0);
    objekPerEntitas.assign(dokumen.ruangModel.size(), {});
    for (size_t i = 0; i < daftarObjek.size(); ++i) {
        const long e = daftarObjek[i].entitas;
        if (e >= 0 && e < static_cast<long>(objekPerEntitas.size()))
            objekPerEntitas[static_cast<size_t>(e)].push_back(static_cast<long>(i));
    }
    indeks.bangun(&daftarObjek, batasUtama);

    punyaGambar = !susun.ember.empty();
    tampilkanSemua();
    perbaruiPetunjuk();
    perbaruiKotakUkur();
    emit pilihanBerubah();
}

void Kanvas::warnaiItem(QGraphicsPathItem *item) const
{
    const QColor asli = item->data(DATA_WARNA).value<QColor>();
    const QColor warna = gelap ? aci::sesuaikanLatarGelap(asli) : aci::sesuaikanLatarTerang(asli);
    if (item->data(DATA_ISIAN).toBool()) {
        item->setPen(Qt::NoPen);
        item->setBrush(warna);
    } else {
        QPen pena(warna, 0);                 // 1 piksel tetap pada setiap zoom
        pena.setCosmetic(true);
        item->setPen(pena);
        item->setBrush(Qt::NoBrush);
    }
}

void Kanvas::perbaruiTampilItem()
{
    const auto semua = adegan->items();
    for (QGraphicsItem *i : semua) {
        const std::string kunci = i->data(DATA_KUNCI).toString().toStdString();
        const bool tampil = !lapisanMati.count(kunci)
                            && (tampilDimensi || !i->data(DATA_DIMENSI).toBool());
        i->setVisible(tampil);
    }
    bersihkanPilihanTersembunyi();
    viewport()->update();
}

void Kanvas::bersihkanPilihanTersembunyi()
{
    std::vector<long> sisa;
    for (long e : daftarPilihan) {
        bool adaTampil = false;
        for (long i : objekEntitas(e))
            if (objekTerlihat(daftarObjek[static_cast<size_t>(i)])) {
                adaTampil = true;
                break;
            }
        if (adaTampil)
            sisa.push_back(e);
    }
    if (sisa.size() != daftarPilihan.size())
        aturPilihan(sisa);
}

void Kanvas::aturLapisanTampil(const std::string &kunci, bool tampil)
{
    if (tampil)
        lapisanMati.erase(kunci);
    else
        lapisanMati.insert(kunci);
    perbaruiTampilItem();
    emit lapisanBerubah();
}

void Kanvas::isolasiLapisan(const std::string &kunci)
{
    lapisanMati = semuaLapisan;
    lapisanMati.erase(kunci);
    perbaruiTampilItem();
    emit lapisanBerubah();
}

void Kanvas::tampilkanSemuaLapisan()
{
    lapisanMati.clear();
    perbaruiTampilItem();
    emit lapisanBerubah();
}

void Kanvas::aturDimensiTampil(bool tampil)
{
    tampilDimensi = tampil;
    perbaruiTampilItem();
}

bool Kanvas::objekTerlihat(const ObjekDatar &o) const
{
    if (o.dihapus)
        return false;
    if (o.dimensi && !tampilDimensi)
        return false;
    return lapisanMati.empty() || !lapisanMati.count(hurufBesar(o.lapisan));
}

void Kanvas::aturLatarGelap(bool nilai)
{
    gelap = nilai;
    setBackgroundBrush(gelap ? WARNA_LATAR_GELAP : WARNA_LATAR);
    const auto semua = adegan->items();
    for (QGraphicsItem *i : semua)
        if (auto *p = qgraphicsitem_cast<QGraphicsPathItem *>(i))
            warnaiItem(p);
    viewport()->update();
}

// ---------------------------------------------------------------
// Navigasi
// ---------------------------------------------------------------

void Kanvas::tampilkanSemua()
{
    resetTransform();
    scale(1.0, -1.0);                         // sumbu Y ke atas seperti CAD
    if (!punyaGambar || batasUtama.isEmpty()) {
        viewport()->update();
        return;
    }
    const QRectF r = batasUtama.adjusted(-batasUtama.width() * 0.03,
                                         -batasUtama.height() * 0.03,
                                         batasUtama.width() * 0.03,
                                         batasUtama.height() * 0.03);
    fitInView(r, Qt::KeepAspectRatio);
    viewport()->update();
}

void Kanvas::zoomKePilihan()
{
    if (daftarPilihan.empty())
        return;
    QRectF b;
    for (long i : objekDariPilihan()) {
        const QRectF &r = daftarObjek[static_cast<size_t>(i)].batas;
        b = b.isNull() ? r : b.united(r);
    }
    if (b.isNull())
        return;
    const double ukuran = std::max({b.width(), b.height(),
                                    std::max(batasUtama.width(), batasUtama.height()) * 0.01});
    const QRectF r(b.center().x() - ukuran * 0.6, b.center().y() - ukuran * 0.6,
                   ukuran * 1.2, ukuran * 1.2);
    fitInView(r, Qt::KeepAspectRatio);
    viewport()->update();
}

void Kanvas::perbesar(double faktor)
{
    const double skalaKini = std::fabs(transform().m11());
    const QRectF sr = sceneRect();
    const double skalaMaks = BATAS_PIKSEL_ADEGAN / std::max(1e-9, std::max(sr.width(), sr.height()));
    const double ukuranUtama = std::max(batasUtama.width(), batasUtama.height());
    const double skalaMin = ukuranUtama > 0
                                ? (std::min(viewport()->width(), viewport()->height()) / ukuranUtama) / 50.0
                                : 1e-9;
    double baru = skalaKini * faktor;
    if (baru > skalaMaks)
        faktor = skalaMaks / skalaKini;
    else if (baru < skalaMin)
        faktor = skalaMin / skalaKini;
    scale(faktor, faktor);
    viewport()->update();
}

void Kanvas::geserSebanyak(const QPoint &delta)
{
    horizontalScrollBar()->setValue(horizontalScrollBar()->value() - delta.x());
    verticalScrollBar()->setValue(verticalScrollBar()->value() - delta.y());
    viewport()->update();                     // lapisan atas digambar dalam piksel layar
}

// ---------------------------------------------------------------
// Satuan dan format angka
// ---------------------------------------------------------------

void Kanvas::aturSatuan(int kode)
{
    kodeSatuan = kode;
}

QString Kanvas::formatAngka(double v, int desimal) const
{
    return QLocale(QLocale::Indonesian, QLocale::Indonesia).toString(v, 'f', desimal);
}

QString Kanvas::formatPanjang(double v) const
{
    const double f = faktorSatuanMeter(kodeSatuan);
    if (f <= 0)
        return QStringLiteral("%1 satuan").arg(formatAngka(v, 3));
    if (kodeSatuan == 6)
        return QStringLiteral("%1 m").arg(formatAngka(v, 3));
    return QStringLiteral("%1 %2 (%3 m)")
        .arg(formatAngka(v, 2), namaSatuan(kodeSatuan), formatAngka(v * f, 3));
}

QString Kanvas::formatLuas(double v) const
{
    const double f = faktorSatuanMeter(kodeSatuan);
    if (f <= 0)
        return QStringLiteral("%1 satuan²").arg(formatAngka(v, 3));
    if (kodeSatuan == 6)
        return QStringLiteral("%1 m²").arg(formatAngka(v, 3));
    return QStringLiteral("%1 m² (%2 %3²)")
        .arg(formatAngka(v * f * f, 3), formatAngka(v, 0), namaSatuan(kodeSatuan));
}

// ---------------------------------------------------------------
// Pilihan objek
// ---------------------------------------------------------------

const std::vector<long> &Kanvas::objekEntitas(long e) const
{
    static const std::vector<long> kosong;
    if (e < 0 || e >= static_cast<long>(objekPerEntitas.size()))
        return kosong;
    return objekPerEntitas[static_cast<size_t>(e)];
}

std::vector<long> Kanvas::objekDariPilihan() const
{
    std::vector<long> hasil;
    for (long e : daftarPilihan)
        for (long i : objekEntitas(e))
            if (!daftarObjek[static_cast<size_t>(i)].dihapus)
                hasil.push_back(i);
    return hasil;
}

void Kanvas::aturPilihan(const std::vector<long> &baru)
{
    for (long e : daftarPilihan)
        if (e >= 0 && e < static_cast<long>(tandaPilihan.size()))
            tandaPilihan[static_cast<size_t>(e)] = 0;
    daftarPilihan.clear();
    for (long e : baru) {
        if (e < 0 || e >= static_cast<long>(tandaPilihan.size()) || tandaPilihan[static_cast<size_t>(e)])
            continue;
        if (dok && dok->ruangModel[static_cast<size_t>(e)].dihapus)
            continue;
        tandaPilihan[static_cast<size_t>(e)] = 1;
        daftarPilihan.push_back(e);
    }
    gripSorot = -1;
    if (alat == Alat::Pilih && !sedangSeretGrip)
        perbaruiKotakUkur();
    emit pilihanBerubah();
    perbaruiKotakUkur();
    viewport()->update();
}

void Kanvas::pilihObjek(long i, bool fokuskan)
{
    if (i < 0 || i >= static_cast<long>(daftarObjek.size()))
        aturPilihan({});
    else
        aturPilihan({daftarObjek[static_cast<size_t>(i)].entitas});
    if (fokuskan && i >= 0 && i < static_cast<long>(daftarObjek.size())) {
        const QRectF b = daftarObjek[static_cast<size_t>(i)].batas;
        const double ukuran = std::max({b.width(), b.height(),
                                        std::max(batasUtama.width(), batasUtama.height()) * 0.01});
        fitInView(QRectF(b.center().x() - ukuran * 2.5, b.center().y() - ukuran * 2.5,
                         ukuran * 5.0, ukuran * 5.0),
                  Qt::KeepAspectRatio);
    }
}

void Kanvas::pilihSemua()
{
    std::vector<long> semua;
    std::vector<char> sudah(objekPerEntitas.size(), 0);
    for (const ObjekDatar &o : daftarObjek)
        if (o.entitas >= 0 && !sudah[static_cast<size_t>(o.entitas)] && objekTerlihat(o)) {
            sudah[static_cast<size_t>(o.entitas)] = 1;
            semua.push_back(o.entitas);
        }
    aturPilihan(semua);
}

void Kanvas::pilihSemuaDiLapisan(const std::string &kunci)
{
    std::vector<long> hasil;
    std::vector<char> sudah(objekPerEntitas.size(), 0);
    for (const ObjekDatar &o : daftarObjek)
        if (o.entitas >= 0 && !sudah[static_cast<size_t>(o.entitas)] && objekTerlihat(o)
            && hurufBesar(o.lapisan) == kunci) {
            sudah[static_cast<size_t>(o.entitas)] = 1;
            hasil.push_back(o.entitas);
        }
    aturPilihan(hasil);
}

void Kanvas::lepasPilihan()
{
    aturPilihan({});
}

// ---------------------------------------------------------------
// Alat ukur
// ---------------------------------------------------------------

void Kanvas::aturAlat(Alat a)
{
    if (sedangSeretGrip)
        batalSeretGrip();
    alat = a;
    mulaiUlangUkur();
    kursorAlat();
    emit alatBerubah(alat);
    perbaruiPetunjuk();
    perbaruiKotakUkur();
    setFocus();
}

void Kanvas::kursorAlat()
{
    switch (alat) {
    case Alat::Pilih: viewport()->setCursor(Qt::ArrowCursor); break;
    case Alat::Geser: viewport()->setCursor(Qt::OpenHandCursor); break;
    case Alat::Zoom: viewport()->setCursor(Qt::SizeVerCursor); break;
    default: viewport()->setCursor(Qt::CrossCursor); break;
    }
}

bool Kanvas::alatBerbasisTitik() const
{
    return alat == Alat::Meteran || alat == Alat::Luas || alat == Alat::Koordinat
           || alat == Alat::Sudut || alatGambar() || alatUbah();
}

void Kanvas::aturModeTangkap(const ModeTangkap &m)
{
    mode = m;
    perbaruiPetunjuk();
    viewport()->update();
}

void Kanvas::mulaiUlangUkur()
{
    titikUkur.clear();
    ketikan.clear();
    objekUkur = -1;
    ukurSelesai = false;
    labelHasil.clear();
    sumbuKini = Sumbu::Tidak;
    viewport()->update();
}

double Kanvas::toleransiDunia() const
{
    const double skala = std::max(1e-12, std::fabs(transform().m11()));
    return TOLERANSI_PIKSEL / skala;
}

QPointF Kanvas::titikTertangkap(const QPoint &posLayar)
{
    const QPointF dunia = mapToScene(posLayar);
    tangkapKini = TitikTangkap();
    sumbuKini = Sumbu::Tidak;
    if ((!alatBerbasisTitik() && !sedangSeretGrip) || !punyaGambar)
        return dunia;

    // Saat menyeret grip, objek yang sedang disunting tidak ikut ditangkap
    const bool kecualikan = sedangSeretGrip;
    tangkapKini = indeks.tangkap(dunia, toleransiDunia(), mode,
                                 [this, kecualikan](const ObjekDatar &o) {
                                     if (!objekTerlihat(o))
                                         return false;
                                     return !(kecualikan && o.entitas >= 0
                                              && tandaPilihan[static_cast<size_t>(o.entitas)]);
                                 });
    const bool titikKuat = tangkapKini.ada() && tangkapKini.jenis != TitikTangkap::Jenis::Terdekat;
    if (titikKuat)
        return tangkapKini.titik;

    // Inferensi sumbu: sejajar X (merah) atau Y (hijau) dari titik terakhir
    QPointF akhir;
    if (mode.aktif && acuanSumbu(akhir)) {
        const double skala = std::max(1e-12, std::fabs(transform().m11()));
        const double dxPx = std::fabs(dunia.x() - akhir.x()) * skala;
        const double dyPx = std::fabs(dunia.y() - akhir.y()) * skala;
        if (dyPx < TOLERANSI_SUMBU_PIKSEL && dxPx > 2 * TOLERANSI_SUMBU_PIKSEL) {
            sumbuKini = Sumbu::X;
            tangkapKini = TitikTangkap();
            return QPointF(dunia.x(), akhir.y());
        }
        if (dxPx < TOLERANSI_SUMBU_PIKSEL && dyPx > 2 * TOLERANSI_SUMBU_PIKSEL) {
            sumbuKini = Sumbu::Y;
            tangkapKini = TitikTangkap();
            return QPointF(akhir.x(), dunia.y());
        }
    }
    if (tangkapKini.ada())
        return tangkapKini.titik;            // Pada Garis
    return dunia;
}

bool Kanvas::acuanSumbu(QPointF &acuan) const
{
    if (sedangSeretGrip) {
        acuan = posGripAwal;
        return true;
    }
    if (alatBerbasisTitik() && !titikUkur.empty() && !ukurSelesai) {
        acuan = titikUkur.back();
        return true;
    }
    return false;
}

QString Kanvas::namaAlat() const
{
    switch (alat) {
    case Alat::Meteran: return QStringLiteral("Meteran");
    case Alat::Luas: return QStringLiteral("Luas");
    case Alat::Koordinat: return QStringLiteral("Koordinat");
    case Alat::JariJari: return QStringLiteral("Jari-jari");
    case Alat::Diameter: return QStringLiteral("Diameter");
    case Alat::Sudut: return QStringLiteral("Sudut");
    case Alat::PanjangBusur: return QStringLiteral("Panjang busur");
    case Alat::Geser: return QStringLiteral("Geser");
    case Alat::Zoom: return QStringLiteral("Zoom");
    case Alat::Garis: return QStringLiteral("Garis");
    case Alat::Polyline: return QStringLiteral("Polyline");
    case Alat::Persegi: return QStringLiteral("Persegi");
    case Alat::Lingkaran: return QStringLiteral("Lingkaran");
    case Alat::Busur: return QStringLiteral("Busur");
    case Alat::Teks: return QStringLiteral("Teks");
    case Alat::Pindah: return QStringLiteral("Pindah");
    case Alat::Salin: return QStringLiteral("Salin");
    case Alat::Putar: return QStringLiteral("Putar");
    case Alat::Skala: return QStringLiteral("Skala");
    case Alat::Cermin: return QStringLiteral("Cermin");
    case Alat::Pilih: break;
    }
    return QStringLiteral("Pilih");
}

QString Kanvas::teksMeteran(const QPointF &a, const QPointF &b) const
{
    const double dx = b.x() - a.x(), dy = b.y() - a.y();
    double sudut = derajat(std::atan2(dy, dx));
    if (sudut < 0)
        sudut += 360.0;
    return QStringLiteral("%1\nΔX %2 · ΔY %3\nsudut %4°")
        .arg(formatPanjang(std::hypot(dx, dy)), formatAngka(std::fabs(dx), 2),
             formatAngka(std::fabs(dy), 2), formatAngka(sudut, 2));
}

void Kanvas::perbaruiPetunjuk()
{
    QString t;
    const size_t n = titikUkur.size();
    if (modePilihArea) {
        emit petunjukBerubah(QStringLiteral("Area cetak: seret kotak di kanvas. Esc membatalkan."));
        return;
    }
    if (alatGambar() || alatUbah()) {
        const QString ketik = QStringLiteral(" Ketik angka lalu Enter untuk ukuran tepat.");
        const QString lap = QStringLiteral(" [lapisan %1]").arg(QString::fromStdString(lapisanAktifNama));
        switch (alat) {
        case Alat::Garis:
            t = n == 0 ? QStringLiteral("Garis: klik titik awal.") + lap
                       : QStringLiteral("Garis: klik titik berikutnya (berantai). Enter/klik kanan = selesai.") + ketik;
            break;
        case Alat::Polyline:
            t = n == 0 ? QStringLiteral("Polyline: klik titik pertama.") + lap
                       : QStringLiteral("Polyline: klik titik berikutnya. Klik titik pertama = tutup; Enter/klik kanan = selesai; Backspace = urungkan titik.") + ketik;
            break;
        case Alat::Persegi:
            t = n == 0 ? QStringLiteral("Persegi: klik sudut pertama.") + lap
                       : QStringLiteral("Persegi: klik sudut seberang, atau ketik lebar;tinggi lalu Enter.");
            break;
        case Alat::Lingkaran:
            t = n == 0 ? QStringLiteral("Lingkaran: klik titik pusat.") + lap
                       : QStringLiteral("Lingkaran: klik titik pada keliling, atau ketik jari-jari lalu Enter.");
            break;
        case Alat::Busur:
            t = n == 0 ? QStringLiteral("Busur: klik titik awal.") + lap
                : n == 1 ? QStringLiteral("Busur: klik titik yang dilalui busur.")
                         : QStringLiteral("Busur: klik titik akhir.");
            break;
        case Alat::Teks:
            t = QStringLiteral("Teks: klik titik sisip (kiri bawah teks).") + lap;
            break;
        case Alat::Pindah:
        case Alat::Salin:
            t = daftarPilihan.empty() ? QStringLiteral("Pilih objek dulu (Spasi → klik objek), lalu pilih alat ini lagi.")
                : n == 0 ? QStringLiteral("%1: klik titik dasar.").arg(namaAlat())
                         : (alat == Alat::Salin ? QStringLiteral("Salin: klik titik tujuan (boleh berkali-kali). Esc = selesai.")
                                                : QStringLiteral("Pindah: klik titik tujuan.")) + ketik;
            break;
        case Alat::Putar:
            t = daftarPilihan.empty() ? QStringLiteral("Pilih objek dulu, lalu pilih Putar.")
                : n == 0 ? QStringLiteral("Putar: klik titik pusat putaran.")
                         : QStringLiteral("Putar: klik arah sudut baru (dari sumbu X), atau ketik derajat lalu Enter.");
            break;
        case Alat::Skala:
            t = daftarPilihan.empty() ? QStringLiteral("Pilih objek dulu, lalu pilih Skala.")
                : n == 0 ? QStringLiteral("Skala: klik titik dasar.")
                : n == 1 ? QStringLiteral("Skala: ketik faktor lalu Enter, atau klik titik acuan (panjang 1×).")
                         : QStringLiteral("Skala: klik titik baru — faktor = jarak baru ÷ jarak acuan.");
            break;
        case Alat::Cermin:
            t = daftarPilihan.empty() ? QStringLiteral("Pilih objek dulu, lalu pilih Cermin.")
                : n == 0 ? QStringLiteral("Cermin: klik titik pertama garis cermin.")
                         : QStringLiteral("Cermin: klik titik kedua. Hasilnya salinan cermin; tahan Ctrl untuk menghapus aslinya.");
            break;
        default:
            break;
        }
        if (!mode.aktif)
            t += QStringLiteral(" (Tangkap titik mati — F3)");
        emit petunjukBerubah(t);
        return;
    }
    const QString lagi = QStringLiteral("Selesai. Klik lagi untuk mengukur ulang, atau Esc untuk kembali ke Pilih.");
    switch (alat) {
    case Alat::Pilih:
        if (sedangSeretGrip)
            t = gripAktif.jenis == Grip::Jenis::Pindah
                    ? QStringLiteral("Pindah: klik/lepas di titik tujuan. Garis merah/hijau = sejajar sumbu. Esc membatalkan.")
                : gripAktif.jenis == Grip::Jenis::Jari
                    ? QStringLiteral("Ubah jari-jari: klik/lepas di jarak baru dari pusat. Esc membatalkan.")
                    : QStringLiteral("Geser titik: klik/lepas di posisi baru. Esc membatalkan.");
        else
            t = daftarPilihan.empty()
                    ? QStringLiteral("Klik objek untuk memilih. Seret kiri→kanan memilih yang masuk penuh; kanan→kiri memilih yang tersentuh.")
                    : QStringLiteral("%1 objek terpilih. Seret kotak biru (titik pegang) untuk mengubah; Delete menghapus; Ctrl+Z mengurungkan.")
                          .arg(daftarPilihan.size());
        break;
    case Alat::Geser:
        t = QStringLiteral("Seret untuk menggeser tampilan. Spasi untuk kembali ke Pilih.");
        break;
    case Alat::Zoom:
        t = QStringLiteral("Seret ke atas untuk memperbesar, ke bawah untuk memperkecil. Shift+Z menampilkan semua.");
        break;
    case Alat::Meteran:
        t = ukurSelesai ? lagi
            : n == 0 ? QStringLiteral("Langkah 1: klik titik awal.")
                     : QStringLiteral("Langkah 2: klik titik akhir. Garis merah/hijau = sejajar sumbu X/Y.");
        break;
    case Alat::Luas:
        t = ukurSelesai ? lagi
            : n == 0 ? QStringLiteral("Klik sekali di dalam bidang tertutup, atau klik titik sudut pertama untuk mengukur poligon.")
            : n < 3  ? QStringLiteral("Klik titik sudut berikutnya (minimal 3 titik).")
                     : QStringLiteral("Klik titik berikutnya. Enter / klik kanan / klik titik pertama = selesai. Backspace = urungkan titik.");
        break;
    case Alat::Koordinat:
        t = QStringLiteral("Klik titik untuk membaca koordinat X dan Y.");
        break;
    case Alat::JariJari:
    case Alat::Diameter:
        t = QStringLiteral("Klik garis lingkaran atau busur.");
        break;
    case Alat::Sudut:
        t = ukurSelesai ? lagi
            : n == 0 ? QStringLiteral("Langkah 1: klik titik puncak sudut.")
            : n == 1 ? QStringLiteral("Langkah 2: klik titik pada lengan pertama.")
                     : QStringLiteral("Langkah 3: klik titik pada lengan kedua.");
        break;
    case Alat::PanjangBusur:
        t = QStringLiteral("Klik busur, lingkaran, garis, atau polyline.");
        break;
    }
    if (alatBerbasisTitik() && !mode.aktif)
        t += QStringLiteral(" (Tangkap titik mati — F3)");
    emit petunjukBerubah(t);
}

void Kanvas::perbaruiKotakUkur()
{
    QString label, nilai;
    const bool hidup = !ukurSelesai && kursorDiKanvas;
    if (alatGambar() || alatUbah()) {
        const QPointF a = titikUkur.empty() ? QPointF() : titikUkur.back();
        const double jarak = std::hypot(posKursor.x() - a.x(), posKursor.y() - a.y());
        switch (alat) {
        case Alat::Garis:
        case Alat::Polyline:
            label = QStringLiteral("Panjang");
            if (!titikUkur.empty() && hidup)
                nilai = formatPanjang(jarak);
            break;
        case Alat::Persegi:
            label = QStringLiteral("Lebar;Tinggi");
            if (!titikUkur.empty() && hidup)
                nilai = QStringLiteral("%1 ; %2").arg(formatAngka(std::fabs(posKursor.x() - a.x()), 2),
                                                      formatAngka(std::fabs(posKursor.y() - a.y()), 2));
            break;
        case Alat::Lingkaran:
            label = QStringLiteral("Jari-jari");
            if (!titikUkur.empty() && hidup)
                nilai = formatPanjang(jarak);
            break;
        case Alat::Pindah:
        case Alat::Salin:
            label = QStringLiteral("Jarak");
            if (!titikUkur.empty() && hidup)
                nilai = formatPanjang(jarak);
            break;
        case Alat::Putar:
            label = QStringLiteral("Sudut");
            if (!titikUkur.empty() && hidup)
                nilai = QStringLiteral("%1°").arg(formatAngka(derajat(std::atan2(posKursor.y() - a.y(), posKursor.x() - a.x())), 2));
            break;
        case Alat::Skala:
            label = QStringLiteral("Faktor");
            if (titikUkur.size() == 2 && hidup) {
                const double acuan = std::hypot(titikUkur[1].x() - titikUkur[0].x(), titikUkur[1].y() - titikUkur[0].y());
                if (acuan > 0)
                    nilai = formatAngka(std::hypot(posKursor.x() - titikUkur[0].x(), posKursor.y() - titikUkur[0].y()) / acuan, 4);
            }
            break;
        default:
            label = namaAlat();
            break;
        }
        if (!ketikan.isEmpty())
            nilai = ketikan + QStringLiteral("▏");
        emit kotakUkurBerubah(label, nilai);
        return;
    }
    switch (alat) {
    case Alat::Meteran:
        label = QStringLiteral("Panjang");
        if (titikUkur.size() >= 2)
            nilai = formatPanjang(std::hypot(titikUkur[1].x() - titikUkur[0].x(), titikUkur[1].y() - titikUkur[0].y()));
        else if (titikUkur.size() == 1 && hidup)
            nilai = formatPanjang(std::hypot(posKursor.x() - titikUkur[0].x(), posKursor.y() - titikUkur[0].y()));
        break;
    case Alat::Luas: {
        label = QStringLiteral("Luas");
        if (objekUkur >= 0) {
            nilai = formatLuas(daftarObjek[static_cast<size_t>(objekUkur)].luas);
        } else {
            std::vector<QPointF> t = titikUkur;
            if (hidup && !t.empty())
                t.push_back(posKursor);
            if (t.size() >= 3)
                nilai = formatLuas(luasPoligon(t));
        }
        break;
    }
    case Alat::Sudut: {
        label = QStringLiteral("Sudut");
        std::vector<QPointF> t = titikUkur;
        if (hidup && t.size() == 2)
            t.push_back(posKursor);
        if (t.size() == 3)
            nilai = QStringLiteral("%1°").arg(formatAngka(sudutDuaLengan(t[0], t[1], t[2]), 2));
        break;
    }
    case Alat::Koordinat:
        label = QStringLiteral("Koordinat");
        if (!titikUkur.empty())
            nilai = QStringLiteral("%1 ; %2").arg(formatAngka(titikUkur[0].x(), 3), formatAngka(titikUkur[0].y(), 3));
        else if (kursorDiKanvas)
            nilai = QStringLiteral("%1 ; %2").arg(formatAngka(posKursor.x(), 3), formatAngka(posKursor.y(), 3));
        break;
    case Alat::JariJari:
    case Alat::Diameter:
    case Alat::PanjangBusur:
        label = alat == Alat::JariJari ? QStringLiteral("Jari-jari")
                : alat == Alat::Diameter ? QStringLiteral("Diameter") : QStringLiteral("Panjang");
        if (objekUkur >= 0) {
            const ObjekDatar &o = daftarObjek[static_cast<size_t>(objekUkur)];
            nilai = alat == Alat::JariJari ? formatPanjang(o.jari)
                    : alat == Alat::Diameter ? formatPanjang(o.jari * 2) : formatPanjang(o.panjang);
        }
        break;
    case Alat::Pilih:
        if (sedangSeretGrip && dok) {
            if (gripAktif.jenis == Grip::Jenis::Jari) {
                const QPointF c = dok->ruangModel[static_cast<size_t>(gripAktif.entitas)].pusat;
                label = QStringLiteral("Jari-jari");
                nilai = formatPanjang(std::hypot(posKursor.x() - c.x(), posKursor.y() - c.y()));
            } else {
                label = QStringLiteral("Jarak");
                nilai = formatPanjang(std::hypot(posKursor.x() - posGripAwal.x(), posKursor.y() - posGripAwal.y()));
            }
        } else {
            label = QStringLiteral("Terpilih");
            nilai = QStringLiteral("%1 objek").arg(daftarPilihan.size());
        }
        break;
    default:
        break;
    }
    emit kotakUkurBerubah(label, nilai);
}

void Kanvas::kirimHasil()
{
    ukurSelesai = true;
    sumbuKini = Sumbu::Tidak;
    emit hasilUkur(namaAlat(), QString(labelHasil).replace(QLatin1Char('\n'), QStringLiteral(" · ")));
    perbaruiKotakUkur();
}

void Kanvas::klikUkur(const QPointF &titik, const QPoint &posLayar)
{
    if (alatGambar() || alatUbah()) {
        klikSunting(titik, posLayar);
        return;
    }
    if (ukurSelesai)
        mulaiUlangUkur();

    auto objekDiKlik = [&]() -> long {
        return indeks.pilih(mapToScene(posLayar), toleransiDunia(),
                            [this](const ObjekDatar &o) { return objekTerlihat(o) && !o.latar; });
    };

    switch (alat) {
    case Alat::Pilih:
    case Alat::Geser:
    case Alat::Zoom:
        return;
    default:
        break;
    case Alat::Meteran:
        titikUkur.push_back(titik);
        if (titikUkur.size() == 2) {
            labelHasil = teksMeteran(titikUkur[0], titikUkur[1]);
            kirimHasil();
        }
        break;
    case Alat::Luas:
        if (titikUkur.empty()) {
            // Klik sekali di dalam bidang tertutup (tanpa menangkap titik sudut)
            const bool titikKuat = tangkapKini.ada() && tangkapKini.jenis != TitikTangkap::Jenis::Terdekat;
            if (!titikKuat) {
                const long i = indeks.bidangTertutupDi(mapToScene(posLayar),
                                                       [this](const ObjekDatar &o) { return objekTerlihat(o); });
                if (i >= 0) {
                    const ObjekDatar &o = daftarObjek[static_cast<size_t>(i)];
                    objekUkur = i;
                    titikUkur = {mapToScene(posLayar)};
                    labelHasil = QStringLiteral("Luas %1\nKeliling %2 · %3")
                                     .arg(formatLuas(o.luas),
                                          o.panjang >= 0 ? formatPanjang(o.panjang) : QStringLiteral("—"),
                                          QString::fromLatin1(o.jenis));
                    kirimHasil();
                    break;
                }
            }
        } else if (titikUkur.size() >= 3
                   && QLineF(kePiksel(titikUkur.front()), QPointF(posLayar)).length() <= TOLERANSI_PIKSEL) {
            selesaikanLuas();
            return;
        }
        titikUkur.push_back(titik);
        break;
    case Alat::Koordinat:
        titikUkur = {titik};
        labelHasil = QStringLiteral("X %1\nY %2").arg(formatAngka(titik.x(), 3), formatAngka(titik.y(), 3));
        kirimHasil();
        break;
    case Alat::Sudut:
        titikUkur.push_back(titik);
        if (titikUkur.size() == 3) {
            labelHasil = QStringLiteral("%1°").arg(formatAngka(sudutDuaLengan(titikUkur[0], titikUkur[1], titikUkur[2]), 2));
            kirimHasil();
        }
        break;
    case Alat::JariJari:
    case Alat::Diameter:
    case Alat::PanjangBusur: {
        const long i = objekDiKlik();
        if (i < 0) {
            emit petunjukBerubah(QStringLiteral("Tidak ada objek di titik itu — klik tepat pada garisnya."));
            return;
        }
        const ObjekDatar &o = daftarObjek[static_cast<size_t>(i)];
        QString gagal;
        if (alat == Alat::PanjangBusur) {
            if (o.panjang < 0)
                gagal = QStringLiteral("Objek %1 tidak punya panjang terukur.").arg(QString::fromLatin1(o.jenis));
            else if (o.jari > 0 && o.sapuan > 0 && o.sapuan < 2 * PI - 1e-9)
                labelHasil = QStringLiteral("Panjang busur %1\nsudut %2° · R %3")
                                 .arg(formatPanjang(o.panjang), formatAngka(derajat(o.sapuan), 2), formatPanjang(o.jari));
            else
                labelHasil = QStringLiteral("%1 %2")
                                 .arg(o.tertutup ? QStringLiteral("Keliling") : QStringLiteral("Panjang"),
                                      formatPanjang(o.panjang));
        } else if (o.jari <= 0) {
            gagal = QStringLiteral("Objek %1 bukan lingkaran/busur.").arg(QString::fromLatin1(o.jenis));
        } else {
            labelHasil = alat == Alat::JariJari ? QStringLiteral("R %1").arg(formatPanjang(o.jari))
                                                 : QStringLiteral("Ø %1").arg(formatPanjang(o.jari * 2.0));
        }
        if (!gagal.isEmpty()) {
            emit petunjukBerubah(gagal);
            return;
        }
        objekUkur = i;
        titikUkur = {mapToScene(posLayar)};
        kirimHasil();
        break;
    }
    }
    perbaruiPetunjuk();
    perbaruiKotakUkur();
    viewport()->update();
}

void Kanvas::selesaikanLuas()
{
    if (alat != Alat::Luas || ukurSelesai || titikUkur.size() < 3)
        return;
    labelHasil = QStringLiteral("Luas %1\nKeliling %2")
                     .arg(formatLuas(luasPoligon(titikUkur)), formatPanjang(kelilingPoligon(titikUkur, true)));
    kirimHasil();
    perbaruiPetunjuk();
    viewport()->update();
}

// ---------------------------------------------------------------
// Peristiwa tetikus dan papan ketik
// ---------------------------------------------------------------

void Kanvas::wheelEvent(QWheelEvent *e)
{
    if (!punyaGambar)
        return;
    const double langkah = e->angleDelta().y() / 120.0;
    if (langkah == 0.0)
        return;
    perbesar(std::pow(1.2, langkah));
    e->accept();
}

void Kanvas::mousePressEvent(QMouseEvent *e)
{
    setFocus();
    if (!punyaGambar) {
        QGraphicsView::mousePressEvent(e);
        return;
    }
    const bool geser = e->button() == Qt::MiddleButton
                       || (e->button() == Qt::LeftButton && alat == Alat::Geser);
    if (geser) {
        sedangMenggeser = true;
        posisiTerakhir = e->pos();
        viewport()->setCursor(Qt::ClosedHandCursor);
        e->accept();
        return;
    }
    if (modePilihArea && e->button() == Qt::LeftButton) {
        seretArea = true;
        awalArea = posArea = e->pos();
        e->accept();
        return;
    }
    if (modePilihArea && e->button() == Qt::RightButton) {
        modePilihArea = seretArea = false;
        perbaruiPetunjuk();
        viewport()->update();
        emit areaDipilih(QRectF());
        e->accept();
        return;
    }
    if (e->button() == Qt::LeftButton && alat == Alat::Zoom) {
        sedangZoomSeret = true;
        awalZoom = e->pos();
        posisiTerakhir = e->pos();
        e->accept();
        return;
    }
    if (e->button() == Qt::LeftButton) {
        if (alat == Alat::Pilih) {
            if (sedangSeretGrip && gripMengambang) {
                posKursor = titikTertangkap(e->pos());
                selesaikanSeretGrip();
                e->accept();
                return;
            }
            const int g = gripDi(e->pos());
            if (g >= 0) {
                gripAktif = daftarGrip()[static_cast<size_t>(g)];
                sedangSeretGrip = true;
                gripMengambang = gripBergerak = false;
                posGripAwal = posKursor = gripAktif.titik;
                awalSeret = e->pos();
                kursorDiKanvas = true;
                perbaruiPetunjuk();
                perbaruiKotakUkur();
                viewport()->update();
                e->accept();
                return;
            }
            tombolKiriDitekan = true;
            sedangSeretKotak = false;
            awalSeret = posSeret = e->pos();
        } else {
            klikUkur(titikTertangkap(e->pos()), e->pos());
        }
        e->accept();
        return;
    }
    if (e->button() == Qt::RightButton) {
        if (sedangSeretGrip) {
            batalSeretGrip();
            e->accept();
            return;
        }
        if (alatGambar() || alatUbah()) {
            if (alat == Alat::Polyline && titikUkur.size() >= 2)
                selesaikanPolyline(false);
            else if (!titikUkur.empty())
                mulaiUlangUkur();
            else
                aturAlat(Alat::Pilih);
            perbaruiPetunjuk();
            perbaruiKotakUkur();
            e->accept();
            return;
        }
        if (alat == Alat::Pilih) {
            const long i = indeks.pilih(mapToScene(e->pos()), toleransiDunia(),
                                        [this](const ObjekDatar &o) { return objekTerlihat(o); });
            if (i >= 0) {
                const long ent = daftarObjek[static_cast<size_t>(i)].entitas;
                if (ent >= 0 && !tandaPilihan[static_cast<size_t>(ent)])
                    aturPilihan({ent});
            }
            emit mintaMenuKonteks(e->globalPosition().toPoint(), i);
        } else if (alat == Alat::Luas && !ukurSelesai && titikUkur.size() >= 3) {
            selesaikanLuas();                 // klik kanan = Enter
        } else if (alatBerbasisTitik() && !titikUkur.empty() && !ukurSelesai) {
            mulaiUlangUkur();
            perbaruiPetunjuk();
        } else {
            aturAlat(Alat::Pilih);
        }
        e->accept();
        return;
    }
    QGraphicsView::mousePressEvent(e);
}

void Kanvas::mouseMoveEvent(QMouseEvent *e)
{
    if (sedangMenggeser) {
        geserSebanyak(e->pos() - posisiTerakhir);
        posisiTerakhir = e->pos();
        e->accept();
        return;
    }
    if (sedangZoomSeret) {
        const QPointF jangkar = mapToScene(awalZoom);
        const int dy = e->pos().y() - posisiTerakhir.y();
        posisiTerakhir = e->pos();
        if (dy != 0) {
            perbesar(std::pow(1.01, -dy));
            geserSebanyak(awalZoom - mapFromScene(jangkar));
        }
        e->accept();
        return;
    }
    if (!punyaGambar) {
        QGraphicsView::mouseMoveEvent(e);
        return;
    }
    if (seretArea) {
        posArea = e->pos();
        viewport()->update();
        e->accept();
        return;
    }
    const QPointF p = mapToScene(e->pos());
    emit koordinatBerubah(p.x(), p.y());
    kursorDiKanvas = true;

    if (sedangSeretGrip) {
        posKursor = titikTertangkap(e->pos());
        if (!gripBergerak && (e->pos() - awalSeret).manhattanLength() > AMBANG_SERET_PIKSEL)
            gripBergerak = true;
        perbaruiKotakUkur();
        viewport()->update();
        e->accept();
        return;
    }
    if (alat == Alat::Pilih && !tombolKiriDitekan) {
        const int g = gripDi(e->pos());
        if (g != gripSorot) {
            gripSorot = g;
            viewport()->setCursor(g >= 0 ? Qt::SizeAllCursor : Qt::ArrowCursor);
            viewport()->update();
        }
    }
    if (tombolKiriDitekan && alat == Alat::Pilih) {
        posSeret = e->pos();
        if (!sedangSeretKotak && (posSeret - awalSeret).manhattanLength() > AMBANG_SERET_PIKSEL)
            sedangSeretKotak = true;
        if (sedangSeretKotak)
            viewport()->update();
        e->accept();
        return;
    }
    if (alat != Alat::Pilih && alat != Alat::Geser && alat != Alat::Zoom) {
        posKursor = titikTertangkap(e->pos());
        perbaruiKotakUkur();
        viewport()->update();
    }
    QGraphicsView::mouseMoveEvent(e);
}

void Kanvas::mouseReleaseEvent(QMouseEvent *e)
{
    if (sedangMenggeser && (e->button() == Qt::MiddleButton || e->button() == Qt::LeftButton)) {
        sedangMenggeser = false;
        kursorAlat();
        e->accept();
        return;
    }
    if (sedangZoomSeret && e->button() == Qt::LeftButton) {
        sedangZoomSeret = false;
        e->accept();
        return;
    }
    if (seretArea && e->button() == Qt::LeftButton) {
        seretArea = false;
        modePilihArea = false;
        kursorAlat();
        const QRectF area = QRectF(mapToScene(awalArea), mapToScene(e->pos())).normalized();
        perbaruiPetunjuk();
        viewport()->update();
        const bool cukup = (e->pos() - awalArea).manhattanLength() > AMBANG_SERET_PIKSEL;
        emit areaDipilih(cukup ? area : QRectF());
        e->accept();
        return;
    }
    if (sedangSeretGrip && e->button() == Qt::LeftButton) {
        if (gripBergerak)
            selesaikanSeretGrip();
        else
            gripMengambang = true;           // klik-lepas: tunggu klik tujuan
        e->accept();
        return;
    }
    if (tombolKiriDitekan && e->button() == Qt::LeftButton && alat == Alat::Pilih) {
        tombolKiriDitekan = false;
        const bool tambah = e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier);
        std::vector<long> kena;              // entitas
        if (sedangSeretKotak) {
            sedangSeretKotak = false;
            const QRectF kotak = QRectF(mapToScene(awalSeret), mapToScene(e->pos())).normalized();
            const bool penuh = e->pos().x() >= awalSeret.x();   // kiri→kanan = jendela
            std::vector<long> objekKena;
            indeks.dalamKotak(kotak, penuh, [this](const ObjekDatar &o) { return objekTerlihat(o); }, objekKena);
            std::vector<char> sudah(tandaPilihan.size(), 0);
            std::vector<char> masuk;
            if (penuh) {
                masuk.assign(daftarObjek.size(), 0);
                for (long i : objekKena)
                    masuk[static_cast<size_t>(i)] = 1;
            }
            for (long i : objekKena) {
                const long ent = daftarObjek[static_cast<size_t>(i)].entitas;
                if (ent < 0 || sudah[static_cast<size_t>(ent)])
                    continue;
                sudah[static_cast<size_t>(ent)] = 1;
                bool lolos = true;
                if (penuh)               // jendela: seluruh bagian entitas harus masuk
                    for (long j : objekEntitas(ent)) {
                        const ObjekDatar &o = daftarObjek[static_cast<size_t>(j)];
                        if (objekTerlihat(o) && !masuk[static_cast<size_t>(j)]) {
                            lolos = false;
                            break;
                        }
                    }
                if (lolos)
                    kena.push_back(ent);
            }
        } else {
            const long i = indeks.pilih(mapToScene(e->pos()), toleransiDunia(),
                                        [this](const ObjekDatar &o) { return objekTerlihat(o); });
            if (i >= 0 && daftarObjek[static_cast<size_t>(i)].entitas >= 0)
                kena.push_back(daftarObjek[static_cast<size_t>(i)].entitas);
        }
        if (tambah) {
            // Shift/Ctrl: klik membalik status; seret menambahkan
            std::vector<long> baru = daftarPilihan;
            for (long i : kena) {
                auto it = std::find(baru.begin(), baru.end(), i);
                if (it != baru.end() && kena.size() == 1)
                    baru.erase(it);
                else if (it == baru.end())
                    baru.push_back(i);
            }
            aturPilihan(baru);
        } else {
            aturPilihan(kena);
        }
        perbaruiPetunjuk();
        e->accept();
        return;
    }
    QGraphicsView::mouseReleaseEvent(e);
}

void Kanvas::mouseDoubleClickEvent(QMouseEvent *e)
{
    // Klik ganda tombol tengah = Tampilkan Semua
    if (e->button() == Qt::MiddleButton) {
        tampilkanSemua();
        e->accept();
        return;
    }
    if (e->button() == Qt::LeftButton && alat == Alat::Polyline) {
        // Klik pertama klik ganda sudah menambah titik; klik ganda = selesai
        if (titikUkur.size() >= 2)
            selesaikanPolyline(false);
        e->accept();
        return;
    }
    if (e->button() == Qt::LeftButton && alat == Alat::Luas) {
        // Klik pertama dari klik ganda sudah tercatat; klik ganda menutup bidang
        selesaikanLuas();
        e->accept();
        return;
    }
    if (e->button() == Qt::LeftButton && alat == Alat::Pilih) {
        // Perlakukan sebagai klik biasa (pilih objek di bawah kursor)
        tombolKiriDitekan = true;
        sedangSeretKotak = false;
        awalSeret = posSeret = e->pos();
        e->accept();
        return;
    }
    e->accept();
}

void Kanvas::keyPressEvent(QKeyEvent *e)
{
    if (modePilihArea && e->key() == Qt::Key_Escape) {
        modePilihArea = seretArea = false;
        perbaruiPetunjuk();
        viewport()->update();
        emit areaDipilih(QRectF());
        return;
    }
    if ((alatGambar() || alatUbah()) && !titikUkur.empty()) {
        const QString t = e->text();
        const bool angka = !t.isEmpty() && (t.at(0).isDigit() || t == QLatin1String(".") || t == QLatin1String(",")
                                            || t == QLatin1String(";") || t == QLatin1String("-"));
        if (angka && !(e->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
            ketikan += t;
            perbaruiKotakUkur();
            return;
        }
        if (e->key() == Qt::Key_Backspace) {
            if (!ketikan.isEmpty())
                ketikan.chop(1);
            else if (alat == Alat::Polyline && titikUkur.size() > 1)
                titikUkur.pop_back();
            perbaruiPetunjuk();
            perbaruiKotakUkur();
            viewport()->update();
            return;
        }
        if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
            if (!ketikan.isEmpty()) {
                if (!terapkanKetikan())
                    emit pesanStatus(QStringLiteral("Angka \"%1\" tidak dapat dipakai untuk alat %2.").arg(ketikan, namaAlat()));
                ketikan.clear();
            } else if (alat == Alat::Polyline && titikUkur.size() >= 2) {
                selesaikanPolyline(false);
            } else {
                mulaiUlangUkur();
            }
            perbaruiPetunjuk();
            perbaruiKotakUkur();
            viewport()->update();
            return;
        }
    }
    switch (e->key()) {
    case Qt::Key_Escape:
        if (sedangSeretGrip) {
            batalSeretGrip();
            return;
        }
        if (alatBerbasisTitik() && !titikUkur.empty() && !ukurSelesai)
            mulaiUlangUkur();
        else if (alat != Alat::Pilih)
            aturAlat(Alat::Pilih);
        else
            lepasPilihan();
        perbaruiPetunjuk();
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        selesaikanLuas();
        return;
    case Qt::Key_Backspace:
        if (alat == Alat::Luas && !ukurSelesai && !titikUkur.empty()) {
            titikUkur.pop_back();
            perbaruiPetunjuk();
            perbaruiKotakUkur();
            viewport()->update();
        }
        return;
    case Qt::Key_Delete:
        hapusPilihan();
        return;
    case Qt::Key_Plus:
    case Qt::Key_Equal:
        perbesar(1.25);
        return;
    case Qt::Key_Minus:
        perbesar(0.8);
        return;
    default:
        break;
    }
    QGraphicsView::keyPressEvent(e);
}

void Kanvas::leaveEvent(QEvent *e)
{
    kursorDiKanvas = false;
    tangkapKini = TitikTangkap();
    sumbuKini = Sumbu::Tidak;
    viewport()->update();
    QGraphicsView::leaveEvent(e);
}

void Kanvas::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls()) {
        for (const QUrl &u : e->mimeData()->urls())
            if (u.isLocalFile() && berkasDidukung(u.toLocalFile())) {
                e->acceptProposedAction();
                return;
            }
    }
    e->ignore();
}

void Kanvas::dragMoveEvent(QDragMoveEvent *e)
{
    e->acceptProposedAction();
}

void Kanvas::dropEvent(QDropEvent *e)
{
    for (const QUrl &u : e->mimeData()->urls()) {
        if (u.isLocalFile() && berkasDidukung(u.toLocalFile())) {
            emit berkasDijatuhkan(u.toLocalFile());
            e->acceptProposedAction();
            return;
        }
    }
}

// ---------------------------------------------------------------
// Lapisan atas: sorotan pilihan, kotak seret, grafis ukur, inferensi
// ---------------------------------------------------------------

QPointF Kanvas::kePiksel(const QPointF &dunia) const
{
    return viewportTransform().map(dunia);
}

QColor Kanvas::warnaUkur() const
{
    return gelap ? QColor(0x5F, 0xD3, 0xC6) : QColor(0x0F, 0x76, 0x6E);
}

void Kanvas::gambarLabel(QPainter *p, const QPointF &piksel, const QString &teks) const
{
    QFont f = font();
    f.setPointSizeF(f.pointSizeF() * 1.05);
    f.setBold(true);
    p->setFont(f);
    const QFontMetricsF fm(f);
    const QStringList baris = teks.split(QLatin1Char('\n'));
    double lebar = 0;
    for (const QString &b : baris)
        lebar = std::max(lebar, fm.horizontalAdvance(b));
    const double tinggi = fm.height() * baris.size();
    QRectF kotak(piksel + QPointF(12, -tinggi - 10), QSizeF(lebar + 14, tinggi + 8));
    const QRectF layar = QRectF(viewport()->rect()).adjusted(4, 4, -4, -4);
    if (kotak.right() > layar.right())
        kotak.moveRight(layar.right());
    if (kotak.top() < layar.top())
        kotak.moveTop(layar.top());
    p->setPen(QPen(warnaUkur(), 1));
    p->setBrush(gelap ? QColor(16, 18, 20, 230) : QColor(255, 253, 247, 235));
    p->drawRoundedRect(kotak, 4, 4);
    p->setPen(gelap ? QColor(0xE6, 0xF4, 0xF2) : QColor(0x0B, 0x3B, 0x37));
    for (int i = 0; i < baris.size(); ++i)
        p->drawText(QPointF(kotak.left() + 7, kotak.top() + 4 + fm.ascent() + i * fm.height()), baris[i]);
}

void Kanvas::gambarPenanda(QPainter *p) const
{
    if (!kursorDiKanvas)
        return;
    const QPointF c = kePiksel(posKursor);
    const double r = 6.0;
    QString nama;
    QColor w;

    // Garis bantu sumbu dari titik terakhir
    QPointF acuan;
    if (sumbuKini != Sumbu::Tidak && acuanSumbu(acuan)) {
        w = sumbuKini == Sumbu::X ? WARNA_SUMBU_X : WARNA_SUMBU_Y;
        QPen pena(w, 1.4, Qt::DashLine);
        p->setPen(pena);
        p->drawLine(kePiksel(acuan), c);
        nama = sumbuKini == Sumbu::X ? QStringLiteral("Sejajar sumbu merah (X)")
                                     : QStringLiteral("Sejajar sumbu hijau (Y)");
    }

    switch (tangkapKini.jenis) {
    case TitikTangkap::Jenis::Ujung:
        w = WARNA_UJUNG;
        nama = QStringLiteral("Ujung");
        p->setPen(QPen(w.darker(130), 1));
        p->setBrush(w);
        p->drawEllipse(c, r, r);
        break;
    case TitikTangkap::Jenis::Tengah:
        w = WARNA_TENGAH;
        nama = QStringLiteral("Tengah");
        p->setPen(QPen(w.darker(130), 1));
        p->setBrush(w);
        p->drawEllipse(c, r, r);
        break;
    case TitikTangkap::Jenis::Pusat:
        w = WARNA_PUSAT;
        nama = QStringLiteral("Pusat");
        p->setPen(QPen(w, 2));
        p->setBrush(Qt::NoBrush);
        p->drawEllipse(c, r + 1, r + 1);
        p->setBrush(w);
        p->drawEllipse(c, 2.0, 2.0);
        break;
    case TitikTangkap::Jenis::Sisip:
        w = WARNA_SISIP;
        nama = QStringLiteral("Titik Teks");
        p->setPen(QPen(w.darker(130), 1));
        p->setBrush(w);
        p->drawRect(QRectF(c.x() - r * 0.8, c.y() - r * 0.8, r * 1.6, r * 1.6));
        break;
    case TitikTangkap::Jenis::Terdekat:
        w = WARNA_PADA_GARIS;
        nama = QStringLiteral("Pada Garis");
        p->setPen(QPen(w.darker(130), 1));
        p->setBrush(w);
        p->drawEllipse(c, r * 0.8, r * 0.8);
        break;
    case TitikTangkap::Jenis::Tidak:
        break;
    }
    if (nama.isEmpty())
        return;

    // Tulisan kecil di samping kursor, gaya tooltip SketchUp
    QFont f = font();
    f.setPointSizeF(f.pointSizeF() * 0.9);
    p->setFont(f);
    const QFontMetricsF fm(f);
    const QRectF kotak(c + QPointF(14, 10), QSizeF(fm.horizontalAdvance(nama) + 10, fm.height() + 4));
    p->setPen(QPen(QColor(0x9C, 0x8B, 0x4E), 1));
    p->setBrush(QColor(0xFF, 0xF8, 0xD6));
    p->drawRect(kotak);
    p->setPen(QColor(0x1F, 0x29, 0x33));
    p->drawText(kotak.adjusted(5, 2, 0, 0), Qt::AlignLeft | Qt::AlignTop, nama);
}

void Kanvas::gambarPilihan(QPainter *p) const
{
    if (!daftarPilihan.empty()) {
        p->save();
        p->setTransform(viewportTransform());
        const QColor s = gelap ? QColor(0x60, 0xA5, 0xFA) : QColor(0x25, 0x63, 0xEB);
        QPen pena(s, 2.5);
        pena.setCosmetic(true);
        p->setPen(pena);
        p->setBrush(Qt::NoBrush);
        const std::vector<long> obj = objekDariPilihan();
        const size_t n = std::min(obj.size(), MAKS_SOROTAN);
        for (size_t k = 0; k < n; ++k) {
            const ObjekDatar &o = daftarObjek[static_cast<size_t>(obj[k])];
            if (!o.teks.isEmpty())
                p->drawRect(o.batas);
            else
                p->drawPath(o.jalur);
        }
        p->restore();
    }
    if (sedangSeretKotak) {
        const QRectF kotak = QRectF(awalSeret, posSeret).normalized();
        const bool penuh = posSeret.x() >= awalSeret.x();
        const QColor w = gelap ? QColor(0x60, 0xA5, 0xFA) : QColor(0x25, 0x63, 0xEB);
        QColor isi = w;
        isi.setAlpha(28);
        p->setPen(QPen(w, 1, penuh ? Qt::SolidLine : Qt::DashLine));
        p->setBrush(isi);
        p->drawRect(kotak);
    }
}

void Kanvas::gambarUkuran(QPainter *p) const
{
    const QColor w = warnaUkur();
    QPen garis(w, 1.6);
    QPen putus(w, 1.2, Qt::DashLine);
    const bool hidup = !ukurSelesai && kursorDiKanvas;
    std::vector<QPointF> t = titikUkur;
    if (hidup && alat != Alat::Koordinat && !titikUkur.empty() && objekUkur < 0)
        t.push_back(posKursor);

    auto titikKecil = [&](const QPointF &d) {
        const QPointF c = kePiksel(d);
        p->setPen(QPen(w, 1.5));
        p->setBrush(gelap ? WARNA_LATAR_GELAP : WARNA_LATAR);
        p->drawEllipse(c, 3.5, 3.5);
    };

    // Objek yang diukur (alat berbasis objek, atau Luas klik-bidang)
    if (objekUkur >= 0) {
        const ObjekDatar &o = daftarObjek[static_cast<size_t>(objekUkur)];
        p->save();
        p->setTransform(viewportTransform());
        QPen sorot(w, 3.0);
        sorot.setCosmetic(true);
        p->setPen(sorot);
        QColor isi = w;
        isi.setAlpha(alat == Alat::Luas ? 55 : 0);
        p->setBrush(isi);
        p->drawPath(o.jalur);
        p->restore();
        if ((alat == Alat::JariJari || alat == Alat::Diameter) && o.punyaPusat && !titikUkur.empty()) {
            const QPointF c = o.pusat;
            const QPointF arah = titikUkur[0] - c;
            const double l = std::hypot(arah.x(), arah.y());
            if (l > 0) {
                const QPointF u = arah / l * o.jari;
                p->setPen(garis);
                p->drawLine(kePiksel(alat == Alat::Diameter ? c - u : c), kePiksel(c + u));
                titikKecil(c);
            }
        }
        if (!titikUkur.empty())
            gambarLabel(p, kePiksel(titikUkur[0]), labelHasil);
        return;
    }

    if (t.empty())
        return;

    switch (alat) {
    case Alat::Meteran:
        if (t.size() >= 2) {
            const QPointF a = kePiksel(t[0]), b = kePiksel(t[1]);
            const QPointF siku = kePiksel(QPointF(t[1].x(), t[0].y()));
            p->setPen(QPen(WARNA_SUMBU_X, 1, Qt::DotLine));
            p->drawLine(a, siku);
            p->setPen(QPen(WARNA_SUMBU_Y, 1, Qt::DotLine));
            p->drawLine(siku, b);
            p->setPen(sumbuKini == Sumbu::X ? QPen(WARNA_SUMBU_X, 1.8)
                      : sumbuKini == Sumbu::Y ? QPen(WARNA_SUMBU_Y, 1.8) : garis);
            p->drawLine(a, b);
            titikKecil(t[0]);
            titikKecil(t[1]);
            gambarLabel(p, (a + b) / 2.0, hidup ? teksMeteran(t[0], t[1]) : labelHasil);
        } else {
            titikKecil(t[0]);
        }
        break;
    case Alat::Luas: {
        QPolygonF poli;
        for (const QPointF &q : t)
            poli << kePiksel(q);
        QColor isi = w;
        isi.setAlpha(45);
        p->setPen(garis);
        p->setBrush(isi);
        if (t.size() >= 3)
            p->drawPolygon(poli);
        else
            p->drawPolyline(poli);
        for (const QPointF &q : titikUkur)
            titikKecil(q);
        if (t.size() >= 3)
            gambarLabel(p, kePiksel(titikBerat(t)),
                        ukurSelesai ? labelHasil : QStringLiteral("Luas %1").arg(formatLuas(luasPoligon(t))));
        break;
    }
    case Alat::Koordinat:
        titikKecil(t[0]);
        p->setPen(putus);
        p->drawLine(kePiksel(t[0]) + QPointF(-14, 0), kePiksel(t[0]) + QPointF(14, 0));
        p->drawLine(kePiksel(t[0]) + QPointF(0, -14), kePiksel(t[0]) + QPointF(0, 14));
        gambarLabel(p, kePiksel(t[0]), labelHasil);
        break;
    case Alat::Sudut: {
        const QPointF o = kePiksel(t[0]);
        p->setPen(garis);
        for (size_t i = 1; i < t.size(); ++i)
            p->drawLine(o, kePiksel(t[i]));
        for (const QPointF &q : t)
            titikKecil(q);
        if (t.size() == 3) {
            const QPointF v1 = kePiksel(t[1]) - o, v2 = kePiksel(t[2]) - o;
            const double a1 = std::atan2(-v1.y(), v1.x()), a2 = std::atan2(-v2.y(), v2.x());
            double sapu = a2 - a1;
            while (sapu > PI) sapu -= 2 * PI;
            while (sapu < -PI) sapu += 2 * PI;
            const double r = 36.0;
            p->setBrush(Qt::NoBrush);
            p->drawArc(QRectF(o.x() - r, o.y() - r, 2 * r, 2 * r),
                       static_cast<int>(derajat(a1) * 16), static_cast<int>(derajat(sapu) * 16));
            gambarLabel(p, o, hidup ? QStringLiteral("%1°").arg(formatAngka(sudutDuaLengan(t[0], t[1], t[2]), 2))
                                    : labelHasil);
        }
        break;
    }
    default:
        break;
    }
}

void Kanvas::drawForeground(QPainter *painter, const QRectF &rect)
{
    QGraphicsView::drawForeground(painter, rect);
    if (!punyaGambar) {
        painter->save();
        painter->resetTransform();
        const QRect area = viewport()->rect();
        QFont f = font();
        f.setPointSizeF(f.pointSizeF() * 1.4);
        painter->setFont(f);
        painter->setPen(gelap ? QColor(0x5F, 0xD3, 0xC6) : QColor(0x0F, 0x76, 0x6E));
        painter->drawText(area.adjusted(0, -30, 0, -30), Qt::AlignCenter,
                          QStringLiteral("Seret berkas DWG atau DXF ke sini"));
        f.setPointSizeF(f.pointSizeF() / 1.4);
        painter->setFont(f);
        painter->setPen(gelap ? QColor(0xA8, 0xB3, 0xB5) : QColor(0x5B, 0x6B, 0x70));
        painter->drawText(area.adjusted(0, 20, 0, 20), Qt::AlignCenter,
                          QStringLiteral("atau klik Buka pada tab Berkas (Ctrl+O)"));
        painter->restore();
        return;
    }
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->resetTransform();
    gambarPilihan(painter);
    if (alat == Alat::Pilih) {
        if (sedangSeretGrip)
            gambarPratinjauSeret(painter);
        gambarGrip(painter);
    }
    gambarUkuran(painter);
    if (alatGambar() || alatUbah())
        gambarSketsa(painter);
    if (alatBerbasisTitik() || sedangSeretGrip)
        gambarPenanda(painter);
    if (seretArea) {
        const QRectF kotak = QRectF(awalArea, posArea).normalized();
        QColor isi(0xD9, 0x77, 0x06, 30);
        painter->setPen(QPen(QColor(0xD9, 0x77, 0x06), 1.5, Qt::DashLine));
        painter->setBrush(isi);
        painter->drawRect(kotak);
        gambarLabel(painter, kotak.bottomRight(), QStringLiteral("Area cetak"));
    }
    painter->restore();
}

// ---------------------------------------------------------------
// Penyuntingan (Fase E1)
// ---------------------------------------------------------------

namespace {
constexpr double UKURAN_GRIP = 9.0;        // piksel
constexpr size_t MAKS_PRATINJAU = 5000;
}

std::vector<Kanvas::Grip> Kanvas::daftarGrip() const
{
    std::vector<Grip> g;
    if (!bolehSunting || !dok || daftarPilihan.empty() || alat != Alat::Pilih)
        return g;
    if (daftarPilihan.size() > 1) {
        QRectF b;
        bool adaPindah = false;
        for (long e : daftarPilihan) {
            if (!sunting.bisaDipindah(e))
                continue;
            adaPindah = true;
            for (long i : objekEntitas(e)) {
                const ObjekDatar &o = daftarObjek[static_cast<size_t>(i)];
                if (!o.dihapus)
                    b = b.isNull() ? o.batas : b.united(o.batas);
            }
        }
        if (adaPindah && !b.isNull())
            g.push_back({Grip::Jenis::Pindah, b.center(), -1, -1});
        return g;
    }
    const long e = daftarPilihan.front();
    if (!sunting.bisaDipindah(e))
        return g;
    const Primitif &p = dok->ruangModel[static_cast<size_t>(e)];
    const std::string jenis = p.jenisEntitas;
    QRectF b;
    for (long i : objekEntitas(e)) {
        const ObjekDatar &o = daftarObjek[static_cast<size_t>(i)];
        if (!o.dihapus)
            b = b.isNull() ? o.batas : b.united(o.batas);
    }
    if (sunting.bisaGeserSimpul(e)) {
        for (size_t k = 0; k < p.simpul.size(); ++k)
            g.push_back({Grip::Jenis::Simpul, p.simpul[k], e, static_cast<int>(k)});
        if (jenis == "LINE" && p.simpul.size() == 2)
            g.push_back({Grip::Jenis::Pindah, (p.simpul[0] + p.simpul[1]) / 2.0, e, -1});
        else
            g.push_back({Grip::Jenis::Pindah, b.center(), e, -1});
        return g;
    }
    if (sunting.bisaUbahJari(e)) {
        g.push_back({Grip::Jenis::Pindah, p.pusat, e, -1});
        QPointF r = p.pusat + QPointF(p.jari, 0);
        if (jenis == "ARC" && !p.jalur.isEmpty())
            r = p.jalur.pointAtPercent(0.5);
        g.push_back({Grip::Jenis::Jari, r, e, -1});
        return g;
    }
    QPointF titik = b.center();
    if (jenis == "INSERT")
        titik = Penyunting::titikSisip(p);
    else if (jenis == "TEXT" || jenis == "MTEXT")
        titik = p.titikTeks;
    g.push_back({Grip::Jenis::Pindah, titik, e, -1});
    return g;
}

int Kanvas::gripDi(const QPoint &posLayar) const
{
    const std::vector<Grip> g = daftarGrip();
    int terbaik = -1;
    double jarak = UKURAN_GRIP;
    for (size_t k = 0; k < g.size(); ++k) {
        const QPointF d = kePiksel(g[k].titik) - QPointF(posLayar);
        const double j = std::max(std::fabs(d.x()), std::fabs(d.y()));
        if (j <= jarak) {
            jarak = j;
            terbaik = static_cast<int>(k);
        }
    }
    return terbaik;
}

void Kanvas::gambarGrip(QPainter *p) const
{
    const std::vector<Grip> g = daftarGrip();
    const QColor biru = gelap ? QColor(0x60, 0xA5, 0xFA) : QColor(0x25, 0x63, 0xEB);
    const QColor jingga(0xEA, 0x58, 0x0C);
    for (size_t k = 0; k < g.size(); ++k) {
        if (sedangSeretGrip && g[k].jenis == gripAktif.jenis && g[k].indeks == gripAktif.indeks
            && g[k].entitas == gripAktif.entitas)
            continue;
        const QPointF c = kePiksel(g[k].titik);
        const bool sorot = static_cast<int>(k) == gripSorot && !sedangSeretGrip;
        const double r = UKURAN_GRIP / 2.0 + (sorot ? 1.5 : 0.0);
        const QRectF kotak(c.x() - r, c.y() - r, 2 * r, 2 * r);
        switch (g[k].jenis) {
        case Grip::Jenis::Simpul:
            p->setPen(QPen(biru.darker(140), 1));
            p->setBrush(sorot ? QColor(0xEF, 0x44, 0x44) : biru);
            p->drawRect(kotak);
            break;
        case Grip::Jenis::Jari:
            p->setPen(QPen(jingga.darker(140), 1));
            p->setBrush(sorot ? QColor(0xEF, 0x44, 0x44) : jingga);
            p->drawEllipse(kotak);
            break;
        case Grip::Jenis::Pindah: {
            p->setPen(QPen(biru.darker(140), 1));
            p->setBrush(sorot ? QColor(0xEF, 0x44, 0x44) : QColor(0xFF, 0xFF, 0xFF));
            p->drawRect(kotak);
            p->setPen(QPen(sorot ? QColor(0xFF, 0xFF, 0xFF) : biru, 1.4));
            p->drawLine(QPointF(c.x() - r + 2, c.y()), QPointF(c.x() + r - 2, c.y()));
            p->drawLine(QPointF(c.x(), c.y() - r + 2), QPointF(c.x(), c.y() + r - 2));
            break;
        }
        }
    }
    if (gripSorot >= 0 && gripSorot < static_cast<int>(g.size()) && !sedangSeretGrip) {
        const Grip &h = g[static_cast<size_t>(gripSorot)];
        const QString nama = h.jenis == Grip::Jenis::Pindah ? QStringLiteral("Pindah")
                             : h.jenis == Grip::Jenis::Jari ? QStringLiteral("Jari-jari")
                                                            : QStringLiteral("Geser titik");
        gambarLabel(p, kePiksel(h.titik) + QPointF(12, -12), nama);
    }
}

void Kanvas::gambarPratinjauSeret(QPainter *p) const
{
    if (!dok)
        return;
    const QPointF d = posKursor - posGripAwal;
    QColor hantu(0xEA, 0x58, 0x0C);
    QPen pena(hantu, 1.6);
    pena.setCosmetic(true);

    p->save();
    p->setTransform(viewportTransform());
    p->setPen(pena);
    p->setBrush(Qt::NoBrush);
    if (gripAktif.jenis == Grip::Jenis::Pindah) {
        const QTransform t = QTransform::fromTranslate(d.x(), d.y());
        const std::vector<long> obj = objekDariPilihan();
        const size_t n = std::min(obj.size(), MAKS_PRATINJAU);
        for (size_t k = 0; k < n; ++k) {
            const ObjekDatar &o = daftarObjek[static_cast<size_t>(obj[k])];
            if (o.entitas >= 0 && !sunting.bisaDipindah(o.entitas))
                continue;
            if (!o.teks.isEmpty())
                p->drawRect(o.batas.translated(d));
            else
                p->drawPath(t.map(o.jalur));
        }
    } else if (gripAktif.jenis == Grip::Jenis::Simpul) {
        Primitif q = dok->ruangModel[static_cast<size_t>(gripAktif.entitas)];
        if (gripAktif.indeks >= 0 && gripAktif.indeks < static_cast<int>(q.simpul.size())) {
            q.simpul[static_cast<size_t>(gripAktif.indeks)] = posKursor;
            bangunUlangPolyline(q);
            p->drawPath(q.jalur);
        }
    } else {
        const Primitif &q = dok->ruangModel[static_cast<size_t>(gripAktif.entitas)];
        const double jariBaru = std::hypot(posKursor.x() - q.pusat.x(), posKursor.y() - q.pusat.y());
        if (q.jari > 0 && jariBaru > 0) {
            const double s = jariBaru / q.jari;
            const QTransform t = QTransform::fromTranslate(-q.pusat.x(), -q.pusat.y())
                                 * QTransform::fromScale(s, s)
                                 * QTransform::fromTranslate(q.pusat.x(), q.pusat.y());
            for (long i : objekEntitas(gripAktif.entitas))
                p->drawPath(t.map(daftarObjek[static_cast<size_t>(i)].jalur));
        }
    }
    p->restore();

    // Garis bantu dari titik awal ke kursor dan label jarak
    const QPointF a = gripAktif.jenis == Grip::Jenis::Jari
                          ? dok->ruangModel[static_cast<size_t>(gripAktif.entitas)].pusat
                          : posGripAwal;
    QPen putus(hantu, 1.2, Qt::DashLine);
    p->setPen(putus);
    p->drawLine(kePiksel(a), kePiksel(posKursor));
    const double j = std::hypot(posKursor.x() - a.x(), posKursor.y() - a.y());
    if (j > 0)
        gambarLabel(p, (kePiksel(a) + kePiksel(posKursor)) / 2.0, formatPanjang(j));
}

void Kanvas::batalSeretGrip()
{
    sedangSeretGrip = gripMengambang = gripBergerak = false;
    tangkapKini = TitikTangkap();
    sumbuKini = Sumbu::Tidak;
    perbaruiPetunjuk();
    perbaruiKotakUkur();
    viewport()->update();
}

void Kanvas::selesaikanSeretGrip()
{
    const Grip g = gripAktif;
    const QPointF tujuan = posKursor;
    batalSeretGrip();
    if (!dok)
        return;
    std::vector<long> berubah;
    switch (g.jenis) {
    case Grip::Jenis::Pindah: {
        std::vector<long> ent;
        std::map<std::string, int> tertinggal;
        for (long e : daftarPilihan) {
            if (sunting.bisaDipindah(e))
                ent.push_back(e);
            else
                ++tertinggal[dok->ruangModel[static_cast<size_t>(e)].jenisEntitas];
        }
        berubah = sunting.pindah(ent, tujuan - posGripAwal);
        if (!tertinggal.empty() && !berubah.empty()) {
            QStringList bagian;
            for (const auto &[j, n] : tertinggal)
                bagian << QStringLiteral("%1 %2").arg(n).arg(QString::fromStdString(j));
            emit pesanStatus(QStringLiteral("%1 objek dipindah; tidak ikut dipindah: %2 (di fase ini hanya dapat dihapus)")
                                 .arg(ent.size()).arg(bagian.join(QStringLiteral(", "))));
        }
        break;
    }
    case Grip::Jenis::Simpul:
        berubah = sunting.geserSimpul(g.entitas, g.indeks, tujuan);
        break;
    case Grip::Jenis::Jari: {
        const QPointF c = dok->ruangModel[static_cast<size_t>(g.entitas)].pusat;
        berubah = sunting.ubahJari(g.entitas, std::hypot(tujuan.x() - c.x(), tujuan.y() - c.y()));
        break;
    }
    }
    if (berubah.empty())
        return;
    segarkanEntitas(berubah);
    emit dokumenBerubah();
    emit pilihanBerubah();
}

void Kanvas::segarkanEntitas(const std::vector<long> &indeksBerubah)
{
    if (!dok)
        return;
    std::set<long> pemilik;
    for (long i : indeksBerubah) {
        if (i < 0 || i >= static_cast<long>(dok->ruangModel.size()))
            continue;
        const long ind = dok->ruangModel[static_cast<size_t>(i)].induk;
        pemilik.insert(ind >= 0 ? ind : i);
    }
    std::set<long> emberUbah;
    for (long e : pemilik) {
        for (long i : objekPerEntitas[static_cast<size_t>(e)]) {
            daftarObjek[static_cast<size_t>(i)].dihapus = true;
            if (emberObjek[static_cast<size_t>(i)] >= 0)
                emberUbah.insert(emberObjek[static_cast<size_t>(i)]);
        }
        objekPerEntitas[static_cast<size_t>(e)].clear();
        if (dok->ruangModel[static_cast<size_t>(e)].dihapus)
            continue;
        std::vector<ObjekDatar> baru = ratakanEntitas(*dok, e);
        for (ObjekDatar &o : baru) {
            o.entitas = e;
            const long n = static_cast<long>(daftarObjek.size());
            const KunciEmber k = buatKunciEmber(o, batasUtama);
            auto it = indeksEmber.find(k);
            if (it == indeksEmber.end()) {
                Ember em;
                const Lapisan *l = dok->cariLapisan(o.lapisan);
                em.lapisan = QString::fromStdString(l ? l->nama : o.lapisan);
                em.warna = QColor::fromRgb(o.warna);
                em.isian = o.isian;
                em.latar = o.latar;
                em.dimensi = o.dimensi;
                itemEmber.push_back(buatItemEmber(em));
                anggotaEmber.emplace_back();
                it = indeksEmber.emplace(k, static_cast<long>(itemEmber.size()) - 1).first;
            }
            const long b = it->second;
            anggotaEmber[static_cast<size_t>(b)].push_back(n);
            emberObjek.push_back(b);
            emberUbah.insert(b);
            daftarObjek.push_back(std::move(o));
            objekPerEntitas[static_cast<size_t>(e)].push_back(n);
            indeks.tambah(n);
        }
    }
    for (long b : emberUbah) {
        std::vector<long> &anggota = anggotaEmber[static_cast<size_t>(b)];
        std::vector<long> sisa;
        sisa.reserve(anggota.size());
        QPainterPath jalur;
        QGraphicsPathItem *item = itemEmber[static_cast<size_t>(b)];
        if (item->data(DATA_ISIAN).toBool())
            jalur.setFillRule(Qt::WindingFill);
        for (long i : anggota) {
            const ObjekDatar &o = daftarObjek[static_cast<size_t>(i)];
            if (o.dihapus)
                continue;
            sisa.push_back(i);
            jalur.addPath(o.jalur);
        }
        anggota.swap(sisa);
        item->setPath(jalur);
    }
    perbaruiTampilItem();
    aturPilihan(std::vector<long>(daftarPilihan));
}

void Kanvas::aturIzinSunting(bool izin)
{
    if (bolehSunting == izin)
        return;
    if (!izin && sedangSeretGrip)
        batalSeretGrip();
    bolehSunting = izin;
    viewport()->update();
}

void Kanvas::hapusPilihan()
{
    if (!bolehSunting || sedangSeretGrip || daftarPilihan.empty())
        return;
    const std::vector<long> berubah = sunting.hapus(daftarPilihan);
    if (berubah.empty())
        return;
    segarkanEntitas(berubah);
    aturPilihan({});
    perbaruiPetunjuk();
    emit dokumenBerubah();
}

void Kanvas::urungkan()
{
    if (sedangSeretGrip)
        batalSeretGrip();
    const std::vector<long> berubah = sunting.urungkan();
    if (berubah.empty())
        return;
    segarkanEntitas(berubah);
    perbaruiPetunjuk();
    emit dokumenBerubah();
}

void Kanvas::ulangi()
{
    if (sedangSeretGrip)
        batalSeretGrip();
    const std::vector<long> berubah = sunting.ulangi();
    if (berubah.empty())
        return;
    segarkanEntitas(berubah);
    perbaruiPetunjuk();
    emit dokumenBerubah();
}

// ---------------------------------------------------------------
// Fase E2/E3: alat gambar dan alat ubah
// ---------------------------------------------------------------

bool Kanvas::alatGambar() const
{
    return alat == Alat::Garis || alat == Alat::Polyline || alat == Alat::Persegi || alat == Alat::Lingkaran
           || alat == Alat::Busur || alat == Alat::Teks;
}

bool Kanvas::alatUbah() const
{
    return alat == Alat::Pindah || alat == Alat::Salin || alat == Alat::Putar || alat == Alat::Skala
           || alat == Alat::Cermin;
}

void Kanvas::aturLapisanAktif(const std::string &nama)
{
    lapisanAktifNama = nama.empty() ? std::string("0") : nama;
    perbaruiPetunjuk();
}

void Kanvas::terimaPerubahan(const std::vector<long> &berubah)
{
    if (!dok || berubah.empty())
        return;
    if (objekPerEntitas.size() < dok->ruangModel.size())
        objekPerEntitas.resize(dok->ruangModel.size());
    if (tandaPilihan.size() < dok->ruangModel.size())
        tandaPilihan.resize(dok->ruangModel.size(), 0);
    segarkanEntitas(berubah);
    emit dokumenBerubah();
    emit pilihanBerubah();
}

void Kanvas::tambahObjek(std::vector<Primitif> baru, const QString &nama)
{
    if (!dok || baru.empty())
        return;
    terimaPerubahan(sunting.tambah(std::move(baru), nama));
}

void Kanvas::selesaikanPolyline(bool tutup)
{
    std::vector<QPointF> t = titikUkur;
    // Buang titik kembar berurutan
    std::vector<QPointF> bersih;
    for (const QPointF &q : t)
        if (bersih.empty() || QLineF(bersih.back(), q).length() > 1e-9)
            bersih.push_back(q);
    if (tutup && bersih.size() > 2 && QLineF(bersih.front(), bersih.back()).length() < 1e-9)
        bersih.pop_back();
    mulaiUlangUkur();
    if (bersih.size() < 2 || (tutup && bersih.size() < 3))
        return;
    tambahObjek({buatPolyline(bersih, {}, tutup, lapisanAktifNama)},
                tutup ? QStringLiteral("Polyline tertutup") : QStringLiteral("Polyline"));
    perbaruiPetunjuk();
}

QTransform Kanvas::transformasiUbah(const QPointF &kursor) const
{
    if (titikUkur.empty())
        return QTransform();
    const QPointF b = titikUkur.front();
    const QTransform ke = QTransform::fromTranslate(-b.x(), -b.y());
    const QTransform balik = QTransform::fromTranslate(b.x(), b.y());
    switch (alat) {
    case Alat::Pindah:
    case Alat::Salin:
        return QTransform::fromTranslate(kursor.x() - b.x(), kursor.y() - b.y());
    case Alat::Putar: {
        const double a = std::atan2(kursor.y() - b.y(), kursor.x() - b.x());
        return ke * QTransform().rotateRadians(a) * balik;
    }
    case Alat::Skala: {
        if (titikUkur.size() < 2)
            return QTransform();
        const double acuan = QLineF(b, titikUkur[1]).length();
        const double baru = QLineF(b, kursor).length();
        if (acuan < 1e-12 || baru < 1e-12)
            return QTransform();
        const double f = baru / acuan;
        return ke * QTransform::fromScale(f, f) * balik;
    }
    case Alat::Cermin: {
        if (QLineF(b, kursor).length() < 1e-12)
            return QTransform();
        const double phi = std::atan2(kursor.y() - b.y(), kursor.x() - b.x());
        const double c2 = std::cos(2 * phi), s2 = std::sin(2 * phi);
        return ke * QTransform(c2, s2, s2, -c2, 0, 0) * balik;
    }
    default:
        return QTransform();
    }
}

void Kanvas::klikSunting(const QPointF &titik, const QPoint &posLayar)
{
    if (!dok)
        return;
    if (!bolehSunting) {
        emit pesanStatus(QStringLiteral("Alat gambar dan ubah memerlukan TELISIK berlisensi (Bantuan > Aktivasi)."));
        return;
    }
    ketikan.clear();
    const std::string &lap = lapisanAktifNama;
    switch (alat) {
    case Alat::Garis:
        if (!titikUkur.empty() && QLineF(titikUkur.back(), titik).length() > 1e-9) {
            tambahObjek({buatGaris(titikUkur.back(), titik, lap)}, QStringLiteral("Garis"));
            titikUkur = {titik};
        } else if (titikUkur.empty()) {
            titikUkur.push_back(titik);
        }
        break;
    case Alat::Polyline:
        if (titikUkur.size() >= 3 && QLineF(kePiksel(titikUkur.front()), QPointF(posLayar)).length() <= TOLERANSI_PIKSEL) {
            selesaikanPolyline(true);
            return;
        }
        if (titikUkur.empty() || QLineF(titikUkur.back(), titik).length() > 1e-9)
            titikUkur.push_back(titik);
        break;
    case Alat::Persegi:
        if (titikUkur.empty()) {
            titikUkur.push_back(titik);
        } else {
            const QPointF a = titikUkur.front();
            mulaiUlangUkur();
            if (std::fabs(titik.x() - a.x()) > 1e-9 && std::fabs(titik.y() - a.y()) > 1e-9)
                tambahObjek({buatPolyline({a, QPointF(titik.x(), a.y()), titik, QPointF(a.x(), titik.y())}, {}, true, lap)},
                            QStringLiteral("Persegi"));
        }
        break;
    case Alat::Lingkaran:
        if (titikUkur.empty()) {
            titikUkur.push_back(titik);
        } else {
            const QPointF c = titikUkur.front();
            const double r = QLineF(c, titik).length();
            mulaiUlangUkur();
            if (r > 1e-9)
                tambahObjek({buatLingkaran(c, r, lap)}, QStringLiteral("Lingkaran"));
        }
        break;
    case Alat::Busur:
        titikUkur.push_back(titik);
        if (titikUkur.size() == 3) {
            QPointF c;
            double r, a0, sapu;
            const bool ok = busurTigaTitik(titikUkur[0], titikUkur[1], titikUkur[2], &c, &r, &a0, &sapu);
            mulaiUlangUkur();
            if (ok)
                tambahObjek({buatBusur(c, r, a0, sapu, lap)}, QStringLiteral("Busur"));
            else
                emit pesanStatus(QStringLiteral("Tiga titik busur segaris — busur tidak dibuat."));
        }
        break;
    case Alat::Teks: {
        if (tinggiTeksTerakhir <= 0)
            tinggiTeksTerakhir = std::max(toleransiDunia() * 2.0, 1e-6);
        QDialog dlg(this);
        dlg.setWindowTitle(QStringLiteral("Teks Baru"));
        auto *form = new QFormLayout(&dlg);
        auto *isi = new QLineEdit;
        auto *tinggi = new QDoubleSpinBox;
        tinggi->setDecimals(3);
        tinggi->setRange(0.001, 1e7);
        tinggi->setValue(tinggiTeksTerakhir);
        auto *sudut = new QDoubleSpinBox;
        sudut->setDecimals(2);
        sudut->setRange(-360.0, 360.0);
        sudut->setSuffix(QStringLiteral("°"));
        form->addRow(QStringLiteral("Isi teks"), isi);
        form->addRow(QStringLiteral("Tinggi huruf"), tinggi);
        form->addRow(QStringLiteral("Sudut"), sudut);
        auto *tombol = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        tombol->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Buat"));
        tombol->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Batal"));
        form->addRow(tombol);
        connect(tombol, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(tombol, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        isi->setFocus();
        if (dlg.exec() == QDialog::Accepted && !isi->text().trimmed().isEmpty()) {
            tinggiTeksTerakhir = tinggi->value();
            tambahObjek({buatTeks(titik, isi->text(), tinggi->value(), sudut->value(), lap)}, QStringLiteral("Teks"));
        }
        mulaiUlangUkur();
        break;
    }
    case Alat::Pindah:
    case Alat::Salin:
    case Alat::Putar:
    case Alat::Skala:
    case Alat::Cermin: {
        if (daftarPilihan.empty()) {
            emit pesanStatus(QStringLiteral("Pilih objek dulu sebelum memakai alat %1.").arg(namaAlat()));
            return;
        }
        const size_t perlu = (alat == Alat::Skala) ? 3 : 2;
        if (titikUkur.size() + 1 < perlu) {
            if (alat == Alat::Skala && titikUkur.size() == 1 && QLineF(titikUkur[0], titik).length() < 1e-9)
                return;   // titik acuan tidak boleh sama dengan titik dasar
            titikUkur.push_back(titik);
            break;
        }
        const QTransform t = transformasiUbah(titik);
        if (t.isIdentity())
            break;
        int dilewati = 0;
        std::vector<long> berubah;
        std::vector<long> salinanBaru;
        switch (alat) {
        case Alat::Pindah:
            berubah = sunting.pindah(daftarPilihan, QPointF(t.dx(), t.dy()));
            break;
        case Alat::Salin:
            berubah = sunting.salin(daftarPilihan, t, QStringLiteral("Salin %1 objek").arg(daftarPilihan.size()),
                                    &salinanBaru, &dilewati);
            break;
        case Alat::Putar:
            berubah = sunting.ubahBentuk(daftarPilihan, t, QStringLiteral("Putar %1 objek").arg(daftarPilihan.size()), &dilewati);
            break;
        case Alat::Skala:
            berubah = sunting.ubahBentuk(daftarPilihan, t, QStringLiteral("Skala %1 objek").arg(daftarPilihan.size()), &dilewati);
            break;
        case Alat::Cermin: {
            berubah = sunting.salin(daftarPilihan, t, QStringLiteral("Cermin %1 objek").arg(daftarPilihan.size()),
                                    &salinanBaru, &dilewati);
            const bool hapusAsli = QGuiApplication::keyboardModifiers() & Qt::ControlModifier;
            if (hapusAsli && !berubah.empty()) {
                terimaPerubahan(berubah);
                berubah = sunting.hapus(daftarPilihan);
                terimaPerubahan(berubah);
                aturPilihan(salinanBaru);
                berubah.clear();
            }
            break;
        }
        default:
            break;
        }
        terimaPerubahan(berubah);
        if (dilewati > 0)
            emit pesanStatus(QStringLiteral("%1 objek dilewati: jenisnya belum dapat di-%2 (hanya dapat dipindah/disalin).")
                                 .arg(dilewati).arg(namaAlat().toLower()));
        if (alat == Alat::Salin)
            titikUkur.resize(1);           // salin berulang dari titik dasar yang sama
        else
            mulaiUlangUkur();
        break;
    }
    default:
        break;
    }
    perbaruiPetunjuk();
    perbaruiKotakUkur();
    viewport()->update();
}

bool Kanvas::terapkanKetikan()
{
    QString k = ketikan.trimmed();
    k.replace(QLatin1Char(','), QLatin1Char('.'));
    const QStringList bagian = k.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    std::vector<double> v;
    for (const QString &b : bagian) {
        bool ok = false;
        const double x = b.trimmed().toDouble(&ok);
        if (!ok)
            return false;
        v.push_back(x);
    }
    if (v.empty() || titikUkur.empty())
        return false;
    const QPointF a = titikUkur.back();
    auto arah = [&]() {
        QPointF d = posKursor - a;
        const double l = std::hypot(d.x(), d.y());
        return l > 1e-12 ? d / l : QPointF(1, 0);
    };
    switch (alat) {
    case Alat::Garis:
    case Alat::Polyline:
    case Alat::Pindah:
    case Alat::Salin:
        if (v[0] <= 0 && alat != Alat::Pindah && alat != Alat::Salin)
            return false;
        klikSunting((alat == Alat::Pindah || alat == Alat::Salin ? titikUkur.front() : a) + arah() * v[0], QPoint(-10000, -10000));
        return true;
    case Alat::Persegi: {
        const double w = std::fabs(v[0]);
        const double h = v.size() > 1 ? std::fabs(v[1]) : w;
        if (w <= 0 || h <= 0)
            return false;
        const double sx = posKursor.x() < a.x() ? -1.0 : 1.0;
        const double sy = posKursor.y() < a.y() ? -1.0 : 1.0;
        klikSunting(a + QPointF(sx * w, sy * h), QPoint(-10000, -10000));
        return true;
    }
    case Alat::Lingkaran:
        if (v[0] <= 0)
            return false;
        klikSunting(a + arah() * v[0], QPoint(-10000, -10000));
        return true;
    case Alat::Putar: {
        const double rad = v[0] * PI / 180.0;
        klikSunting(titikUkur.front() + QPointF(std::cos(rad), std::sin(rad)) * std::max(1.0, toleransiDunia() * 10),
                    QPoint(-10000, -10000));
        return true;
    }
    case Alat::Skala: {
        if (v[0] <= 0)
            return false;
        const QPointF b = titikUkur.front();
        const QPointF ref = titikUkur.size() >= 2 ? titikUkur[1] : b + QPointF(1, 0);
        if (titikUkur.size() < 2)
            titikUkur.push_back(ref);
        const QPointF d = ref - b;
        klikSunting(b + d * v[0], QPoint(-10000, -10000));
        return true;
    }
    default:
        return false;
    }
}

void Kanvas::gambarSketsa(QPainter *p) const
{
    if (titikUkur.empty())
        return;
    const QColor w = warnaUkur();
    QPen garis(w, 1.6);
    const bool hidup = kursorDiKanvas;
    const QPointF k = posKursor;
    auto titikKecil = [&](const QPointF &d) {
        p->setPen(QPen(w, 1.5));
        p->setBrush(gelap ? WARNA_LATAR_GELAP : WARNA_LATAR);
        p->drawEllipse(kePiksel(d), 3.5, 3.5);
    };
    p->setBrush(Qt::NoBrush);
    switch (alat) {
    case Alat::Garis:
    case Alat::Polyline: {
        QPolygonF poli;
        for (const QPointF &q : titikUkur)
            poli << kePiksel(q);
        if (hidup)
            poli << kePiksel(k);
        p->setPen(garis);
        p->drawPolyline(poli);
        for (const QPointF &q : titikUkur)
            titikKecil(q);
        if (hidup)
            gambarLabel(p, kePiksel(k), formatPanjang(QLineF(titikUkur.back(), k).length()));
        break;
    }
    case Alat::Persegi:
        if (hidup) {
            const QPointF a = titikUkur.front();
            p->setPen(garis);
            p->drawPolygon(QPolygonF({kePiksel(a), kePiksel(QPointF(k.x(), a.y())), kePiksel(k), kePiksel(QPointF(a.x(), k.y()))}));
            gambarLabel(p, kePiksel(k), QStringLiteral("%1 × %2").arg(formatAngka(std::fabs(k.x() - a.x()), 2),
                                                                         formatAngka(std::fabs(k.y() - a.y()), 2)));
        }
        break;
    case Alat::Lingkaran:
        if (hidup) {
            const QPointF c = titikUkur.front();
            const double r = QLineF(c, k).length();
            p->save();
            p->setTransform(viewportTransform());
            QPen pena(w, 1.6);
            pena.setCosmetic(true);
            p->setPen(pena);
            p->drawEllipse(c, r, r);
            p->restore();
            p->setPen(QPen(w, 1, Qt::DashLine));
            p->drawLine(kePiksel(c), kePiksel(k));
            titikKecil(c);
            gambarLabel(p, kePiksel(k), QStringLiteral("R %1").arg(formatPanjang(r)));
        }
        break;
    case Alat::Busur: {
        for (const QPointF &q : titikUkur)
            titikKecil(q);
        if (!hidup)
            break;
        if (titikUkur.size() == 1) {
            p->setPen(QPen(w, 1, Qt::DashLine));
            p->drawLine(kePiksel(titikUkur[0]), kePiksel(k));
        } else {
            QPointF c;
            double r, a0, sapu;
            if (busurTigaTitik(titikUkur[0], titikUkur[1], k, &c, &r, &a0, &sapu)) {
                QPainterPath j;
                tambahBusur(j, c, r, a0, sapu, true);
                p->save();
                p->setTransform(viewportTransform());
                QPen pena(w, 1.6);
                pena.setCosmetic(true);
                p->setPen(pena);
                p->drawPath(j);
                p->restore();
                gambarLabel(p, kePiksel(k), QStringLiteral("R %1").arg(formatPanjang(r)));
            }
        }
        break;
    }
    case Alat::Pindah:
    case Alat::Salin:
    case Alat::Putar:
    case Alat::Skala:
    case Alat::Cermin: {
        const QPointF b = titikUkur.front();
        titikKecil(b);
        if (alat == Alat::Skala && titikUkur.size() >= 2) {
            p->setPen(QPen(w, 1, Qt::DotLine));
            p->drawLine(kePiksel(b), kePiksel(titikUkur[1]));
            titikKecil(titikUkur[1]);
        }
        if (!hidup)
            break;
        p->setPen(QPen(w, 1, Qt::DashLine));
        p->drawLine(kePiksel(b), kePiksel(k));
        if (alat == Alat::Skala && titikUkur.size() < 2)
            break;
        const QTransform t = transformasiUbah(k);
        // Bayangan objek terpilih setelah diubah
        p->save();
        p->setTransform(t * viewportTransform());
        QColor hantu = gelap ? QColor(0x60, 0xA5, 0xFA) : QColor(0x25, 0x63, 0xEB);
        QPen pena(hantu, 1.4);
        pena.setCosmetic(true);
        p->setPen(pena);
        const std::vector<long> obj = objekDariPilihan();
        const size_t n = std::min<size_t>(obj.size(), 5000);
        for (size_t i = 0; i < n; ++i) {
            const ObjekDatar &o = daftarObjek[static_cast<size_t>(obj[i])];
            if (!o.teks.isEmpty())
                p->drawRect(o.batas);
            else
                p->drawPath(o.jalur);
        }
        p->restore();
        QString label;
        if (alat == Alat::Pindah || alat == Alat::Salin)
            label = formatPanjang(QLineF(b, k).length());
        else if (alat == Alat::Putar)
            label = QStringLiteral("%1°").arg(formatAngka(derajat(std::atan2(k.y() - b.y(), k.x() - b.x())), 2));
        else if (alat == Alat::Skala) {
            const double acuan = QLineF(b, titikUkur[1]).length();
            label = acuan > 0 ? QStringLiteral("× %1").arg(formatAngka(QLineF(b, k).length() / acuan, 4)) : QString();
        } else
            label = QStringLiteral("Garis cermin");
        if (!label.isEmpty())
            gambarLabel(p, kePiksel(k), label);
        break;
    }
    default:
        break;
    }
}

// ---------------------------------------------------------------
// Cetak
// ---------------------------------------------------------------

std::vector<ItemCetak> Kanvas::itemUntukCetak() const
{
    std::vector<ItemCetak> hasil;
    for (QGraphicsPathItem *item : itemEmber) {
        if (!item || !item->isVisible() || item->path().isEmpty())
            continue;
        ItemCetak c;
        c.jalur = item->path();
        c.warna = item->data(DATA_WARNA).value<QColor>();
        c.isian = item->data(DATA_ISIAN).toBool();
        c.latar = item->zValue() < 0;
        hasil.push_back(std::move(c));
    }
    return hasil;
}

QRectF Kanvas::areaTampilan() const
{
    return mapToScene(viewport()->rect()).boundingRect();
}

void Kanvas::mulaiPilihArea()
{
    if (sedangSeretGrip)
        batalSeretGrip();
    modePilihArea = true;
    seretArea = false;
    viewport()->setCursor(Qt::CrossCursor);
    perbaruiPetunjuk();
    setFocus();
}
