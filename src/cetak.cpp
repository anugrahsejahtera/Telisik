#include "cetak.h"
#include "dokumen.h"
#include "kanvas.h"
#include "warna_aci.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPrintPreviewDialog>
#include <QPrinter>
#include <QPrinterInfo>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QVBoxLayout>

#include <cmath>

namespace {

constexpr double TEPI_MM = 10.0;          // jarak bingkai dari tepi kertas
constexpr double SELA_MM = 3.0;           // jarak gambar dari bingkai
constexpr double TINGGI_ETIKET_MM = 32.0;
const QString PDF = QStringLiteral("Simpan sebagai PDF");

struct Kertas {
    const char *nama;
    QPageSize::PageSizeId id;
};
const Kertas DAFTAR_KERTAS[] = {
    {"A4", QPageSize::A4}, {"A3", QPageSize::A3}, {"A2", QPageSize::A2},
    {"A1", QPageSize::A1}, {"A0", QPageSize::A0}, {"F4 / Folio", QPageSize::Folio},
    {"Letter", QPageSize::Letter}, {"Legal", QPageSize::Legal},
};

struct Satuan {
    const char *nama;
    double mm;
};
const Satuan DAFTAR_SATUAN[] = {
    {"milimeter (mm)", 1.0}, {"sentimeter (cm)", 10.0}, {"meter (m)", 1000.0},
    {"inci", 25.4}, {"kaki", 304.8},
};

} // namespace

DialogCetak::DialogCetak(Kanvas *k, QWidget *induk) : QDialog(induk), kanvas(k)
{
    setWindowTitle(QStringLiteral("Cetak / PDF"));
    QSettings s;
    auto *utama = new QVBoxLayout(this);

    // --- Printer & kertas ---
    auto *grupPrinter = new QGroupBox(QStringLiteral("Printer dan kertas"));
    auto *fp = new QFormLayout(grupPrinter);
    pilihPrinter = new QComboBox;
    pilihPrinter->addItem(PDF);
    const QStringList printer = QPrinterInfo::availablePrinterNames();
    pilihPrinter->addItems(printer);
    const QString printerTersimpan = s.value(QStringLiteral("cetak/printer"), PDF).toString();
    pilihPrinter->setCurrentText(pilihPrinter->findText(printerTersimpan) >= 0 ? printerTersimpan : PDF);
    pilihKertas = new QComboBox;
    for (const Kertas &kt : DAFTAR_KERTAS)
        pilihKertas->addItem(QString::fromUtf8(kt.nama));
    pilihKertas->setCurrentIndex(std::clamp(s.value(QStringLiteral("cetak/kertas"), 1).toInt(), 0, pilihKertas->count() - 1));
    pilihOrientasi = new QComboBox;
    pilihOrientasi->addItems({QStringLiteral("Lanskap (mendatar)"), QStringLiteral("Potret (tegak)")});
    pilihOrientasi->setCurrentIndex(s.value(QStringLiteral("cetak/orientasi"), 0).toInt() == 1 ? 1 : 0);
    fp->addRow(QStringLiteral("Printer"), pilihPrinter);
    fp->addRow(QStringLiteral("Kertas"), pilihKertas);
    fp->addRow(QStringLiteral("Orientasi"), pilihOrientasi);
    utama->addWidget(grupPrinter);

    // --- Area ---
    auto *grupArea = new QGroupBox(QStringLiteral("Area cetak"));
    auto *va = new QVBoxLayout(grupArea);
    areaSemua = new QRadioButton(QStringLiteral("Seluruh gambar"));
    areaLayar = new QRadioButton(QStringLiteral("Tampilan layar sekarang"));
    areaKotak = new QRadioButton(QStringLiteral("Kotak yang ditarik di kanvas"));
    areaSemua->setChecked(true);
    auto *barisKotak = new QHBoxLayout;
    auto *tTarik = new QPushButton(QStringLiteral("Tarik Area…"));
    labelKotak = new QLabel(QStringLiteral("(belum ditarik)"));
    barisKotak->addWidget(areaKotak);
    barisKotak->addWidget(tTarik);
    barisKotak->addWidget(labelKotak, 1);
    va->addWidget(areaSemua);
    va->addWidget(areaLayar);
    va->addLayout(barisKotak);
    utama->addWidget(grupArea);
    connect(tTarik, &QPushButton::clicked, this, [this] {
        simpanPilihan();
        done(PilihJendela);
    });

    // --- Skala & tampilan ---
    auto *grupSkala = new QGroupBox(QStringLiteral("Skala dan garis"));
    auto *fs = new QFormLayout(grupSkala);
    pilihSkala = new QComboBox;
    pilihSkala->setEditable(true);
    pilihSkala->addItems({QStringLiteral("Pas ke kertas"), QStringLiteral("1:1"), QStringLiteral("1:2"),
                          QStringLiteral("1:5"), QStringLiteral("1:10"), QStringLiteral("1:20"),
                          QStringLiteral("1:25"), QStringLiteral("1:50"), QStringLiteral("1:100"),
                          QStringLiteral("1:200"), QStringLiteral("1:250"), QStringLiteral("1:500"),
                          QStringLiteral("1:1000"), QStringLiteral("1:2000"), QStringLiteral("1:5000")});
    pilihSkala->setCurrentText(s.value(QStringLiteral("cetak/skala"), QStringLiteral("Pas ke kertas")).toString());
    pilihSatuan = new QComboBox;
    for (const Satuan &st : DAFTAR_SATUAN)
        pilihSatuan->addItem(QString::fromUtf8(st.nama));
    const double faktor = faktorSatuanMeter(kanvas ? kanvas->kodeSatuanGambar() : 0) * 1000.0;
    int indeksSatuan = s.value(QStringLiteral("cetak/satuan"), 0).toInt();
    for (int i = 0; i < static_cast<int>(std::size(DAFTAR_SATUAN)); ++i)
        if (faktor > 0 && std::fabs(DAFTAR_SATUAN[i].mm - faktor) < 1e-9)
            indeksSatuan = i;
    pilihSatuan->setCurrentIndex(std::clamp(indeksSatuan, 0, pilihSatuan->count() - 1));
    hitamPutih = new QCheckBox(QStringLiteral("Cetak hitam-putih (semua garis hitam)"));
    hitamPutih->setChecked(s.value(QStringLiteral("cetak/hitamPutih"), true).toBool());
    tebalGaris = new QDoubleSpinBox;
    tebalGaris->setRange(0.05, 2.0);
    tebalGaris->setDecimals(2);
    tebalGaris->setSingleStep(0.05);
    tebalGaris->setSuffix(QStringLiteral(" mm"));
    tebalGaris->setValue(s.value(QStringLiteral("cetak/tebal"), 0.18).toDouble());
    fs->addRow(QStringLiteral("Skala"), pilihSkala);
    fs->addRow(QStringLiteral("Satuan gambar"), pilihSatuan);
    fs->addRow(QStringLiteral("Tebal garis"), tebalGaris);
    fs->addRow(QString(), hitamPutih);
    utama->addWidget(grupSkala);

    // --- Etiket ---
    auto *grupEtiket = new QGroupBox(QStringLiteral("Etiket (kotak keterangan)"));
    auto *fe = new QFormLayout(grupEtiket);
    pakaiEtiket = new QCheckBox(QStringLiteral("Cetak bingkai dan etiket"));
    pakaiEtiket->setChecked(s.value(QStringLiteral("cetak/etiket"), true).toBool());
    isiJudul = new QLineEdit(s.value(QStringLiteral("cetak/judul")).toString());
    isiJudul->setPlaceholderText(QStringLiteral("mis. DENAH LANTAI 1"));
    isiDigambar = new QLineEdit(s.value(QStringLiteral("cetak/digambar")).toString());
    isiDiperiksa = new QLineEdit(s.value(QStringLiteral("cetak/diperiksa")).toString());
    isiLembar = new QLineEdit(s.value(QStringLiteral("cetak/lembar"), QStringLiteral("1/1")).toString());
    fe->addRow(QString(), pakaiEtiket);
    fe->addRow(QStringLiteral("Judul gambar"), isiJudul);
    fe->addRow(QStringLiteral("Digambar"), isiDigambar);
    fe->addRow(QStringLiteral("Diperiksa"), isiDiperiksa);
    fe->addRow(QStringLiteral("Lembar"), isiLembar);
    utama->addWidget(grupEtiket);

    ringkasan = new QLabel;
    ringkasan->setWordWrap(true);
    utama->addWidget(ringkasan);

    auto *tombol = new QDialogButtonBox;
    auto *tPratinjau = tombol->addButton(QStringLiteral("Pratinjau…"), QDialogButtonBox::ActionRole);
    auto *tCetak = tombol->addButton(QStringLiteral("Cetak"), QDialogButtonBox::AcceptRole);
    tombol->addButton(QStringLiteral("Tutup"), QDialogButtonBox::RejectRole);
    tCetak->setDefault(true);
    utama->addWidget(tombol);
    connect(tPratinjau, &QPushButton::clicked, this, &DialogCetak::pratinjau);
    connect(tCetak, &QPushButton::clicked, this, &DialogCetak::cetak);
    connect(tombol, &QDialogButtonBox::rejected, this, [this] {
        simpanPilihan();
        reject();
    });

    for (QComboBox *c : {pilihPrinter, pilihKertas, pilihOrientasi, pilihSatuan})
        connect(c, &QComboBox::currentIndexChanged, this, &DialogCetak::perbaruiRingkasan);
    connect(pilihSkala, &QComboBox::currentTextChanged, this, &DialogCetak::perbaruiRingkasan);
    for (QRadioButton *r : {areaSemua, areaLayar, areaKotak})
        connect(r, &QRadioButton::toggled, this, &DialogCetak::perbaruiRingkasan);
    connect(pakaiEtiket, &QCheckBox::toggled, this, &DialogCetak::perbaruiRingkasan);
    connect(pilihPrinter, &QComboBox::currentTextChanged, this, [this](const QString &t) {
        pilihPrinter->setToolTip(t == PDF ? QStringLiteral("Hasil disimpan sebagai berkas PDF vektor") : t);
    });
    perbaruiRingkasan();
}

void DialogCetak::aturBerkas(const QString &jalur)
{
    jalurBerkas = jalur;
    perbaruiRingkasan();
}

void DialogCetak::aturAreaJendela(const QRectF &area)
{
    if (area.isValid() && area.width() > 0 && area.height() > 0) {
        areaJendela = area;
        areaKotak->setChecked(true);
    }
    perbaruiRingkasan();
}

QRectF DialogCetak::areaTerpilih() const
{
    if (!kanvas)
        return {};
    if (areaKotak->isChecked() && !areaJendela.isEmpty())
        return areaJendela;
    if (areaLayar->isChecked())
        return kanvas->areaTampilan();
    return kanvas->batasGambar();
}

double DialogCetak::mmPerSatuan() const
{
    const int i = std::clamp(pilihSatuan->currentIndex(), 0, static_cast<int>(std::size(DAFTAR_SATUAN)) - 1);
    return DAFTAR_SATUAN[i].mm;
}

// mm kertas per satuan gambar
double DialogCetak::skalaKertas(const QRectF &a, const QSizeF &ruangMm) const
{
    const QString t = pilihSkala->currentText().trimmed();
    const int titikDua = t.indexOf(QLatin1Char(':'));
    if (titikDua > 0) {
        bool ok1 = false, ok2 = false;
        const double kiri = t.left(titikDua).trimmed().replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&ok1);
        const double kanan = t.mid(titikDua + 1).trimmed().replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&ok2);
        if (ok1 && ok2 && kiri > 0 && kanan > 0)
            return mmPerSatuan() * kiri / kanan;
    }
    if (a.width() <= 0 || a.height() <= 0)
        return 1.0;
    return std::min(ruangMm.width() / a.width(), ruangMm.height() / a.height());
}

void DialogCetak::aturKertas(QPrinter *printer) const
{
    const int i = std::clamp(pilihKertas->currentIndex(), 0, static_cast<int>(std::size(DAFTAR_KERTAS)) - 1);
    printer->setFullPage(true);
    printer->setPageSize(QPageSize(DAFTAR_KERTAS[i].id));
    printer->setPageOrientation(pilihOrientasi->currentIndex() == 0 ? QPageLayout::Landscape : QPageLayout::Portrait);
    printer->setPageMargins(QMarginsF(0, 0, 0, 0), QPageLayout::Millimeter);
    printer->setDocName(QFileInfo(jalurBerkas).completeBaseName().isEmpty()
                            ? QStringLiteral("TELISIK")
                            : QFileInfo(jalurBerkas).completeBaseName());
}

void DialogCetak::perbaruiRingkasan()
{
    if (!ringkasan)
        return;
    const QRectF a = areaTerpilih();
    const int i = std::clamp(pilihKertas->currentIndex(), 0, static_cast<int>(std::size(DAFTAR_KERTAS)) - 1);
    QSizeF kertas = QPageSize(DAFTAR_KERTAS[i].id).size(QPageSize::Millimeter);
    if (pilihOrientasi->currentIndex() == 0)
        kertas.transpose();
    if (kertas.width() < kertas.height() && pilihOrientasi->currentIndex() == 0)
        kertas.transpose();
    QSizeF ruang(kertas.width() - 2 * (TEPI_MM + SELA_MM), kertas.height() - 2 * (TEPI_MM + SELA_MM));
    if (pakaiEtiket->isChecked())
        ruang.setHeight(ruang.height() - TINGGI_ETIKET_MM);
    QString teks;
    if (a.isEmpty()) {
        teks = QStringLiteral("<span style='color:#B45309'>Area cetak kosong.</span>");
    } else {
        const double k = skalaKertas(a, ruang);
        const double n = k > 0 ? mmPerSatuan() / k : 0;
        const bool muat = a.width() * k <= ruang.width() + 0.5 && a.height() * k <= ruang.height() + 0.5;
        teks = QStringLiteral("Area %1 × %2 satuan gambar · skala hasil <b>1:%3</b> · ruang gambar %4 × %5 mm")
                   .arg(QLocale().toString(a.width(), 'f', 1), QLocale().toString(a.height(), 'f', 1),
                        QLocale().toString(n, 'f', n < 10 ? 2 : 0), QString::number(qRound(ruang.width())),
                        QString::number(qRound(ruang.height())));
        if (!muat)
            teks += QStringLiteral("<br><span style='color:#B45309'>Pada skala ini gambar lebih besar dari kertas — "
                                   "bagian tepinya terpotong. Pilih kertas lebih besar atau skala lebih kecil.</span>");
    }
    if (areaKotak->isChecked() && areaJendela.isEmpty())
        teks += QStringLiteral("<br><span style='color:#B45309'>Klik \"Tarik Area…\" lalu seret kotak di kanvas.</span>");
    labelKotak->setText(areaJendela.isEmpty() ? QStringLiteral("(belum ditarik)")
                                              : QStringLiteral("%1 × %2").arg(QLocale().toString(areaJendela.width(), 'f', 1),
                                                                             QLocale().toString(areaJendela.height(), 'f', 1)));
    ringkasan->setText(teks);
}

void DialogCetak::simpanPilihan() const
{
    QSettings s;
    s.setValue(QStringLiteral("cetak/printer"), pilihPrinter->currentText());
    s.setValue(QStringLiteral("cetak/kertas"), pilihKertas->currentIndex());
    s.setValue(QStringLiteral("cetak/orientasi"), pilihOrientasi->currentIndex());
    s.setValue(QStringLiteral("cetak/skala"), pilihSkala->currentText());
    s.setValue(QStringLiteral("cetak/satuan"), pilihSatuan->currentIndex());
    s.setValue(QStringLiteral("cetak/hitamPutih"), hitamPutih->isChecked());
    s.setValue(QStringLiteral("cetak/tebal"), tebalGaris->value());
    s.setValue(QStringLiteral("cetak/etiket"), pakaiEtiket->isChecked());
    s.setValue(QStringLiteral("cetak/judul"), isiJudul->text());
    s.setValue(QStringLiteral("cetak/digambar"), isiDigambar->text());
    s.setValue(QStringLiteral("cetak/diperiksa"), isiDiperiksa->text());
    s.setValue(QStringLiteral("cetak/lembar"), isiLembar->text());
}

void DialogCetak::gambarHalaman(QPrinter *printer)
{
    if (!kanvas || !printer)
        return;
    QPainter p(printer);
    if (!p.isActive())
        return;
    p.setRenderHint(QPainter::Antialiasing, true);
    const double dpm = printer->resolution() / 25.4;          // titik per milimeter
    const QRectF kertasMm = printer->pageLayout().fullRect(QPageLayout::Millimeter);
    const QRectF bingkai(TEPI_MM, TEPI_MM, kertasMm.width() - 2 * TEPI_MM, kertasMm.height() - 2 * TEPI_MM);
    QRectF ruang = bingkai.adjusted(SELA_MM, SELA_MM, -SELA_MM, -SELA_MM);
    QRectF kotakEtiket;
    if (pakaiEtiket->isChecked()) {
        ruang.setBottom(ruang.bottom() - TINGGI_ETIKET_MM);
        const double lebar = std::min(185.0, bingkai.width());
        kotakEtiket = QRectF(bingkai.right() - lebar, bingkai.bottom() - TINGGI_ETIKET_MM, lebar, TINGGI_ETIKET_MM);
    }
    auto keTitik = [dpm](const QRectF &mm) {
        return QRectF(mm.x() * dpm, mm.y() * dpm, mm.width() * dpm, mm.height() * dpm);
    };

    const QRectF area = areaTerpilih();
    const double k = skalaKertas(area, ruang.size());       // mm per satuan gambar
    const double skalaAngka = k > 0 ? mmPerSatuan() / k : 0;
    if (!area.isEmpty() && k > 0) {
        p.save();
        p.setClipRect(keTitik(ruang));
        const QPointF pusatKertas = keTitik(ruang).center();
        const QTransform t = QTransform::fromTranslate(-area.center().x(), -area.center().y())
                             * QTransform::fromScale(k * dpm, -k * dpm)
                             * QTransform::fromTranslate(pusatKertas.x(), pusatKertas.y());
        p.setTransform(t);
        // Batas dunia yang terlihat di kertas (untuk melewati jalur di luar area)
        const QRectF terlihat = t.inverted().mapRect(keTitik(ruang)).adjusted(-1e-6, -1e-6, 1e-6, 1e-6);
        const double tebalDunia = tebalGaris->value() / k;
        const bool hp = hitamPutih->isChecked();
        const std::vector<ItemCetak> item = kanvas->itemUntukCetak();
        for (int lapis = 0; lapis < 3; ++lapis) {   // 0: latar (arsir), 1: garis, 2: isian
            for (const ItemCetak &c : item) {
                const int lapisItem = c.latar ? 0 : (c.isian ? 2 : 1);
                if (lapisItem != lapis)
                    continue;
                // Uji tumpang tindih manual: QRectF::intersects menolak kotak bertinggi/lebar nol,
                // sehingga kelompok garis yang murni mendatar/tegak ikut terbuang.
                const QRectF r = c.jalur.controlPointRect();
                if (r.right() < terlihat.left() || r.left() > terlihat.right() || r.bottom() < terlihat.top()
                    || r.top() > terlihat.bottom())
                    continue;
                QColor w = hp ? QColor(Qt::black) : aci::sesuaikanLatarTerang(c.warna);
                if (hp && c.latar)
                    w = QColor(150, 150, 150);
                if (c.isian) {
                    p.setPen(Qt::NoPen);
                    p.setBrush(w);
                } else {
                    QPen pena(w, tebalDunia, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
                    p.setPen(pena);
                    p.setBrush(Qt::NoBrush);
                }
                p.drawPath(c.jalur);
            }
        }
        p.restore();
    }

    if (pakaiEtiket->isChecked()) {
        p.setPen(QPen(Qt::black, 0.5 * dpm));
        p.setBrush(Qt::NoBrush);
        p.drawRect(keTitik(bingkai));
        gambarEtiket(p, kotakEtiket, dpm, skalaAngka);
    }
}

void DialogCetak::gambarEtiket(QPainter &p, const QRectF &kotakMm, double dpm, double skala) const
{
    auto mm = [dpm](double x, double y, double w, double h) { return QRectF(x * dpm, y * dpm, w * dpm, h * dpm); };
    const double x = kotakMm.x(), y = kotakMm.y(), w = kotakMm.width(), h = kotakMm.height();
    const double kiri = w * 0.55, tengah = w * 0.225;
    const double baris = h / 2.0;

    p.save();
    p.setBrush(Qt::white);
    p.setPen(QPen(Qt::black, 0.5 * dpm));
    p.drawRect(mm(x, y, w, h));
    p.setPen(QPen(Qt::black, 0.25 * dpm));
    p.drawLine(QPointF((x + kiri) * dpm, y * dpm), QPointF((x + kiri) * dpm, (y + h) * dpm));
    p.drawLine(QPointF((x + kiri + tengah) * dpm, y * dpm), QPointF((x + kiri + tengah) * dpm, (y + h) * dpm));
    p.drawLine(QPointF((x + kiri) * dpm, (y + baris) * dpm), QPointF((x + w) * dpm, (y + baris) * dpm));
    p.drawLine(QPointF(x * dpm, (y + h * 0.62) * dpm), QPointF((x + kiri) * dpm, (y + h * 0.62) * dpm));

    auto huruf = [&](double tinggiMm, bool tebal) {
        QFont f(QStringLiteral("Arial"));
        f.setPixelSize(std::max(1, static_cast<int>(std::lround(tinggiMm * dpm))));
        f.setBold(tebal);
        p.setFont(f);
    };
    auto sel = [&](double sx, double sy, double sw, double sh, const QString &label, const QString &isi, double tinggiIsi) {
        huruf(1.8, false);
        p.setPen(QColor(90, 90, 90));
        p.drawText(mm(sx + 1.5, sy + 1.0, sw - 3, 3), Qt::AlignLeft | Qt::AlignTop, label);
        huruf(tinggiIsi, true);
        p.setPen(Qt::black);
        p.drawText(mm(sx + 1.5, sy + 3.5, sw - 3, sh - 4.5), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, isi);
    };
    const QString judul = isiJudul->text().trimmed().isEmpty() ? QFileInfo(jalurBerkas).completeBaseName().toUpper()
                                                               : isiJudul->text().trimmed().toUpper();
    sel(x, y, kiri, h * 0.62, QStringLiteral("JUDUL GAMBAR"), judul, 4.2);
    huruf(1.8, false);
    p.setPen(QColor(60, 60, 60));
    p.drawText(mm(x + 1.5, y + h * 0.62 + 0.8, kiri - 3, h * 0.38 - 1.6), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
               QStringLiteral("Berkas: %1\nDicetak: %2 · TELISIK")
                   .arg(QFileInfo(jalurBerkas).fileName(), QLocale(QLocale::Indonesian).toString(QDate::currentDate(), QStringLiteral("d MMMM yyyy"))));
    const QString teksSkala = skala > 0 ? QStringLiteral("1 : %1").arg(QLocale().toString(skala, 'f', skala < 10 ? 2 : 0))
                                        : QStringLiteral("—");
    sel(x + kiri, y, tengah, baris, QStringLiteral("SKALA"), teksSkala, 3.0);
    sel(x + kiri + tengah, y, w - kiri - tengah, baris, QStringLiteral("LEMBAR"), isiLembar->text(), 3.0);
    sel(x + kiri, y + baris, tengah, baris, QStringLiteral("DIGAMBAR"), isiDigambar->text(), 2.6);
    sel(x + kiri + tengah, y + baris, w - kiri - tengah, baris, QStringLiteral("DIPERIKSA"), isiDiperiksa->text(), 2.6);
    p.restore();
}

void DialogCetak::pratinjau()
{
    if (areaTerpilih().isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Cetak"), QStringLiteral("Area cetak kosong."));
        return;
    }
    QPrinter printer(QPrinter::HighResolution);
    if (pilihPrinter->currentText() != PDF)
        printer.setPrinterName(pilihPrinter->currentText());
    aturKertas(&printer);
    QPrintPreviewDialog dlg(&printer, this);
    dlg.setWindowTitle(QStringLiteral("Pratinjau Cetak"));
    dlg.resize(1100, 800);
    connect(&dlg, &QPrintPreviewDialog::paintRequested, this, &DialogCetak::gambarHalaman);
    dlg.exec();
}

void DialogCetak::cetak()
{
    if (areaTerpilih().isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Cetak"), QStringLiteral("Area cetak kosong."));
        return;
    }
    simpanPilihan();
    QPrinter printer(QPrinter::HighResolution);
    QString tujuanPdf;
    if (pilihPrinter->currentText() == PDF) {
        const QFileInfo fi(jalurBerkas);
        const QString saran = fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(".pdf");
        tujuanPdf = QFileDialog::getSaveFileName(this, QStringLiteral("Simpan PDF"), saran, QStringLiteral("PDF (*.pdf)"));
        if (tujuanPdf.isEmpty())
            return;
        if (!tujuanPdf.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
            tujuanPdf += QStringLiteral(".pdf");
        printer.setOutputFormat(QPrinter::PdfFormat);
        printer.setOutputFileName(tujuanPdf);
    } else {
        printer.setPrinterName(pilihPrinter->currentText());
    }
    aturKertas(&printer);
    if (!printer.isValid()) {
        QMessageBox::warning(this, QStringLiteral("Cetak"), QStringLiteral("Printer tidak dapat dipakai."));
        return;
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    gambarHalaman(&printer);
    QApplication::restoreOverrideCursor();
    if (!tujuanPdf.isEmpty())
        setProperty("hasil", QStringLiteral("PDF tersimpan: %1").arg(QFileInfo(tujuanPdf).fileName()));
    else
        setProperty("hasil", QStringLiteral("Dikirim ke printer %1").arg(pilihPrinter->currentText()));
    accept();
}
