#include "jendela_utama.h"
#include "lisensi.h"
#include "cetak.h"
#include "ikon.h"
#include "kanvas.h"
#include "penyimpan_dxf.h"
#include "warna_aci.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDialog>
#include <QFontDatabase>
#include <QPlainTextEdit>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QStatusBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QTableWidget>
#include <QTextBrowser>
#include <QTextStream>
#include <QTreeWidgetItemIterator>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrent>

#include <cmath>

namespace {

constexpr int MAKS_BERKAS_TERAKHIR = 8;
constexpr int MAKS_HASIL_CARI = 3000;

HasilBuka kerjakanBuka(const QString &jalur)
{
    QElapsedTimer jam;
    jam.start();
    HasilBuka h;
    h.muat = muatBerkas(jalur);
    if (h.muat.berhasil && h.muat.dokumen)
        h.susun = susunRuangModel(*h.muat.dokumen);
    h.milidetik = jam.elapsed();
    return h;
}

QString formatAngka(double v, int desimal = 3)
{
    return QLocale(QLocale::Indonesian, QLocale::Indonesia).toString(v, 'f', desimal);
}

// Kelompok pada pita: tombol besar berderet, tombol kecil bertumpuk tiga.
QWidget *buatKelompok(const QString &judul, const QList<QAction *> &besar,
                      const QList<QAction *> &kecil = {})
{
    auto *bingkai = new QFrame;
    bingkai->setObjectName(QStringLiteral("kelompokPita"));
    auto *v = new QVBoxLayout(bingkai);
    v->setContentsMargins(4, 2, 4, 0);
    v->setSpacing(0);
    auto *baris = new QHBoxLayout;
    baris->setSpacing(1);
    for (QAction *a : besar) {
        auto *t = new QToolButton;
        t->setDefaultAction(a);
        t->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        t->setIconSize(QSize(30, 30));
        t->setAutoRaise(true);
        t->setMinimumWidth(58);
        t->setObjectName(QStringLiteral("tombolBesar"));
        if (a->menu())
            t->setPopupMode(QToolButton::InstantPopup);
        baris->addWidget(t, 0, Qt::AlignTop);
    }
    if (!kecil.isEmpty()) {
        auto *kisi = new QGridLayout;
        kisi->setSpacing(0);
        for (int i = 0; i < kecil.size(); ++i) {
            auto *t = new QToolButton;
            t->setDefaultAction(kecil[i]);
            t->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            t->setIconSize(QSize(16, 16));
            t->setAutoRaise(true);
            t->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            t->setObjectName(QStringLiteral("tombolKecil"));
            kisi->addWidget(t, i % 3, i / 3);
        }
        baris->addLayout(kisi);
    }
    baris->addStretch(0);
    v->addLayout(baris, 1);
    auto *label = new QLabel(judul);
    label->setAlignment(Qt::AlignCenter);
    label->setObjectName(QStringLiteral("judulKelompok"));
    v->addWidget(label);
    return bingkai;
}

QWidget *buatHalaman(const QList<QWidget *> &kelompok)
{
    auto *w = new QWidget;
    w->setObjectName(QStringLiteral("halamanPita"));
    auto *h = new QHBoxLayout(w);
    h->setContentsMargins(4, 3, 4, 2);
    h->setSpacing(0);
    for (int i = 0; i < kelompok.size(); ++i) {
        h->addWidget(kelompok[i]);
        if (i + 1 < kelompok.size()) {
            auto *garis = new QFrame;
            garis->setFrameShape(QFrame::VLine);
            garis->setObjectName(QStringLiteral("pemisahPita"));
            h->addWidget(garis);
        }
    }
    h->addStretch(1);
    return w;
}

QString kutipCsv(QString s)
{
    s.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    s.replace(QLatin1Char('\n'), QLatin1Char(' '));
    return QLatin1Char('"') + s + QLatin1Char('"');
}

} // namespace

JendelaUtama::JendelaUtama(QWidget *induk) : QMainWindow(induk)
{
    bangunAntarmuka();
    perbaruiStatusLisensi();
    connect(&pengawas, &QFutureWatcher<HasilBuka>::finished, this,
            &JendelaUtama::selesaiMembuka);
}

// ---------------------------------------------------------------
// Aksi
// ---------------------------------------------------------------

QAction *JendelaUtama::buatAksi(const QString &kodeIkon, const QString &teks, const QString &tip)
{
    auto *a = new QAction(ikonTelisik(kodeIkon), teks, this);
    a->setToolTip(tip.isEmpty() ? teks : QStringLiteral("<b>%1</b><br>%2").arg(teks, tip));
    a->setStatusTip(tip);
    addAction(a);                 // pintasan aktif di seluruh jendela
    return a;
}

QAction *JendelaUtama::buatAksiSegera(const QString &kodeIkon, const QString &teks, const QString &fase)
{
    auto *a = new QAction(ikonTelisik(kodeIkon), teks, this);
    a->setEnabled(false);
    a->setToolTip(QStringLiteral("<b>%1</b><br>Hadir di %2 (mode penyuntingan, simpan ke DXF).")
                      .arg(teks, fase));
    return a;
}

QAction *JendelaUtama::buatAksiAlat(const QString &kodeIkon, const QString &teks,
                                    const QString &tip, Alat alat)
{
    QAction *a = buatAksi(kodeIkon, teks, tip);
    a->setCheckable(true);
    a->setData(static_cast<int>(alat));
    grupAlat->addAction(a);
    connect(a, &QAction::triggered, this, [this, alat] { kanvas->aturAlat(alat); });
    return a;
}

// ---------------------------------------------------------------
// Antarmuka
// ---------------------------------------------------------------

void JendelaUtama::bangunAntarmuka()
{
    setWindowTitle(QStringLiteral("TELISIK"));
    setWindowIcon(ikonTelisik(QStringLiteral("aplikasi")));
    resize(1360, 860);
    setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowTabbedDocks);

    kanvas = new Kanvas(this);
    setCentralWidget(kanvas);

    connect(kanvas, &Kanvas::koordinatBerubah, this, &JendelaUtama::perbaruiKoordinat);
    connect(kanvas, &Kanvas::berkasDijatuhkan, this, &JendelaUtama::bukaBerkas);
    connect(kanvas, &Kanvas::pilihanBerubah, this, &JendelaUtama::tampilkanPilihan);
    connect(kanvas, &Kanvas::hasilUkur, this, &JendelaUtama::catatHasilUkur);
    connect(kanvas, &Kanvas::petunjukBerubah, this, [this](const QString &t) {
        petunjukKini = t;
        perbaruiInstruktur();
    });
    connect(kanvas, &Kanvas::mintaMenuKonteks, this, &JendelaUtama::tampilkanMenuKonteks);
    connect(kanvas, &Kanvas::lapisanBerubah, this, &JendelaUtama::sinkronLapisan);
    connect(kanvas, &Kanvas::dokumenBerubah, this, &JendelaUtama::perbaruiStatusSunting);
    connect(kanvas, &Kanvas::areaDipilih, this, [this](const QRectF &area) {
        if (!menungguAreaCetak || !dialogCetak)
            return;
        menungguAreaCetak = false;
        dialogCetak->aturAreaJendela(area);
        QTimer::singleShot(0, this, &JendelaUtama::bukaCetak);
    });
    connect(kanvas, &Kanvas::pesanStatus, this, [this](const QString &t) {
        pesanSunting = t;
        labelInfo->setText(t);
    });

    bangunPanel();
    bangunPita();

    connect(kanvas, &Kanvas::alatBerubah, this, [this](Alat a) {
        for (QAction *x : grupAlat->actions())
            if (x->data().toInt() == static_cast<int>(a))
                x->setChecked(true);
        perbaruiInstruktur();
    });

    // --- Bilah status ---
    labelInfo = new QLabel(QStringLiteral("Siap"));
    labelSatuan = new QLabel;
    labelKoordinat = new QLabel;
    labelKoordinat->setMinimumWidth(280);
    labelKoordinat->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    indikator = new QProgressBar;
    indikator->setRange(0, 0);
    indikator->setMaximumWidth(140);
    indikator->setVisible(false);
    // Kotak Ukur (seperti kotak Measurements SketchUp)
    auto *kotakUkur = new QFrame;
    kotakUkur->setObjectName(QStringLiteral("kotakUkur"));
    auto *hk = new QHBoxLayout(kotakUkur);
    hk->setContentsMargins(6, 1, 6, 1);
    hk->setSpacing(6);
    labelKotakUkur = new QLabel(QStringLiteral("Ukur"));
    labelKotakUkur->setObjectName(QStringLiteral("labelKotakUkur"));
    nilaiKotakUkur = new QLabel;
    nilaiKotakUkur->setObjectName(QStringLiteral("nilaiKotakUkur"));
    nilaiKotakUkur->setMinimumWidth(240);
    nilaiKotakUkur->setTextInteractionFlags(Qt::TextSelectableByMouse);
    hk->addWidget(labelKotakUkur);
    hk->addWidget(nilaiKotakUkur, 1);
    connect(kanvas, &Kanvas::kotakUkurBerubah, this, [this](const QString &label, const QString &nilai) {
        labelKotakUkur->setText(label.isEmpty() ? QStringLiteral("Ukur") : label);
        nilaiKotakUkur->setText(nilai);
    });

    statusBar()->addWidget(labelInfo, 1);
    tombolLisensi = new QToolButton;
    tombolLisensi->setAutoRaise(true);
    connect(tombolLisensi, &QToolButton::clicked, this, &JendelaUtama::tampilkanAktivasi);
    statusBar()->addPermanentWidget(tombolLisensi);
    statusBar()->addPermanentWidget(indikator);
    statusBar()->addPermanentWidget(labelSatuan);
    statusBar()->addPermanentWidget(labelKoordinat);
    statusBar()->addPermanentWidget(kotakUkur);

    petunjukKini = QStringLiteral("Buka berkas DWG/DXF untuk mulai (Ctrl+O), atau seret berkas ke kanvas.");
    perbaruiInstruktur();

    // Tema terang teal–gading
    setStyleSheet(QStringLiteral(
        "QMainWindow { background: #FBF8F0; }"
        "QTabWidget#pita::pane { background: #FFFDF7; border: none; border-bottom: 1px solid #D8D2C2; }"
        "QTabWidget#pita > QTabBar { background: #0F766E; }"
        "QTabWidget#pita > QTabBar::tab { background: #0F766E; color: #E6F4F2; padding: 6px 16px;"
        "  border: none; margin-right: 1px; font-weight: 600; }"
        "QTabWidget#pita > QTabBar::tab:hover { background: #14958A; color: white; }"
        "QTabWidget#pita > QTabBar::tab:selected { background: #FFFDF7; color: #0F766E; }"
        "QWidget#halamanPita { background: #FFFDF7; }"
        "QFrame#kelompokPita { background: transparent; }"
        "QFrame#pemisahPita { color: #E2DCCB; margin: 4px 2px; }"
        "QLabel#judulKelompok { color: #6B7A78; font-size: 8pt; padding: 1px 0 2px 0; }"
        "QToolButton#tombolBesar, QToolButton#tombolKecil { color: #1F2933; border: 1px solid transparent;"
        "  border-radius: 4px; padding: 2px 4px; }"
        "QToolButton#tombolBesar:hover, QToolButton#tombolKecil:hover { background: #E3F2EF; border-color: #A8D5CF; }"
        "QToolButton#tombolBesar:checked, QToolButton#tombolKecil:checked { background: #CCE7E3; border-color: #5FB3AA; }"
        "QToolButton#tombolBesar:pressed, QToolButton#tombolKecil:pressed { background: #B6DDD7; }"
        "QToolButton#tombolBesar:disabled, QToolButton#tombolKecil:disabled { color: #A9B1AF; }"
        "QFrame#kotakUkur { background: white; border: 1px solid #A8D5CF; border-radius: 3px; }"
        "QLabel#labelKotakUkur { color: #6B7A78; padding: 0 2px; }"
        "QLabel#nilaiKotakUkur { color: #0B3B37; font-weight: 600; padding: 0 2px; }"
        "QTextBrowser#instruktur { background: #FFFDF7; border: none; padding: 4px; }"
        "QDockWidget { color: #1F2933; }"
        "QDockWidget::title { background: #E9F3F1; padding: 5px 8px; border-bottom: 1px solid #CFE3DF; }"
        "QTreeWidget, QListWidget, QTableWidget { background: #FFFDF7; alternate-background-color: #F7F3E8;"
        "  border: 1px solid #E2DCCB; selection-background-color: #0F766E; selection-color: white; }"
        "QHeaderView::section { background: #F1ECDF; color: #33403F; border: none; padding: 4px 6px; }"
        "QLineEdit { background: white; border: 1px solid #CFC8B6; border-radius: 4px; padding: 4px 6px; }"
        "QLineEdit:focus { border-color: #0F766E; }"
        "QPushButton { background: #FFFDF7; border: 1px solid #CFC8B6; border-radius: 4px; padding: 4px 10px; }"
        "QPushButton:hover { background: #E3F2EF; border-color: #5FB3AA; }"
        "QMenu { background: #FFFDF7; color: #1F2933; border: 1px solid #D8D2C2; }"
        "QMenu::item:selected { background: #0F766E; color: white; }"
        "QStatusBar { background: #F1ECDF; color: #33403F; }"
        "QStatusBar QLabel { padding: 0 8px; }"
        "QToolTip { background: #FFFDF7; color: #1F2933; border: 1px solid #5FB3AA; padding: 4px; }"));
}

void JendelaUtama::bangunPita()
{
    grupAlat = new QActionGroup(this);
    grupAlat->setExclusive(true);

    // --- Berkas ---
    QAction *aksiBuka = buatAksi(QStringLiteral("buka"), QStringLiteral("Buka"),
                                 QStringLiteral("Buka berkas DWG/DXF (Ctrl+O)"));
    aksiBuka->setShortcut(QKeySequence::Open);
    connect(aksiBuka, &QAction::triggered, this, &JendelaUtama::pilihBerkas);

    menuTerakhir = new QMenu(this);
    QAction *aksiTerakhir = buatAksi(QStringLiteral("buka"), QStringLiteral("Terakhir"),
                                     QStringLiteral("Berkas yang terakhir dibuka"));
    aksiTerakhir->setMenu(menuTerakhir);
    perbaruiBerkasTerakhir();

    QAction *aksiPng = buatAksi(QStringLiteral("png"), QStringLiteral("Simpan PNG"),
                                QStringLiteral("Simpan tampilan kanvas sekarang sebagai gambar PNG"));
    connect(aksiPng, &QAction::triggered, this, &JendelaUtama::simpanTampilanPng);
    QAction *aksiCetak = buatAksi(QStringLiteral("cetak"), QStringLiteral("Cetak / PDF"),
                                  QStringLiteral("Cetak ke printer atau simpan PDF: area, skala 1:n, hitam-putih, etiket (Ctrl+P)"));
    aksiCetak->setShortcut(QKeySequence::Print);
    connect(aksiCetak, &QAction::triggered, this, &JendelaUtama::bukaCetak);

    // --- Simpan & riwayat (Fase E1) ---
    aksiSimpan = buatAksi(QStringLiteral("simpan"), QStringLiteral("Simpan"),
                          QStringLiteral("Simpan perubahan ke DXF asal; salinan lama disimpan sebagai .bak (Ctrl+S). "
                                         "Berkas DWG tidak pernah ditimpa — akan diminta nama DXF baru."));
    aksiSimpan->setShortcut(QKeySequence::Save);
    connect(aksiSimpan, &QAction::triggered, this, [this] {
        if (perluLisensi(QStringLiteral("Simpan ke DXF")))
            simpan(false);
    });
    aksiSimpanSebagai = buatAksi(QStringLiteral("simpanSebagai"), QStringLiteral("Simpan Sebagai"),
                                 QStringLiteral("Simpan ke berkas DXF baru (Ctrl+Shift+S)"));
    aksiSimpanSebagai->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+S")));
    connect(aksiSimpanSebagai, &QAction::triggered, this, [this] {
        if (perluLisensi(QStringLiteral("Simpan Sebagai DXF")))
            simpan(true);
    });
    aksiUrungkan = buatAksi(QStringLiteral("urungkan"), QStringLiteral("Urungkan"),
                            QStringLiteral("Batalkan suntingan terakhir (Ctrl+Z)"));
    aksiUrungkan->setShortcut(QKeySequence::Undo);
    connect(aksiUrungkan, &QAction::triggered, this, [this] { kanvas->urungkan(); });
    aksiUlangi = buatAksi(QStringLiteral("ulangi"), QStringLiteral("Ulangi"),
                          QStringLiteral("Ulangi suntingan yang diurungkan (Ctrl+Y)"));
    aksiUlangi->setShortcuts({QKeySequence(QStringLiteral("Ctrl+Y")), QKeySequence(QStringLiteral("Ctrl+Shift+Z"))});
    connect(aksiUlangi, &QAction::triggered, this, [this] { kanvas->ulangi(); });
    aksiHapus = buatAksi(QStringLiteral("hapus"), QStringLiteral("Hapus"),
                         QStringLiteral("Hapus objek terpilih (Delete atau E). Dapat diurungkan dengan Ctrl+Z."));
    aksiHapus->setShortcuts({QKeySequence(Qt::Key_Delete), QKeySequence(Qt::Key_E)});
    connect(aksiHapus, &QAction::triggered, this, [this] {
        if (kanvas->pilihan().empty()) {
            labelInfo->setText(QStringLiteral("Pilih objek dulu, lalu tekan Delete untuk menghapus."));
            return;
        }
        if (!perluLisensi(QStringLiteral("Penyuntingan (hapus, pindah, ubah objek)")))
            return;
        kanvas->aturAlat(Alat::Pilih);
        kanvas->hapusPilihan();
    });

    QAction *aksiKeluar = buatAksi(QStringLiteral("keluar"), QStringLiteral("Keluar"),
                                   QStringLiteral("Tutup TELISIK (Ctrl+Q)"));
    aksiKeluar->setShortcut(QKeySequence(QStringLiteral("Ctrl+Q")));
    connect(aksiKeluar, &QAction::triggered, this, &QWidget::close);

    // --- Alat (pintasan satu huruf ala SketchUp) ---
    QAction *aksiPilih = buatAksiAlat(QStringLiteral("pilih"), QStringLiteral("Pilih"),
                                      QStringLiteral("Klik objek; seret kiri→kanan = yang masuk penuh, kanan→kiri = yang tersentuh (Spasi)"),
                                      Alat::Pilih);
    aksiPilih->setShortcut(QKeySequence(Qt::Key_Space));
    aksiPilih->setChecked(true);
    QAction *aksiGeser = buatAksiAlat(QStringLiteral("pindah"), QStringLiteral("Geser"),
                                      QStringLiteral("Seret untuk menggeser tampilan (H). Tombol tengah tetikus juga menggeser."),
                                      Alat::Geser);
    aksiGeser->setShortcut(QKeySequence(Qt::Key_H));
    QAction *aksiZoom = buatAksiAlat(QStringLiteral("perbesar"), QStringLiteral("Zoom"),
                                     QStringLiteral("Seret naik/turun untuk zoom (Z). Roda tetikus juga zoom."),
                                     Alat::Zoom);
    aksiZoom->setShortcut(QKeySequence(Qt::Key_Z));

    QAction *ukMeteran = buatAksiAlat(QStringLiteral("linear"), QStringLiteral("Meteran"),
                                      QStringLiteral("Klik dua titik: jarak, ΔX, ΔY, dan sudut sekaligus (T)"), Alat::Meteran);
    ukMeteran->setShortcut(QKeySequence(Qt::Key_T));
    QAction *ukLuas = buatAksiAlat(QStringLiteral("luas"), QStringLiteral("Luas"),
                                   QStringLiteral("Klik sekali di dalam bidang tertutup, atau klik titik-titik sudut poligon lalu Enter"),
                                   Alat::Luas);
    QAction *ukKoordinat = buatAksiAlat(QStringLiteral("koordinat"), QStringLiteral("Koordinat"),
                                        QStringLiteral("Koordinat X, Y sebuah titik"), Alat::Koordinat);
    QAction *ukJari = buatAksiAlat(QStringLiteral("jari"), QStringLiteral("Jari-jari"),
                                   QStringLiteral("Jari-jari lingkaran atau busur"), Alat::JariJari);
    QAction *ukDiameter = buatAksiAlat(QStringLiteral("diameter"), QStringLiteral("Diameter"),
                                       QStringLiteral("Diameter lingkaran atau busur"), Alat::Diameter);
    QAction *ukSudut = buatAksiAlat(QStringLiteral("sudut"), QStringLiteral("Sudut"),
                                    QStringLiteral("Sudut dari tiga titik: puncak, lengan pertama, lengan kedua"), Alat::Sudut);
    QAction *ukBusur = buatAksiAlat(QStringLiteral("panjangBusur"), QStringLiteral("Panjang Busur"),
                                    QStringLiteral("Panjang busur, keliling lingkaran, atau panjang garis/polyline"),
                                    Alat::PanjangBusur);

    QAction *aksiPilihSemua = buatAksi(QStringLiteral("pilih"), QStringLiteral("Pilih Semua"),
                                       QStringLiteral("Pilih semua objek yang tampil (Ctrl+A)"));
    aksiPilihSemua->setShortcut(QKeySequence::SelectAll);
    connect(aksiPilihSemua, &QAction::triggered, this, [this] {
        kanvas->aturAlat(Alat::Pilih);
        kanvas->pilihSemua();
    });

    // --- Alat gambar (E2) dan ubah (E3): perlu serial ---
    const QString e2 = QStringLiteral("Fase E2");
    const QString e3 = QStringLiteral("Fase E3");
    const QString e4 = QStringLiteral("Fase E4");
    auto alatSunting = [&](const char *ikon, const char *nama, const QString &tip, Alat a,
                           const QList<QKeySequence> &kunci) {
        QAction *x = buatAksiAlat(QString::fromLatin1(ikon), QString::fromUtf8(nama), tip, a);
        x->setShortcuts(kunci);
        connect(x, &QAction::triggered, this, [this] {
            if (!perluLisensi(QStringLiteral("Alat gambar dan ubah")))
                kanvas->aturAlat(Alat::Pilih);
        });
        return x;
    };
    QAction *gbGaris = alatSunting("garis", "Garis", QStringLiteral("Garis berantai: klik titik demi titik; ketik panjang + Enter (L)"),
                                   Alat::Garis, {QKeySequence(Qt::Key_L)});
    QAction *gbPline = alatSunting("pline", "Polyline", QStringLiteral("Polyline: klik titik; klik titik pertama untuk menutup (P)"),
                                   Alat::Polyline, {QKeySequence(Qt::Key_P)});
    QAction *gbPersegi = alatSunting("persegi", "Persegi", QStringLiteral("Dua sudut berseberangan, atau ketik lebar;tinggi (R)"),
                                     Alat::Persegi, {QKeySequence(Qt::Key_R)});
    QAction *gbLingkaran = alatSunting("lingkaran", "Lingkaran", QStringLiteral("Pusat lalu jari-jari (C)"),
                                       Alat::Lingkaran, {QKeySequence(Qt::Key_C)});
    QAction *gbBusur = alatSunting("busur", "Busur", QStringLiteral("Busur tiga titik: awal, dilalui, akhir (A)"),
                                   Alat::Busur, {QKeySequence(Qt::Key_A)});
    QAction *gbTeks = alatSunting("mteks", "Teks", QStringLiteral("Teks satu baris pada titik yang diklik (X)"),
                                  Alat::Teks, {QKeySequence(Qt::Key_X)});
    QAction *ubPindah = alatSunting("pindah", "Pindah", QStringLiteral("Pindahkan objek terpilih: titik dasar lalu tujuan (M)"),
                                    Alat::Pindah, {QKeySequence(Qt::Key_M)});
    QAction *ubSalin = alatSunting("salin", "Salin", QStringLiteral("Salin objek terpilih, boleh berkali-kali (O atau Ctrl+M)"),
                                   Alat::Salin, {QKeySequence(Qt::Key_O), QKeySequence(QStringLiteral("Ctrl+M"))});
    QAction *ubPutar = alatSunting("putar", "Putar", QStringLiteral("Putar objek terpilih pada titik pusat; ketik derajat + Enter (Q)"),
                                   Alat::Putar, {QKeySequence(Qt::Key_Q)});
    QAction *ubSkala = alatSunting("skala", "Skala", QStringLiteral("Skala objek terpilih dari titik dasar; ketik faktor + Enter (S)"),
                                   Alat::Skala, {QKeySequence(Qt::Key_S)});
    QAction *ubCermin = alatSunting("cermin", "Cermin", QStringLiteral("Salinan cermin terhadap garis dua titik; tahan Ctrl untuk menghapus aslinya (I)"),
                                    Alat::Cermin, {QKeySequence(Qt::Key_I)});
    aksiLapisanAktif = buatAksi(QStringLiteral("lapisan"), QStringLiteral("Lapisan Aktif"),
                                QStringLiteral("Lapisan untuk objek baru (saat ini: 0)"));
    connect(aksiLapisanAktif, &QAction::triggered, this, &JendelaUtama::pilihLapisanAktif);
    auto segera = [&](const char *ikon, const char *nama, const QString &fase, const char *kunci = nullptr) {
        QAction *a = buatAksiSegera(QString::fromLatin1(ikon), QString::fromUtf8(nama), fase);
        if (kunci)
            a->setToolTip(QStringLiteral("<b>%1 (%2)</b><br>Hadir di %3 (mode penyuntingan, simpan ke DXF).")
                              .arg(QString::fromUtf8(nama), QString::fromLatin1(kunci), fase));
        return a;
    };

    QAction *aksiProperti = dokProperti->toggleViewAction();
    aksiProperti->setIcon(ikonTelisik(QStringLiteral("properti")));
    aksiProperti->setText(QStringLiteral("Info Entitas"));
    aksiProperti->setToolTip(QStringLiteral("<b>Info Entitas</b><br>Panel properti objek terpilih"));

    aksiDimensi = buatAksi(QStringLiteral("tampilDimensi"), QStringLiteral("Tampil Dimensi"),
                           QStringLiteral("Tampilkan atau sembunyikan semua dimensi gambar"));
    aksiDimensi->setCheckable(true);
    aksiDimensi->setChecked(true);
    connect(aksiDimensi, &QAction::toggled, this, [this](bool on) {
        kanvas->aturDimensiTampil(on);
        labelInfo->setText(on ? QStringLiteral("Dimensi ditampilkan") : QStringLiteral("Dimensi disembunyikan"));
    });

    QAction *aksiCari = buatAksi(QStringLiteral("cariTeks"), QStringLiteral("Cari Teks"),
                                 QStringLiteral("Cari teks di gambar dan lompat ke letaknya (Ctrl+F)"));
    aksiCari->setShortcut(QKeySequence::Find);
    connect(aksiCari, &QAction::triggered, this, [this] {
        dokCari->show();
        dokCari->raise();
        isianCari->setFocus();
        isianCari->selectAll();
    });
    QAction *aksiEkstrak = buatAksi(QStringLiteral("ekstrakTeks"), QStringLiteral("Ekstrak Teks"),
                                    QStringLiteral("Simpan semua teks gambar beserta koordinat & lapisannya ke CSV (Excel)"));
    connect(aksiEkstrak, &QAction::triggered, this, &JendelaUtama::ekstrakTeks);

    QAction *aksiHasil = dokHasil->toggleViewAction();
    aksiHasil->setIcon(ikonTelisik(QStringLiteral("hasilUkur")));
    aksiHasil->setText(QStringLiteral("Hasil Ukur"));
    aksiHasil->setToolTip(QStringLiteral("<b>Hasil Ukur</b><br>Daftar semua hasil pengukuran sesi ini"));

    // --- Tampilan ---
    QAction *aksiSemua = buatAksi(QStringLiteral("semua"), QStringLiteral("Semua"),
                                  QStringLiteral("Tampilkan seluruh gambar (Shift+Z, Home, atau klik ganda tombol tengah)"));
    aksiSemua->setShortcuts({QKeySequence(Qt::SHIFT | Qt::Key_Z), QKeySequence(Qt::Key_Home)});
    connect(aksiSemua, &QAction::triggered, kanvas, &Kanvas::tampilkanSemua);
    QAction *aksiKePilihan = buatAksi(QStringLiteral("semua"), QStringLiteral("Ke Pilihan"),
                                      QStringLiteral("Zoom ke objek terpilih (Shift+F)"));
    aksiKePilihan->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F));
    connect(aksiKePilihan, &QAction::triggered, kanvas, &Kanvas::zoomKePilihan);
    QAction *aksiBesar = buatAksi(QStringLiteral("perbesar"), QStringLiteral("Perbesar"), QStringLiteral("Ctrl++"));
    aksiBesar->setShortcut(QKeySequence::ZoomIn);
    connect(aksiBesar, &QAction::triggered, this, [this] { kanvas->perbesar(1.25); });
    QAction *aksiKecil = buatAksi(QStringLiteral("perkecil"), QStringLiteral("Perkecil"), QStringLiteral("Ctrl+-"));
    aksiKecil->setShortcut(QKeySequence::ZoomOut);
    connect(aksiKecil, &QAction::triggered, this, [this] { kanvas->perbesar(0.8); });

    QAction *aksiGelap = buatAksi(QStringLiteral("gelap"), QStringLiteral("Latar Gelap"),
                                  QStringLiteral("Ganti latar kanvas hitam/terang (Ctrl+D)"));
    aksiGelap->setCheckable(true);
    aksiGelap->setShortcut(QKeySequence(QStringLiteral("Ctrl+D")));
    const bool gelapTersimpan = QSettings().value(QStringLiteral("latarGelap"), false).toBool();
    aksiGelap->setChecked(gelapTersimpan);
    kanvas->aturLatarGelap(gelapTersimpan);
    connect(aksiGelap, &QAction::toggled, this, [this](bool aktif) {
        kanvas->aturLatarGelap(aktif);
        QSettings().setValue(QStringLiteral("latarGelap"), aktif);
    });

    QAction *aksiLapisan = dokLapisan->toggleViewAction();
    aksiLapisan->setIcon(ikonTelisik(QStringLiteral("lapisan")));
    aksiLapisan->setText(QStringLiteral("Lapisan"));
    aksiLapisan->setToolTip(QStringLiteral("<b>Lapisan</b><br>Panel tampil/sembunyi lapisan"));

    QSettings s;
    auto aksiCek = [&](const QString &ikon, const QString &teks, const QString &tip,
                       const QString &kunci, bool bawaan) {
        QAction *a = buatAksi(ikon, teks, tip);
        a->setCheckable(true);
        a->setChecked(s.value(kunci, bawaan).toBool());
        connect(a, &QAction::toggled, this, [this, kunci](bool on) {
            QSettings().setValue(kunci, on);
            terapkanTangkap();
        });
        return a;
    };
    aksiTangkap = aksiCek(QStringLiteral("tangkap"), QStringLiteral("Inferensi"),
                          QStringLiteral("Tangkap titik objek dan sumbu saat mengukur (F3)"), QStringLiteral("tangkap/aktif"), true);
    aksiTangkap->setShortcut(QKeySequence(Qt::Key_F3));
    aksiTangkapUjung = aksiCek(QStringLiteral("garis"), QStringLiteral("Ujung"),
                               QStringLiteral("Ujung garis dan simpul polyline (titik hijau)"), QStringLiteral("tangkap/ujung"), true);
    aksiTangkapTengah = aksiCek(QStringLiteral("sejajar"), QStringLiteral("Tengah"),
                                QStringLiteral("Titik tengah segmen (titik biru muda)"), QStringLiteral("tangkap/tengah"), true);
    aksiTangkapPusat = aksiCek(QStringLiteral("lingkaran"), QStringLiteral("Pusat"),
                               QStringLiteral("Pusat lingkaran, busur, dan elips"), QStringLiteral("tangkap/pusat"), true);
    aksiTangkapSisip = aksiCek(QStringLiteral("mteks"), QStringLiteral("Titik Teks"),
                               QStringLiteral("Titik sisip teks (kotak ungu)"), QStringLiteral("tangkap/sisip"), true);
    aksiTangkapTerdekat = aksiCek(QStringLiteral("koordinat"), QStringLiteral("Pada Garis"),
                                  QStringLiteral("Titik di mana pun pada garis (titik merah)"), QStringLiteral("tangkap/padaGaris"), true);
    terapkanTangkap();

    QAction *aksiCariPanel = dokCari->toggleViewAction();
    aksiCariPanel->setIcon(ikonTelisik(QStringLiteral("cariTeks")));
    aksiCariPanel->setText(QStringLiteral("Panel Cari"));
    QAction *aksiInstruktur = dokInstruktur->toggleViewAction();
    aksiInstruktur->setIcon(ikonTelisik(QStringLiteral("tentang")));
    aksiInstruktur->setText(QStringLiteral("Instruktur"));

    // --- Bantuan ---
    QAction *aksiPintasan = buatAksi(QStringLiteral("pintasan"), QStringLiteral("Pintasan"),
                                     QStringLiteral("Daftar tombol pintas dan kendali tetikus (F1)"));
    aksiPintasan->setShortcut(QKeySequence::HelpContents);
    connect(aksiPintasan, &QAction::triggered, this, &JendelaUtama::tampilkanPintasan);
    QAction *aksiTentang = buatAksi(QStringLiteral("tentang"), QStringLiteral("Tentang"),
                                    QStringLiteral("Versi dan pustaka TELISIK"));
    connect(aksiTentang, &QAction::triggered, this, &JendelaUtama::tampilkanTentang);
    QAction *aksiAktivasi = buatAksi(QStringLiteral("kunci"), QStringLiteral("Aktivasi"),
                                     QStringLiteral("Nomor Mesin dan serial TELISIK"));
    connect(aksiAktivasi, &QAction::triggered, this, &JendelaUtama::tampilkanAktivasi);

    // --- Susun pita ---
    pita = new QTabWidget;
    pita->setObjectName(QStringLiteral("pita"));
    pita->setDocumentMode(true);
    pita->setUsesScrollButtons(true);

    pita->addTab(buatHalaman({
                     buatKelompok(QStringLiteral("Berkas"), {aksiBuka, aksiTerakhir, aksiSimpan, aksiSimpanSebagai}),
                     buatKelompok(QStringLiteral("Keluaran"), {aksiCetak, aksiPng}),
                     buatKelompok(QStringLiteral("Aplikasi"), {aksiKeluar}),
                 }),
                 QStringLiteral("Berkas"));

    pita->addTab(buatHalaman({
                     buatKelompok(QStringLiteral("Pilih"), {aksiPilih}, {aksiPilihSemua}),
                     buatKelompok(QStringLiteral("Riwayat"), {aksiUrungkan, aksiUlangi}),
                     buatKelompok(QStringLiteral("Gambar"),
                                  {gbGaris, gbPline, gbPersegi, gbLingkaran},
                                  {gbBusur, gbTeks, aksiLapisanAktif, segera("elips", "Elips", e4),
                                   segera("awan", "Awan Revisi", e4)}),
                     buatKelompok(QStringLiteral("Ubah"),
                                  {ubPindah, ubSalin, aksiHapus},
                                  {ubPutar, ubSkala, ubCermin}),
                     buatKelompok(QStringLiteral("Info"), {aksiProperti}),
                 }),
                 QStringLiteral("Gambar && Ubah"));

    pita->addTab(buatHalaman({
                     buatKelompok(QStringLiteral("Ukur"), {ukMeteran, ukLuas},
                                  {ukKoordinat, ukJari, ukDiameter, ukSudut, ukBusur}),
                     buatKelompok(QStringLiteral("Dimensi"), {aksiDimensi},
                                  {segera("editIsi", "Edit Isi", e4), segera("labelSetel", "Pengaturan Label", e4)}),
                     buatKelompok(QStringLiteral("Teks"), {aksiCari, aksiEkstrak},
                                  {segera("mteks", "Teks Multibaris", e4), segera("salinTeks", "Salin Teks Berurut", e4),
                                   segera("gayaTeks", "Gaya Teks", e4)}),
                     buatKelompok(QStringLiteral("Hasil"), {aksiHasil}),
                 }),
                 QStringLiteral("Dimensi && Teks"));

    pita->addTab(buatHalaman({
                     buatKelompok(QStringLiteral("Navigasi"), {aksiGeser, aksiZoom, aksiSemua},
                                  {aksiKePilihan, aksiBesar, aksiKecil}),
                     buatKelompok(QStringLiteral("Tampilan"), {aksiGelap, aksiLapisan}),
                     buatKelompok(QStringLiteral("Inferensi"), {aksiTangkap},
                                  {aksiTangkapUjung, aksiTangkapTengah, aksiTangkapPusat,
                                   aksiTangkapSisip, aksiTangkapTerdekat}),
                     buatKelompok(QStringLiteral("Panel"), {aksiInstruktur, aksiCariPanel}),
                 }),
                 QStringLiteral("Tampilan"));

    pita->addTab(buatHalaman({
                     buatKelompok(QStringLiteral("Bantuan"), {aksiPintasan, aksiTentang, aksiAktivasi}),
                 }),
                 QStringLiteral("Bantuan"));

    pita->setCurrentIndex(QSettings().value(QStringLiteral("tabPita"), 2).toInt());
    connect(pita, &QTabWidget::currentChanged, this,
            [](int i) { QSettings().setValue(QStringLiteral("tabPita"), i); });
    pita->setFixedHeight(pita->sizeHint().height());
    setMenuWidget(pita);
    perbaruiStatusSunting();
}

void JendelaUtama::bangunPanel()
{
    // --- Instruktur (seperti panel Instructor SketchUp) ---
    dokInstruktur = new QDockWidget(QStringLiteral("Instruktur"), this);
    dokInstruktur->setObjectName(QStringLiteral("dokInstruktur"));
    instruktur = new QTextBrowser;
    instruktur->setObjectName(QStringLiteral("instruktur"));
    instruktur->setOpenLinks(false);
    instruktur->setMinimumHeight(150);
    dokInstruktur->setWidget(instruktur);
    addDockWidget(Qt::RightDockWidgetArea, dokInstruktur);

    // --- Properti ---
    dokProperti = new QDockWidget(QStringLiteral("Properti"), this);
    dokProperti->setObjectName(QStringLiteral("dokProperti"));
    pohonProperti = new QTreeWidget;
    pohonProperti->setColumnCount(2);
    pohonProperti->setHeaderLabels({QStringLiteral("Properti"), QStringLiteral("Nilai")});
    pohonProperti->setRootIsDecorated(false);
    pohonProperti->setAlternatingRowColors(true);
    pohonProperti->setWordWrap(true);
    pohonProperti->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    pohonProperti->header()->setStretchLastSection(true);
    pohonProperti->setContextMenuPolicy(Qt::ActionsContextMenu);
    auto *salinNilai = new QAction(QStringLiteral("Salin nilai"), pohonProperti);
    connect(salinNilai, &QAction::triggered, this, [this] {
        if (QTreeWidgetItem *i = pohonProperti->currentItem())
            QApplication::clipboard()->setText(i->text(1));
    });
    pohonProperti->addAction(salinNilai);
    dokProperti->setWidget(pohonProperti);
    addDockWidget(Qt::RightDockWidgetArea, dokProperti);
    splitDockWidget(dokInstruktur, dokProperti, Qt::Vertical);

    // --- Lapisan ---
    dokLapisan = new QDockWidget(QStringLiteral("Lapisan"), this);
    dokLapisan->setObjectName(QStringLiteral("dokLapisan"));
    auto *wl = new QWidget;
    auto *vl = new QVBoxLayout(wl);
    vl->setContentsMargins(4, 4, 4, 4);
    auto *barisTombol = new QHBoxLayout;
    auto *tSemua = new QPushButton(QStringLiteral("Tampil semua"));
    auto *tTidak = new QPushButton(QStringLiteral("Sembunyi semua"));
    barisTombol->addWidget(tSemua);
    barisTombol->addWidget(tTidak);
    vl->addLayout(barisTombol);
    pohonLapisan = new QTreeWidget;
    pohonLapisan->setColumnCount(2);
    pohonLapisan->setHeaderLabels({QStringLiteral("Lapisan"), QStringLiteral("Objek")});
    pohonLapisan->setRootIsDecorated(false);
    pohonLapisan->setAlternatingRowColors(true);
    pohonLapisan->setSortingEnabled(true);
    pohonLapisan->sortByColumn(0, Qt::AscendingOrder);
    pohonLapisan->header()->setStretchLastSection(false);
    pohonLapisan->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    pohonLapisan->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    vl->addWidget(pohonLapisan);
    dokLapisan->setWidget(wl);
    addDockWidget(Qt::RightDockWidgetArea, dokLapisan);
    tabifyDockWidget(dokProperti, dokLapisan);

    connect(pohonLapisan, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *i, int kolom) {
        if (sedangIsiLapisan || kolom != 0)
            return;
        kanvas->aturLapisanTampil(i->data(0, Qt::UserRole).toString().toStdString(),
                                  i->checkState(0) == Qt::Checked);
    });
    auto aturSemua = [this](bool tampil) {
        sedangIsiLapisan = true;
        for (int r = 0; r < pohonLapisan->topLevelItemCount(); ++r) {
            QTreeWidgetItem *i = pohonLapisan->topLevelItem(r);
            i->setCheckState(0, tampil ? Qt::Checked : Qt::Unchecked);
            kanvas->aturLapisanTampil(i->data(0, Qt::UserRole).toString().toStdString(), tampil);
        }
        sedangIsiLapisan = false;
    };
    connect(tSemua, &QPushButton::clicked, this, [aturSemua] { aturSemua(true); });
    connect(tTidak, &QPushButton::clicked, this, [aturSemua] { aturSemua(false); });

    // --- Cari teks ---
    dokCari = new QDockWidget(QStringLiteral("Cari Teks"), this);
    dokCari->setObjectName(QStringLiteral("dokCari"));
    auto *wc = new QWidget;
    auto *vc = new QVBoxLayout(wc);
    vc->setContentsMargins(4, 4, 4, 4);
    isianCari = new QLineEdit;
    isianCari->setPlaceholderText(QStringLiteral("Ketik teks lalu Enter, mis. KAMAR"));
    isianCari->setClearButtonEnabled(true);
    labelCari = new QLabel(QStringLiteral("Klik ganda hasil untuk melompat ke letaknya"));
    labelCari->setWordWrap(true);
    daftarCari = new QListWidget;
    daftarCari->setAlternatingRowColors(true);
    vc->addWidget(isianCari);
    vc->addWidget(labelCari);
    vc->addWidget(daftarCari, 1);
    dokCari->setWidget(wc);
    addDockWidget(Qt::RightDockWidgetArea, dokCari);
    tabifyDockWidget(dokLapisan, dokCari);
    dokCari->hide();
    connect(isianCari, &QLineEdit::returnPressed, this, &JendelaUtama::cariTeks);
    connect(daftarCari, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *i) {
        kanvas->aturAlat(Alat::Pilih);
        kanvas->pilihObjek(i->data(Qt::UserRole).toLongLong(), true);
    });
    connect(daftarCari, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *i) {
        if (i)
            kanvas->pilihObjek(i->data(Qt::UserRole).toLongLong(), false);
    });

    // --- Hasil ukur ---
    dokHasil = new QDockWidget(QStringLiteral("Hasil Ukur"), this);
    dokHasil->setObjectName(QStringLiteral("dokHasil"));
    auto *wh = new QWidget;
    auto *vh = new QVBoxLayout(wh);
    vh->setContentsMargins(4, 4, 4, 4);
    tabelHasil = new QTableWidget(0, 3);
    tabelHasil->setHorizontalHeaderLabels({QStringLiteral("No"), QStringLiteral("Alat"), QStringLiteral("Hasil")});
    tabelHasil->verticalHeader()->setVisible(false);
    tabelHasil->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    tabelHasil->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    tabelHasil->horizontalHeader()->setStretchLastSection(true);
    tabelHasil->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tabelHasil->setSelectionBehavior(QAbstractItemView::SelectRows);
    tabelHasil->setAlternatingRowColors(true);
    tabelHasil->setWordWrap(true);
    auto *bh = new QHBoxLayout;
    auto *tSalin = new QPushButton(QStringLiteral("Salin semua"));
    auto *tBersih = new QPushButton(QStringLiteral("Bersihkan"));
    bh->addStretch(1);
    bh->addWidget(tSalin);
    bh->addWidget(tBersih);
    vh->addWidget(tabelHasil, 1);
    vh->addLayout(bh);
    dokHasil->setWidget(wh);
    addDockWidget(Qt::BottomDockWidgetArea, dokHasil);
    resizeDocks({dokHasil}, {190}, Qt::Vertical);
    dokHasil->hide();
    connect(tSalin, &QPushButton::clicked, this, [this] {
        QString isi;
        for (int r = 0; r < tabelHasil->rowCount(); ++r)
            isi += QStringLiteral("%1\t%2\t%3\n").arg(tabelHasil->item(r, 0)->text(),
                                                     tabelHasil->item(r, 1)->text(),
                                                     tabelHasil->item(r, 2)->text());
        QApplication::clipboard()->setText(isi);
        labelInfo->setText(QStringLiteral("%1 hasil ukur disalin ke papan klip").arg(tabelHasil->rowCount()));
    });
    connect(tBersih, &QPushButton::clicked, this, [this] { tabelHasil->setRowCount(0); });

    resizeDocks({dokProperti}, {340}, Qt::Horizontal);
    resizeDocks({dokInstruktur, dokProperti}, {190, 420}, Qt::Vertical);
    dokProperti->raise();
}

void JendelaUtama::terapkanTangkap()
{
    if (!aksiTangkap || !aksiTangkapTerdekat)
        return;
    ModeTangkap m;
    m.aktif = aksiTangkap->isChecked();
    m.ujung = aksiTangkapUjung->isChecked();
    m.tengah = aksiTangkapTengah->isChecked();
    m.pusat = aksiTangkapPusat->isChecked();
    m.sisip = aksiTangkapSisip->isChecked();
    m.terdekat = aksiTangkapTerdekat->isChecked();
    kanvas->aturModeTangkap(m);
    for (QAction *a : {aksiTangkapUjung, aksiTangkapTengah, aksiTangkapPusat,
                       aksiTangkapSisip, aksiTangkapTerdekat})
        a->setEnabled(m.aktif);
    if (labelInfo)
        labelInfo->setText(m.aktif ? QStringLiteral("Tangkap titik: hidup") : QStringLiteral("Tangkap titik: mati"));
}

// ---------------------------------------------------------------
// Berkas
// ---------------------------------------------------------------

void JendelaUtama::perbaruiBerkasTerakhir(const QString &jalurBaru)
{
    QSettings s;
    QStringList daftar = s.value(QStringLiteral("berkasTerakhir")).toStringList();
    if (!jalurBaru.isEmpty()) {
        daftar.removeAll(jalurBaru);
        daftar.prepend(jalurBaru);
        while (daftar.size() > MAKS_BERKAS_TERAKHIR)
            daftar.removeLast();
        s.setValue(QStringLiteral("berkasTerakhir"), daftar);
    }
    menuTerakhir->clear();
    for (const QString &j : daftar) {
        QAction *a = menuTerakhir->addAction(QFileInfo(j).fileName());
        a->setToolTip(j);
        a->setEnabled(QFileInfo::exists(j));
        connect(a, &QAction::triggered, this, [this, j] { bukaBerkas(j); });
    }
    if (daftar.isEmpty())
        menuTerakhir->addAction(QStringLiteral("(belum ada)"))->setEnabled(false);
}

void JendelaUtama::pilihBerkas()
{
    QSettings pengaturan;
    const QString folder = pengaturan.value(QStringLiteral("folderTerakhir")).toString();
    const QString jalur = QFileDialog::getOpenFileName(
        this, QStringLiteral("Buka Gambar"), folder,
        QStringLiteral("Gambar CAD (*.dwg *.dxf);;DWG (*.dwg);;DXF (*.dxf)"));
    if (!jalur.isEmpty())
        bukaBerkas(jalur);
}

void JendelaUtama::bukaBerkas(const QString &jalur)
{
    if (pengawas.isRunning())
        return;
    if (!konfirmasiBuang())
        return;
    QSettings().setValue(QStringLiteral("folderTerakhir"), QFileInfo(jalur).absolutePath());
    jalurSedangDibuka = jalur;
    aturSibuk(true, QStringLiteral("Membuka %1 …").arg(QFileInfo(jalur).fileName()));
    pengawas.setFuture(QtConcurrent::run(kerjakanBuka, jalur));
}

void JendelaUtama::selesaiMembuka()
{
    HasilBuka h = pengawas.result();
    aturSibuk(false);

    if (!h.muat.berhasil) {
        labelInfo->setText(QStringLiteral("Gagal membuka berkas"));
        QMessageBox::warning(this, QStringLiteral("Tidak dapat membuka"), h.muat.pesan);
        return;
    }

    // Muat ulang berkas yang sama (mis. setelah Simpan): pertahankan tampilan
    const bool berkasSama = dokumenAktif && h.muat.dokumen
                            && QFileInfo(dokumenAktif->jalurBerkas) == QFileInfo(h.muat.dokumen->jalurBerkas);
    const QTransform tampilanLama = kanvas->transform();
    const QPointF pusatLama = kanvas->mapToScene(kanvas->viewport()->rect().center());
    std::shared_ptr<Dokumen> lama = dokumenAktif;   // tahan sampai kanvas berganti isi
    dokumenAktif = h.muat.dokumen;
    if (dokumenAktif && !dokumenAktif->cariLapisan(kanvas->lapisanAktif()))
        kanvas->aturLapisanAktif("0");
    if (dialogCetak && dokumenAktif && dialogCetak->property("berkas").toString() != dokumenAktif->jalurBerkas) {
        dialogCetak->deleteLater();          // area kotak milik gambar sebelumnya
        dialogCetak = nullptr;
    }
    Dokumen &d = *dokumenAktif;
    const long jumlahObjek = h.susun.jumlahObjek;
    const std::map<std::string, long> perLapisan = h.susun.objekPerLapisan;
    kanvas->aturSatuan(d.satuanSisip);
    aksiDimensi->setChecked(true);
    kanvas->tampilkan(std::move(h.susun), d);
    if (berkasSama) {
        kanvas->setTransform(tampilanLama);
        kanvas->centerOn(pusatLama);
    }
    lama.reset();

    perbaruiBerkasTerakhir(d.jalurBerkas);
    isiPanelLapisan(perLapisan);
    tampilkanPilihan();
    daftarCari->clear();
    tabelHasil->setRowCount(0);

    perbaruiStatusSunting();
    labelSatuan->setText(QStringLiteral("Satuan: %1").arg(namaSatuan(d.satuanSisip)));

    QString info = QStringLiteral("%1 · %2 entitas · %3 objek tampil · %4 lapisan · %5 dtk")
                       .arg(d.jenisBerkas)
                       .arg(d.jumlahEntitas)
                       .arg(jumlahObjek)
                       .arg(d.lapisan.size())
                       .arg(QString::number(h.milidetik / 1000.0, 'f', 1));
    if (d.jumlahDilewati > 0)
        info += QStringLiteral(" · %1 belum didukung").arg(d.jumlahDilewati);
    labelInfo->setText(info);
    if (!pesanSetelahMuat.isEmpty()) {
        labelInfo->setText(pesanSetelahMuat);
        pesanSetelahMuat.clear();
    }

    if (!h.muat.pesan.isEmpty())
        QMessageBox::information(this, QStringLiteral("Perhatian"), h.muat.pesan);
    if (jumlahObjek == 0)
        QMessageBox::information(this, QStringLiteral("Ruang model kosong"),
                                 QStringLiteral("Berkas terbaca, tetapi ruang model tidak berisi "
                                                "objek yang dapat ditampilkan. Gambar mungkin "
                                                "berada di layout (belum didukung)."));
}

void JendelaUtama::isiPanelLapisan(const std::map<std::string, long> &objekPerLapisan)
{
    sedangIsiLapisan = true;
    pohonLapisan->setSortingEnabled(false);
    pohonLapisan->clear();
    if (dokumenAktif) {
        for (const auto &[kunci, l] : dokumenAktif->lapisan) {
            auto *i = new QTreeWidgetItem(pohonLapisan);
            const QString nama = QString::fromStdString(l.nama);
            i->setText(0, nama);
            i->setData(0, Qt::UserRole, QString::fromStdString(kunci));
            i->setFlags(i->flags() | Qt::ItemIsUserCheckable);
            i->setCheckState(0, kanvas->lapisanTampil(kunci) ? Qt::Checked : Qt::Unchecked);
            const QColor w = l.warna24 >= 0 ? aci::dari24bit(l.warna24) : aci::keRgb(std::abs(l.warna));
            QPixmap kotak(12, 12);
            kotak.fill(w);
            i->setIcon(0, QIcon(kotak));
            auto it = objekPerLapisan.find(l.nama);
            const long n = it != objekPerLapisan.end() ? it->second : 0;
            i->setData(1, Qt::DisplayRole, static_cast<qlonglong>(n));
            if (l.padam || l.beku)
                i->setToolTip(0, l.beku ? QStringLiteral("Beku di berkas") : QStringLiteral("Padam di berkas"));
        }
    }
    pohonLapisan->setSortingEnabled(true);
    sedangIsiLapisan = false;
    dokLapisan->setWindowTitle(QStringLiteral("Lapisan (%1)").arg(pohonLapisan->topLevelItemCount()));
}

// ---------------------------------------------------------------
// Properti, hasil ukur, teks
// ---------------------------------------------------------------

void JendelaUtama::tampilkanPilihan()
{
    pohonProperti->clear();
    const std::vector<long> &pilihan = kanvas->pilihan();
    if (pilihan.empty()) {
        auto *i = new QTreeWidgetItem(pohonProperti);
        i->setText(0, QStringLiteral("—"));
        i->setText(1, QStringLiteral("Klik objek di kanvas (Spasi = Pilih)"));
        dokProperti->setWindowTitle(QStringLiteral("Info Entitas"));
        return;
    }
    const std::vector<long> objPilih = kanvas->objekDariPilihan();
    if (pilihan.size() > 1 || objPilih.size() != 1) {
        tampilkanRingkasanPilihan();
        return;
    }
    dokProperti->setWindowTitle(QStringLiteral("Info Entitas"));
    pohonProperti->setRootIsDecorated(false);
    const ObjekDatar &o = kanvas->objek()[static_cast<size_t>(objPilih.front())];
    auto baris = [&](const QString &k, const QString &v) {
        auto *i = new QTreeWidgetItem(pohonProperti);
        i->setText(0, k);
        i->setText(1, v);
        i->setToolTip(1, v);
        return i;
    };
    auto titik = [&](const QPointF &p) {
        return QStringLiteral("X %1 · Y %2").arg(formatAngka(p.x()), formatAngka(p.y()));
    };

    baris(QStringLiteral("Jenis"), QString::fromLatin1(o.jenis));
    const Lapisan *l = dokumenAktif ? dokumenAktif->cariLapisan(o.lapisan) : nullptr;
    baris(QStringLiteral("Lapisan"), QString::fromStdString(l ? l->nama : o.lapisan));
    if (o.blokInduk)
        baris(QStringLiteral("Bagian blok"), QString::fromStdString(*o.blokInduk));
    if (o.dimensi)
        baris(QStringLiteral("Bagian dimensi"), QStringLiteral("ya"));
    {
        const QColor w = QColor::fromRgb(o.warna);
        QTreeWidgetItem *i = baris(QStringLiteral("Warna"), QStringLiteral("RGB %1, %2, %3 (%4)")
                                                              .arg(w.red()).arg(w.green()).arg(w.blue())
                                                              .arg(w.name().toUpper()));
        QPixmap kotak(12, 12);
        kotak.fill(w);
        i->setIcon(1, QIcon(kotak));
    }
    if (!o.teks.isEmpty()) {
        baris(QStringLiteral("Teks"), o.teks);
        baris(QStringLiteral("Titik sisip"), titik(o.titikTeks));
    }
    if (o.panjang >= 0)
        baris(o.tertutup ? QStringLiteral("Keliling") : QStringLiteral("Panjang"), kanvas->formatPanjang(o.panjang));
    if (o.luas >= 0)
        baris(QStringLiteral("Luas"), kanvas->formatLuas(o.luas));
    if (o.punyaPusat)
        baris(QStringLiteral("Pusat"), titik(o.pusat));
    if (o.jari > 0) {
        baris(QStringLiteral("Jari-jari"), kanvas->formatPanjang(o.jari));
        baris(QStringLiteral("Diameter"), kanvas->formatPanjang(o.jari * 2));
        if (o.sapuan > 0 && o.sapuan < 6.2831)
            baris(QStringLiteral("Sudut busur"), QStringLiteral("%1°").arg(formatAngka(o.sapuan * 180.0 / 3.14159265358979323846, 2)));
    }
    if (o.jenis == std::string("LINE") && o.titikUjung.size() == 2) {
        baris(QStringLiteral("Titik awal"), titik(o.titikUjung[0]));
        baris(QStringLiteral("Titik akhir"), titik(o.titikUjung[1]));
        const QPointF d = o.titikUjung[1] - o.titikUjung[0];
        double s = std::atan2(d.y(), d.x()) * 180.0 / 3.14159265358979323846;
        if (s < 0)
            s += 360.0;
        baris(QStringLiteral("Sudut"), QStringLiteral("%1°").arg(formatAngka(s, 2)));
    } else if (!o.titikUjung.empty() && o.jari <= 0) {
        baris(QStringLiteral("Jumlah simpul"), QString::number(o.titikUjung.size()));
    }
    {
        const Penyunting &ps = kanvas->penyunting();
        const long e = pilihan.front();
        const QString bisa = ps.bisaGeserSimpul(e) ? QStringLiteral("pindah, geser titik, hapus")
                             : ps.bisaUbahJari(e) ? QStringLiteral("pindah, ubah jari-jari, hapus")
                             : ps.bisaDipindah(e) ? QStringLiteral("pindah, hapus")
                                                  : QStringLiteral("hapus saja");
        baris(QStringLiteral("Dapat disunting"), bisa);
    }
    baris(QStringLiteral("Batas kiri-bawah"), titik(o.batas.topLeft()));
    baris(QStringLiteral("Batas kanan-atas"), titik(o.batas.bottomRight()));
    baris(QStringLiteral("Lebar × tinggi"), QStringLiteral("%1 × %2")
                                               .arg(kanvas->formatAngka(o.batas.width(), 2),
                                                    kanvas->formatAngka(o.batas.height(), 2)));
}

void JendelaUtama::tampilkanRingkasanPilihan()
{
    const std::vector<long> &entitas = kanvas->pilihan();
    const std::vector<long> pilihan = kanvas->objekDariPilihan();
    dokProperti->setWindowTitle(QStringLiteral("Info Entitas — %1 objek").arg(entitas.size()));
    std::map<QString, long> perJenis;
    std::map<QString, long> perLapisan;
    double totalPanjang = 0.0, totalLuas = 0.0;
    long nPanjang = 0, nLuas = 0;
    QRectF batas;
    for (long i : pilihan) {
        const ObjekDatar &o = kanvas->objek()[static_cast<size_t>(i)];
        ++perJenis[QString::fromLatin1(o.jenis)];
        const Lapisan *l = dokumenAktif ? dokumenAktif->cariLapisan(o.lapisan) : nullptr;
        ++perLapisan[QString::fromStdString(l ? l->nama : o.lapisan)];
        if (o.panjang >= 0 && !o.isian) {
            totalPanjang += o.panjang;
            ++nPanjang;
        }
        if (o.luas >= 0 && o.jenis != std::string("HATCH")) {
            totalLuas += o.luas;
            ++nLuas;
        }
        batas = batas.isNull() ? o.batas : batas.united(o.batas);
    }
    auto baris = [&](QTreeWidgetItem *induk, const QString &k, const QString &v) {
        auto *i = induk ? new QTreeWidgetItem(induk) : new QTreeWidgetItem(pohonProperti);
        i->setText(0, k);
        i->setText(1, v);
        i->setToolTip(1, v);
        return i;
    };
    baris(nullptr, QStringLiteral("Jumlah objek"), QString::number(entitas.size()));
    if (entitas.size() == 1 && kanvas->dokumen()) {
        const Primitif &p = kanvas->dokumen()->ruangModel[static_cast<size_t>(entitas.front())];
        baris(nullptr, QStringLiteral("Jenis"), QString::fromLatin1(p.jenisEntitas));
        if (p.jenis == Primitif::Jenis::Sisipan) {
            baris(nullptr, QStringLiteral("Blok"), QString::fromStdString(p.namaBlok));
            const QPointF t = Penyunting::titikSisip(p);
            baris(nullptr, QStringLiteral("Titik sisip"), QStringLiteral("X %1 · Y %2").arg(formatAngka(t.x()), formatAngka(t.y())));
        }
        baris(nullptr, QStringLiteral("Dapat disunting"),
              kanvas->penyunting().bisaDipindah(entitas.front()) ? QStringLiteral("pindah, hapus") : QStringLiteral("hapus saja"));
    }
    if (pilihan.size() != entitas.size())
        baris(nullptr, QStringLiteral("Bagian terurai"), QString::number(pilihan.size()));
    if (nPanjang > 0)
        baris(nullptr, QStringLiteral("Total panjang"),
              QStringLiteral("%1 (%2 objek)").arg(kanvas->formatPanjang(totalPanjang)).arg(nPanjang));
    if (nLuas > 0)
        baris(nullptr, QStringLiteral("Total luas bentuk tertutup"),
              QStringLiteral("%1 (%2 objek)").arg(kanvas->formatLuas(totalLuas)).arg(nLuas));
    baris(nullptr, QStringLiteral("Lebar × tinggi pilihan"),
          QStringLiteral("%1 × %2").arg(kanvas->formatAngka(batas.width(), 2), kanvas->formatAngka(batas.height(), 2)));
    QTreeWidgetItem *jenis = baris(nullptr, QStringLiteral("Per jenis"), QString());
    for (const auto &[k, n] : perJenis)
        baris(jenis, QStringLiteral("  ") + k, QString::number(n));
    QTreeWidgetItem *lap = baris(nullptr, QStringLiteral("Per lapisan"), QString());
    int ditampilkan = 0;
    for (const auto &[k, n] : perLapisan) {
        if (++ditampilkan > 40)
            break;
        baris(lap, QStringLiteral("  ") + k, QString::number(n));
    }
    pohonProperti->setRootIsDecorated(true);
    pohonProperti->expandAll();
}

void JendelaUtama::perbaruiInstruktur()
{
    struct Info { const char *judul; const char *kunci; const char *uraian; };
    Info info{"Pilih", "Spasi", "Memilih objek untuk dilihat informasinya."};
    switch (kanvas->alatAktif()) {
    case Alat::Pilih: info = {"Pilih", "Spasi", "Klik objek untuk memilih. Shift+klik menambah/mengurangi. Seret <b>kiri→kanan</b> memilih objek yang masuk penuh ke kotak; seret <b>kanan→kiri</b> memilih objek yang tersentuh.<br>Objek terpilih menampilkan <b>titik pegang</b>: kotak <span style='color:#2563EB'>biru</span> = geser titik, kotak bertanda + = pindah, bulatan <span style='color:#EA580C'>jingga</span> = jari-jari. Seret (atau klik lalu klik tujuan). <b>Delete</b> menghapus, <b>Ctrl+Z</b> mengurungkan, <b>Ctrl+S</b> menyimpan ke DXF."}; break;
    case Alat::Geser: info = {"Geser", "H", "Seret dengan tombol kiri untuk menggeser tampilan. Tombol tengah tetikus menggeser di alat mana pun."}; break;
    case Alat::Zoom: info = {"Zoom", "Z", "Seret ke atas untuk memperbesar, ke bawah untuk memperkecil. Roda tetikus zoom di titik kursor. Shift+Z menampilkan semua."}; break;
    case Alat::Meteran: info = {"Meteran", "T", "Mengukur jarak dua titik sekaligus ΔX, ΔY, dan sudutnya. Ikuti titik berwarna: <span style='color:#16A34A'>hijau = Ujung</span>, <span style='color:#06B6D4'>biru muda = Tengah</span>, <span style='color:#DC2626'>merah = Pada Garis</span>. Garis putus <span style='color:#DC2626'>merah</span>/<span style='color:#16A34A'>hijau</span> berarti sejajar sumbu X/Y."}; break;
    case Alat::Luas: info = {"Luas", "—", "Klik <b>sekali di dalam</b> bidang tertutup (polyline, lingkaran, arsir) untuk luas tepatnya; atau klik titik-titik sudut satu per satu lalu Enter / klik kanan / klik titik pertama."}; break;
    case Alat::Koordinat: info = {"Koordinat", "—", "Klik titik untuk membaca koordinat X dan Y gambar."}; break;
    case Alat::JariJari: info = {"Jari-jari", "—", "Klik garis lingkaran atau busur."}; break;
    case Alat::Diameter: info = {"Diameter", "—", "Klik garis lingkaran atau busur."}; break;
    case Alat::Sudut: info = {"Sudut", "—", "Klik titik puncak, lalu satu titik pada tiap lengan."}; break;
    case Alat::PanjangBusur: info = {"Panjang Busur", "—", "Klik busur, lingkaran, garis, atau polyline untuk membaca panjangnya."}; break;
    case Alat::Garis: info = {"Garis", "L", "Klik titik awal, lalu titik-titik berikutnya (garis berantai). Ketik panjang lalu <b>Enter</b> untuk panjang tepat searah kursor. Garis merah/hijau = sejajar sumbu. <b>Enter</b>/klik kanan = selesai."}; break;
    case Alat::Polyline: info = {"Polyline", "P", "Klik titik demi titik. Klik titik pertama untuk menutup; <b>Enter</b>/klik kanan/klik ganda = selesai terbuka; <b>Backspace</b> = urungkan titik. Ketik panjang + Enter untuk segmen tepat."}; break;
    case Alat::Persegi: info = {"Persegi", "R", "Klik satu sudut lalu sudut seberangnya, atau ketik <b>lebar;tinggi</b> lalu Enter (arah mengikuti kursor)."}; break;
    case Alat::Lingkaran: info = {"Lingkaran", "C", "Klik titik pusat, lalu titik pada keliling atau ketik jari-jari + Enter."}; break;
    case Alat::Busur: info = {"Busur", "A", "Klik titik awal, titik yang dilalui, lalu titik akhir."}; break;
    case Alat::Teks: info = {"Teks", "X", "Klik titik sisip, lalu isi teks, tinggi huruf, dan sudutnya."}; break;
    case Alat::Pindah: info = {"Pindah", "M", "Pilih objek dulu. Klik titik dasar, lalu titik tujuan (atau ketik jarak + Enter searah kursor)."}; break;
    case Alat::Salin: info = {"Salin", "O", "Pilih objek dulu. Klik titik dasar, lalu klik tujuan sebanyak salinan yang diinginkan. Esc = selesai."}; break;
    case Alat::Putar: info = {"Putar", "Q", "Pilih objek dulu. Klik titik pusat, lalu klik arah sudut baru atau ketik derajat (berlawanan jarum jam) + Enter."}; break;
    case Alat::Skala: info = {"Skala", "S", "Pilih objek dulu. Klik titik dasar, lalu ketik faktor + Enter — atau klik titik acuan dan titik baru (faktor = jarak baru ÷ jarak acuan)."}; break;
    case Alat::Cermin: info = {"Cermin", "I", "Pilih objek dulu. Klik dua titik garis cermin. Hasilnya salinan cermin; tahan <b>Ctrl</b> saat klik kedua untuk menghapus aslinya. Teks tetap terbaca."}; break;
    }
    instruktur->setHtml(QStringLiteral(
        "<div style='font-family:Segoe UI, sans-serif;'>"
        "<div style='font-size:13pt; font-weight:600; color:#0F766E;'>%1 <span style='font-size:9pt; color:#6B7A78;'>%2</span></div>"
        "<p style='margin:6px 0; color:#1F2933;'>%3</p>"
        "<div style='background:#E9F3F1; border-left:3px solid #0F766E; padding:6px 8px; color:#0B3B37;'><b>Sekarang:</b> %4</div>"
        "<p style='margin:8px 0 0 0; font-size:8.5pt; color:#6B7A78;'>Esc batal/kembali ke Pilih · Roda = zoom · Tombol tengah = geser · F1 = semua pintasan</p>"
        "</div>")
        .arg(QString::fromUtf8(info.judul),
             QString::fromUtf8(info.kunci) == QStringLiteral("—") ? QString()
                 : QStringLiteral("(%1)").arg(QString::fromUtf8(info.kunci)),
             QString::fromUtf8(info.uraian),
             petunjukKini.toHtmlEscaped()));
}

void JendelaUtama::tampilkanMenuKonteks(const QPoint &posGlobal, long objekDiKlik)
{
    QMenu menu(this);
    const std::vector<long> &pilihan = kanvas->pilihan();
    std::string kunciLapisan;
    QString namaLapisan;
    if (objekDiKlik >= 0) {
        const ObjekDatar &o = kanvas->objek()[static_cast<size_t>(objekDiKlik)];
        kunciLapisan = hurufBesar(o.lapisan);
        const Lapisan *l = dokumenAktif ? dokumenAktif->cariLapisan(o.lapisan) : nullptr;
        namaLapisan = QString::fromStdString(l ? l->nama : o.lapisan);
    }

    QAction *info = menu.addAction(ikonTelisik(QStringLiteral("properti")), QStringLiteral("Info Entitas"));
    info->setEnabled(!pilihan.empty());
    connect(info, &QAction::triggered, this, [this] {
        dokProperti->show();
        dokProperti->raise();
    });
    QAction *zoom = menu.addAction(ikonTelisik(QStringLiteral("semua")), QStringLiteral("Zoom ke Pilihan\tShift+F"));
    zoom->setEnabled(!pilihan.empty());
    connect(zoom, &QAction::triggered, kanvas, &Kanvas::zoomKePilihan);
    menu.addSeparator();
    if (!kunciLapisan.empty()) {
        QAction *pilihLap = menu.addAction(QStringLiteral("Pilih Semua di Lapisan \"%1\"").arg(namaLapisan));
        connect(pilihLap, &QAction::triggered, this, [this, kunciLapisan] { kanvas->pilihSemuaDiLapisan(kunciLapisan); });
        QAction *sembunyi = menu.addAction(ikonTelisik(QStringLiteral("lapisan")),
                                           QStringLiteral("Sembunyikan Lapisan \"%1\"").arg(namaLapisan));
        connect(sembunyi, &QAction::triggered, this, [this, kunciLapisan] { kanvas->aturLapisanTampil(kunciLapisan, false); });
        QAction *isolasi = menu.addAction(QStringLiteral("Isolasi Lapisan \"%1\"").arg(namaLapisan));
        connect(isolasi, &QAction::triggered, this, [this, kunciLapisan] { kanvas->isolasiLapisan(kunciLapisan); });
    }
    menu.addSeparator();
    menu.addAction(aksiHapus);
    menu.addAction(aksiUrungkan);
    menu.addAction(aksiUlangi);
    menu.addSeparator();
    QAction *semuaLap = menu.addAction(QStringLiteral("Tampilkan Semua Lapisan"));
    connect(semuaLap, &QAction::triggered, kanvas, &Kanvas::tampilkanSemuaLapisan);
    menu.addSeparator();
    QAction *salin = menu.addAction(QStringLiteral("Salin Info"));
    salin->setEnabled(!pilihan.empty());
    connect(salin, &QAction::triggered, this, [this] {
        QString isi;
        QTreeWidgetItemIterator it(pohonProperti);
        while (*it) {
            isi += QStringLiteral("%1\t%2\n").arg((*it)->text(0).trimmed(), (*it)->text(1));
            ++it;
        }
        QApplication::clipboard()->setText(isi);
        labelInfo->setText(QStringLiteral("Info entitas disalin ke papan klip"));
    });
    QAction *lepas = menu.addAction(QStringLiteral("Lepas Pilihan\tEsc"));
    lepas->setEnabled(!pilihan.empty());
    connect(lepas, &QAction::triggered, kanvas, &Kanvas::lepasPilihan);
    menu.exec(posGlobal);
}

void JendelaUtama::sinkronLapisan()
{
    sedangIsiLapisan = true;
    for (int r = 0; r < pohonLapisan->topLevelItemCount(); ++r) {
        QTreeWidgetItem *i = pohonLapisan->topLevelItem(r);
        const std::string kunci = i->data(0, Qt::UserRole).toString().toStdString();
        i->setCheckState(0, kanvas->lapisanTampil(kunci) ? Qt::Checked : Qt::Unchecked);
    }
    sedangIsiLapisan = false;
}

void JendelaUtama::catatHasilUkur(const QString &alat, const QString &nilai)
{
    const int r = tabelHasil->rowCount();
    tabelHasil->insertRow(r);
    tabelHasil->setItem(r, 0, new QTableWidgetItem(QString::number(r + 1)));
    tabelHasil->setItem(r, 1, new QTableWidgetItem(alat));
    tabelHasil->setItem(r, 2, new QTableWidgetItem(nilai));
    tabelHasil->item(r, 2)->setToolTip(nilai);
    tabelHasil->resizeRowToContents(r);
    tabelHasil->scrollToBottom();
    labelInfo->setText(QStringLiteral("%1: %2").arg(alat, nilai));
}

void JendelaUtama::cariTeks()
{
    daftarCari->clear();
    const QString kunci = isianCari->text().trimmed();
    if (kunci.isEmpty() || !kanvas->adaGambar()) {
        labelCari->setText(QStringLiteral("Ketik teks yang dicari lalu tekan Enter"));
        return;
    }
    const auto &semua = kanvas->objek();
    int jumlah = 0;
    for (size_t i = 0; i < semua.size(); ++i) {
        const ObjekDatar &o = semua[i];
        if (o.teks.isEmpty() || !o.teks.contains(kunci, Qt::CaseInsensitive))
            continue;
        if (++jumlah > MAKS_HASIL_CARI)
            continue;
        const Lapisan *l = dokumenAktif ? dokumenAktif->cariLapisan(o.lapisan) : nullptr;
        auto *item = new QListWidgetItem(QStringLiteral("%1\n   %2 · X %3 Y %4")
                                             .arg(QString(o.teks).simplified(),
                                                  QString::fromStdString(l ? l->nama : o.lapisan),
                                                  formatAngka(o.titikTeks.x(), 0),
                                                  formatAngka(o.titikTeks.y(), 0)));
        item->setData(Qt::UserRole, static_cast<qlonglong>(i));
        daftarCari->addItem(item);
    }
    labelCari->setText(jumlah == 0 ? QStringLiteral("Tidak ditemukan: \"%1\"").arg(kunci)
                       : jumlah > MAKS_HASIL_CARI
                           ? QStringLiteral("%1 hasil (ditampilkan %2 pertama) · klik ganda untuk melompat").arg(jumlah).arg(MAKS_HASIL_CARI)
                           : QStringLiteral("%1 hasil · klik ganda untuk melompat").arg(jumlah));
}

void JendelaUtama::ekstrakTeks()
{
    if (!kanvas->adaGambar() || !dokumenAktif) {
        labelInfo->setText(QStringLiteral("Buka gambar dulu"));
        return;
    }
    const QFileInfo asal(dokumenAktif->jalurBerkas);
    const QString usul = asal.absolutePath() + QLatin1Char('/') + asal.completeBaseName() + QStringLiteral("_teks.csv");
    const QString jalur = QFileDialog::getSaveFileName(this, QStringLiteral("Ekstrak Teks ke CSV"), usul,
                                                       QStringLiteral("CSV (*.csv)"));
    if (jalur.isEmpty())
        return;
    QFile f(jalur);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, QStringLiteral("Gagal menyimpan"), f.errorString());
        return;
    }
    QTextStream out(&f);
    out.setEncoding(QStringConverter::Utf8);
    out.setGenerateByteOrderMark(true);           // agar Excel membaca UTF-8
    out << "No;Teks;X;Y;Lapisan;Jenis;Bagian dimensi\n";
    int n = 0;
    const auto &semua = kanvas->objek();
    for (const ObjekDatar &o : semua) {
        if (o.teks.isEmpty())
            continue;
        const Lapisan *l = dokumenAktif->cariLapisan(o.lapisan);
        out << ++n << ';' << kutipCsv(o.teks) << ';' << formatAngka(o.titikTeks.x(), 3) << ';'
            << formatAngka(o.titikTeks.y(), 3) << ';' << kutipCsv(QString::fromStdString(l ? l->nama : o.lapisan))
            << ';' << o.jenis << ';' << (o.dimensi ? "ya" : "tidak") << '\n';
    }
    f.close();
    labelInfo->setText(QStringLiteral("%1 teks diekstrak ke %2").arg(n).arg(QFileInfo(jalur).fileName()));
    QMessageBox::information(this, QStringLiteral("Ekstrak Teks"),
                             QStringLiteral("%1 teks tersimpan di:\n%2").arg(n).arg(QDir::toNativeSeparators(jalur)));
}

void JendelaUtama::simpanTampilanPng()
{
    if (!kanvas->adaGambar()) {
        labelInfo->setText(QStringLiteral("Buka gambar dulu"));
        return;
    }
    const QFileInfo asal(dokumenAktif ? dokumenAktif->jalurBerkas : QString());
    const QString usul = asal.absolutePath() + QLatin1Char('/') + asal.completeBaseName() + QStringLiteral("_tampilan.png");
    const QString jalur = QFileDialog::getSaveFileName(this, QStringLiteral("Simpan Tampilan PNG"), usul,
                                                       QStringLiteral("PNG (*.png)"));
    if (jalur.isEmpty())
        return;
    if (kanvas->viewport()->grab().save(jalur, "PNG"))
        labelInfo->setText(QStringLiteral("Tampilan tersimpan: %1").arg(QFileInfo(jalur).fileName()));
    else
        QMessageBox::warning(this, QStringLiteral("Gagal menyimpan"), QStringLiteral("Tidak dapat menulis %1").arg(jalur));
}

// ---------------------------------------------------------------
// Lain-lain
// ---------------------------------------------------------------

void JendelaUtama::perbaruiKoordinat(double x, double y)
{
    labelKoordinat->setText(QStringLiteral("X %1   Y %2").arg(formatAngka(x), formatAngka(y)));
}

void JendelaUtama::aturSibuk(bool sibuk, const QString &pesan)
{
    indikator->setVisible(sibuk);
    if (sibuk) {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        labelInfo->setText(pesan);
    } else {
        QApplication::restoreOverrideCursor();
    }
}

void JendelaUtama::tampilkanPintasan()
{
    QMessageBox::information(
        this, QStringLiteral("Pintasan TELISIK (gaya SketchUp)"),
        QStringLiteral("<table cellpadding='3'>"
                       "<tr><td colspan='2'><b>Alat</b></td></tr>"
                       "<tr><td><b>Spasi</b></td><td>Pilih</td></tr>"
                       "<tr><td><b>T</b></td><td>Meteran (jarak, ΔX, ΔY, sudut)</td></tr>"
                       "<tr><td><b>H</b> / <b>Z</b></td><td>Geser / Zoom (seret)</td></tr>"
                       "<tr><td><b>L P R C A X</b></td><td>Garis, Polyline, Persegi, Lingkaran, Busur, Teks</td></tr>"
                       "<tr><td><b>M O Q S I E</b></td><td>Pindah, Salin, Putar, Skala, Cermin, Hapus</td></tr>"
                       "<tr><td><b>Angka + Enter</b></td><td>Panjang/jarak/sudut/faktor tepat saat menggambar</td></tr>"
                       "<tr><td><b>Ctrl+P</b></td><td>Cetak / PDF</td></tr>"
                       "<tr><td colspan='2'><b>Tampilan</b></td></tr>"
                       "<tr><td><b>Roda tetikus</b></td><td>Zoom di titik kursor</td></tr>"
                       "<tr><td><b>Tombol tengah</b></td><td>Geser; klik ganda = tampilkan semua</td></tr>"
                       "<tr><td><b>Shift+Z</b> / Home</td><td>Tampilkan semua</td></tr>"
                       "<tr><td><b>Shift+F</b></td><td>Zoom ke pilihan</td></tr>"
                       "<tr><td><b>Ctrl+D</b></td><td>Latar gelap/terang</td></tr>"
                       "<tr><td colspan='2'><b>Pilihan dan ukur</b></td></tr>"
                       "<tr><td><b>Seret kiri→kanan</b></td><td>Pilih yang masuk penuh</td></tr>"
                       "<tr><td><b>Seret kanan→kiri</b></td><td>Pilih yang tersentuh</td></tr>"
                       "<tr><td><b>Shift+klik</b></td><td>Tambah/kurangi pilihan</td></tr>"
                       "<tr><td><b>Ctrl+A</b></td><td>Pilih semua</td></tr>"
                       "<tr><td><b>Klik kanan</b></td><td>Menu konteks (alat Pilih) / Enter (alat ukur)</td></tr>"
                       "<tr><td><b>F3</b></td><td>Inferensi titik hidup/mati</td></tr>"
                       "<tr><td><b>Enter</b> / <b>Backspace</b></td><td>Selesaikan luas / urungkan titik</td></tr>"
                       "<tr><td><b>Esc</b></td><td>Batal ukur · kembali ke Pilih · lepas pilihan</td></tr>"
                       "<tr><td><b>Ctrl+F</b></td><td>Cari teks</td></tr>"
                       "</table>"));
}

void JendelaUtama::tampilkanTentang()
{
    QMessageBox::about(
        this, QStringLiteral("Tentang TELISIK"),
        QStringLiteral("<h3>TELISIK %1</h3>"
                       "<p>Penampil dan pengukur gambar DWG/DXF.</p>"
                       "<p>Status: <b>%3</b><br>Nomor Mesin: <code>%4</code></p>"
                       "<p>Pembaca berkas: libdxfrw (lisensi GPL v2). Tanda tangan serial: Monocypher (BSD-2/CC0).<br>"
                       "Antarmuka: Qt %2 (LGPL).</p>"
                       "<p>TELISIK memakai pustaka berlisensi GPL; kode sumber TELISIK tersedia bagi pemegang "
                       "salinan sesuai ketentuan GPL — hubungi penjual.</p>")
            .arg(QStringLiteral(TELISIK_VERSI), QString::fromLatin1(qVersion()),
                 lisensi::aktif() ? QStringLiteral("Berlisensi (seumur hidup)")
                                  : QStringLiteral("Versi gratis — lihat & ukur"),
                 lisensi::nomorMesin()));
}

// ---------------------------------------------------------------
// Penyuntingan dan penyimpanan (Fase E1)
// ---------------------------------------------------------------

void JendelaUtama::perbaruiStatusSunting()
{
    const Penyunting &ps = kanvas->penyunting();
    const bool ada = dokumenAktif && kanvas->dokumen();
    if (aksiUrungkan) {
        aksiUrungkan->setEnabled(ps.bisaUrungkan());
        aksiUrungkan->setToolTip(ps.bisaUrungkan()
                                     ? QStringLiteral("<b>Urungkan</b><br>%1 (Ctrl+Z)").arg(ps.namaUrungkan())
                                     : QStringLiteral("<b>Urungkan</b><br>Belum ada suntingan"));
        aksiUlangi->setEnabled(ps.bisaUlangi());
        aksiUlangi->setToolTip(ps.bisaUlangi()
                                   ? QStringLiteral("<b>Ulangi</b><br>%1 (Ctrl+Y)").arg(ps.namaUlangi())
                                   : QStringLiteral("<b>Ulangi</b><br>Tidak ada yang dapat diulangi"));
        aksiSimpan->setEnabled(ada);
        aksiSimpanSebagai->setEnabled(ada);
        aksiHapus->setEnabled(ada);
    }
    if (!ada) {
        setWindowTitle(QStringLiteral("TELISIK"));
        return;
    }
    const QString nama = QFileInfo(dokumenAktif->jalurBerkas).fileName();
    setWindowTitle(QStringLiteral("%1%2 — TELISIK").arg(ps.adaPerubahan() ? QStringLiteral("* ") : QString(), nama));
    if (ps.adaPerubahan()) {
        QString t = QStringLiteral("%1 entitas berubah — belum disimpan (Ctrl+S)").arg(ps.jumlahEntitasBerubah());
        if (!pesanSunting.isEmpty())
            t = pesanSunting + QStringLiteral(" · ") + t;
        labelInfo->setText(t);
    }
    pesanSunting.clear();
    tampilkanPilihan();
}

bool JendelaUtama::konfirmasiBuang()
{
    if (!dokumenAktif || !kanvas->penyunting().adaPerubahan())
        return true;
    const QString nama = QFileInfo(dokumenAktif->jalurBerkas).fileName();
    QMessageBox kotak(QMessageBox::Question, QStringLiteral("Perubahan belum disimpan"),
                      QStringLiteral("Ada %1 entitas yang berubah di %2.\nSimpan perubahan sebelum melanjutkan?")
                          .arg(kanvas->penyunting().jumlahEntitasBerubah()).arg(nama),
                      QMessageBox::NoButton, this);
    QPushButton *simpanBtn = kotak.addButton(QStringLiteral("Simpan"), QMessageBox::AcceptRole);
    QPushButton *buangBtn = kotak.addButton(QStringLiteral("Buang Perubahan"), QMessageBox::DestructiveRole);
    kotak.addButton(QStringLiteral("Batal"), QMessageBox::RejectRole);
    kotak.setDefaultButton(simpanBtn);
    kotak.exec();
    if (kotak.clickedButton() == buangBtn)
        return true;
    if (kotak.clickedButton() != simpanBtn)
        return false;
    return simpan(false, false);
}

void JendelaUtama::closeEvent(QCloseEvent *e)
{
    if (!konfirmasiBuang()) {
        e->ignore();
        return;
    }
    QMainWindow::closeEvent(e);
}

bool JendelaUtama::simpan(bool sebagai, bool muatUlang)
{
    if (!dokumenAktif || !kanvas->dokumen() || pengawas.isRunning() || !lisensi::aktif())
        return false;
    const Penyunting &ps = kanvas->penyunting();
    const QString asal = dokumenAktif->jalurBerkas;
    const bool dariDwg = dokumenAktif->jenisBerkas.startsWith(QStringLiteral("DWG"), Qt::CaseInsensitive);
    const std::vector<SuntinganEntitas> suntingan = ps.daftarSuntingan();

    if (!sebagai && !dariDwg && suntingan.empty()) {
        labelInfo->setText(QStringLiteral("Tidak ada perubahan untuk disimpan"));
        return true;
    }

    // Tujuan
    QString tujuan = asal;
    if (sebagai || dariDwg) {
        if (dariDwg) {
            const auto j = QMessageBox::information(
                this, QStringLiteral("Menyimpan dari DWG"),
                QStringLiteral("Berkas DWG asal tidak akan ditimpa.\n\n"
                               "TELISIK akan mengonversi DWG ke DXF (AutoCAD 2010) lalu menerapkan "
                               "suntingan Anda. Konversi ini dapat menghilangkan sebagian data yang "
                               "belum didukung libdxfrw (mis. objek proksi, sebagian gaya, tata letak). "
                               "Periksa hasilnya sebelum dipakai sebagai gambar kerja."),
                QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Ok);
            if (j != QMessageBox::Ok)
                return false;   // tombol standar diterjemahkan Qt bila terjemahan tersedia
        }
        const QFileInfo fi(asal);
        const QString saran = dariDwg ? fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(".dxf")
                                      : (sebagai ? fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName()
                                                       + QStringLiteral("_sunting.dxf")
                                                 : asal);
        tujuan = QFileDialog::getSaveFileName(this, QStringLiteral("Simpan Sebagai DXF"), saran,
                                              QStringLiteral("DXF (*.dxf)"));
        if (tujuan.isEmpty())
            return false;
        if (!tujuan.endsWith(QStringLiteral(".dxf"), Qt::CaseInsensitive))
            tujuan += QStringLiteral(".dxf");
        if (QFileInfo(tujuan).absoluteFilePath().compare(QFileInfo(asal).absoluteFilePath(), Qt::CaseInsensitive) == 0
            && dariDwg)
            return false;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString catatanKonversi;
    QByteArray asli;
    QString pesan;
    bool ok = true;
    if (dariDwg) {
        QTemporaryDir sementara;
        const QString jalurTmp = sementara.filePath(QStringLiteral("konversi.dxf"));
        ok = sementara.isValid() && konversiDwgKeDxf(asal, jalurTmp, &pesan);
        if (ok)
            catatanKonversi = pesan;
        if (ok) {
            QFile f(jalurTmp);
            ok = f.open(QIODevice::ReadOnly);
            if (ok)
                asli = f.readAll();
            else
                pesan = f.errorString();
        }
    } else {
        QFile f(asal);
        ok = f.open(QIODevice::ReadOnly);
        if (ok)
            asli = f.readAll();
        else
            pesan = QStringLiteral("Tidak dapat membaca %1: %2").arg(asal, f.errorString());
    }
    QByteArray keluar;
    HasilTambal hasil;
    if (ok) {
        hasil = tambalDxf(asli, suntingan, !dariDwg, &keluar);
        ok = hasil.berhasil;
        if (!ok)
            pesan = hasil.pesan;
    }
    QApplication::restoreOverrideCursor();
    if (!ok) {
        QMessageBox::warning(this, QStringLiteral("Gagal menyimpan"), pesan);
        return false;
    }
    if (!hasil.gagal.isEmpty()) {
        QStringList contoh = hasil.gagal.mid(0, 12);
        if (hasil.gagal.size() > 12)
            contoh << QStringLiteral("… dan %1 lainnya").arg(hasil.gagal.size() - 12);
        const auto j = QMessageBox::warning(
            this, QStringLiteral("Sebagian perubahan tidak tercocokkan"),
            QStringLiteral("%1 dari %2 perubahan tidak dapat dicocokkan dengan isi berkas dan TIDAK akan tersimpan:\n\n%3\n\n"
                           "Tetap simpan perubahan lainnya?")
                .arg(hasil.gagal.size()).arg(suntingan.size()).arg(contoh.join(QLatin1Char('\n'))),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (j != QMessageBox::Yes)
            return false;
    }
    const bool adaLama = QFileInfo::exists(tujuan);
    if (!tulisBerkasAman(tujuan, keluar, true, &pesan)) {
        QMessageBox::warning(this, QStringLiteral("Gagal menyimpan"), pesan);
        return false;
    }
    kanvas->penyunting().tandaiTersimpan();
    pesanSetelahMuat = QStringLiteral("Tersimpan: %1 · %2 perubahan diterapkan%3")
                           .arg(QFileInfo(tujuan).fileName())
                           .arg(hasil.diterapkan)
                           .arg(adaLama ? QStringLiteral(" · cadangan %1.bak").arg(QFileInfo(tujuan).fileName())
                                        : QString());
    if (!catatanKonversi.isEmpty()) {
        pesanSetelahMuat += QStringLiteral(" · ") + catatanKonversi;
        QMessageBox::information(this, QStringLiteral("Catatan konversi DWG"),
                                 QStringLiteral("Berkas DXF tersimpan. %1").arg(catatanKonversi));
    }
    labelInfo->setText(pesanSetelahMuat);
    perbaruiStatusSunting();
    if (muatUlang)
        bukaBerkas(tujuan);        // muat ulang agar tampilan = isi berkas; riwayat urungkan dimulai baru
    else
        pesanSetelahMuat.clear();
    return true;
}

// ---------------------------------------------------------------
// Lisensi (serial berbasis Nomor Mesin)
// ---------------------------------------------------------------

void JendelaUtama::perbaruiStatusLisensi()
{
    const bool aktif = lisensi::aktif();
    kanvas->aturIzinSunting(aktif);
    if (tombolLisensi) {
        tombolLisensi->setText(aktif ? QStringLiteral("Berlisensi") : QStringLiteral("Versi Gratis — Aktivasi"));
        tombolLisensi->setToolTip(aktif ? QStringLiteral("TELISIK berlisensi untuk komputer ini")
                                        : QStringLiteral("Versi gratis: buka & ukur. Klik untuk memasukkan serial "
                                                         "agar dapat menyunting, menyimpan DXF, dan memakai MCP."));
    }
}

bool JendelaUtama::perluLisensi(const QString &fitur)
{
    if (lisensi::aktif())
        return true;
    QMessageBox kotak(QMessageBox::Information, QStringLiteral("Fitur berlisensi"), lisensi::pesanTerkunci(fitur),
                      QMessageBox::NoButton, this);
    QPushButton *tAktivasi = kotak.addButton(QStringLiteral("Aktivasi…"), QMessageBox::AcceptRole);
    kotak.addButton(QStringLiteral("Tutup"), QMessageBox::RejectRole);
    kotak.exec();
    if (kotak.clickedButton() == tAktivasi)
        tampilkanAktivasi();
    return lisensi::aktif();
}

void JendelaUtama::tampilkanAktivasi()
{
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Aktivasi TELISIK"));
    dlg.setMinimumWidth(560);
    auto *lay = new QVBoxLayout(&dlg);

    auto *status = new QLabel;
    status->setWordWrap(true);
    lay->addWidget(status);

    lay->addWidget(new QLabel(QStringLiteral("<b>1. Nomor Mesin komputer ini</b>")));
    auto *baris = new QHBoxLayout;
    auto *isianNomor = new QLineEdit(lisensi::nomorMesin());
    isianNomor->setReadOnly(true);
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSizeF(mono.pointSizeF() + 2);
    isianNomor->setFont(mono);
    auto *tSalin = new QPushButton(QStringLiteral("Salin"));
    baris->addWidget(isianNomor, 1);
    baris->addWidget(tSalin);
    lay->addLayout(baris);
    auto *petunjuk = new QLabel(QStringLiteral(
        "Setelah pembayaran, kirimkan Nomor Mesin di atas kepada penjual. Penjual membalas dengan serial "
        "khusus untuk komputer ini. Serial berlaku seumur hidup di komputer ini, tetapi perlu diterbitkan "
        "ulang bila Windows diinstal ulang atau pindah komputer."));
    petunjuk->setWordWrap(true);
    lay->addWidget(petunjuk);

    lay->addSpacing(8);
    lay->addWidget(new QLabel(QStringLiteral("<b>2. Tempel serial yang Anda terima</b>")));
    auto *isianSerial = new QPlainTextEdit;
    isianSerial->setFont(mono);
    isianSerial->setPlaceholderText(QStringLiteral("T1-XXXXXXXX-XXXXXXXX-…"));
    isianSerial->setFixedHeight(90);
    isianSerial->setPlainText(lisensi::serialTersimpan());
    lay->addWidget(isianSerial);

    auto *tombol = new QHBoxLayout;
    auto *tAktifkan = new QPushButton(QStringLiteral("Aktifkan"));
    tAktifkan->setDefault(true);
    auto *tTutup = new QPushButton(QStringLiteral("Tutup"));
    tombol->addStretch(1);
    tombol->addWidget(tAktifkan);
    tombol->addWidget(tTutup);
    lay->addLayout(tombol);

    auto segarkan = [status] {
        if (lisensi::aktif())
            status->setText(QStringLiteral("<span style='color:#0F766E'><b>✔ TELISIK berlisensi untuk komputer ini.</b></span>"));
        else if (lisensi::kunciSementara())
            status->setText(QStringLiteral("<span style='color:#B45309'><b>Versi pengembangan:</b> kunci serial belum dibuat "
                                           "(jalankan telisik-kunci buat-pasangan).</span>"));
        else
            status->setText(QStringLiteral("<b>Versi gratis</b> — membuka dan mengukur gambar. Serial membuka "
                                           "penyuntingan, Simpan ke DXF, dan MCP untuk Claude."));
    };
    segarkan();

    connect(tSalin, &QPushButton::clicked, &dlg, [isianNomor, tSalin] {
        QApplication::clipboard()->setText(isianNomor->text());
        tSalin->setText(QStringLiteral("Tersalin ✔"));
    });
    connect(tTutup, &QPushButton::clicked, &dlg, &QDialog::reject);
    connect(tAktifkan, &QPushButton::clicked, &dlg, [this, &dlg, isianSerial, segarkan] {
        const QString serial = isianSerial->toPlainText().trimmed();
        if (serial.isEmpty())
            return;
        if (!lisensi::simpanSerial(serial)) {
            QMessageBox::warning(&dlg, QStringLiteral("Serial tidak cocok"),
                                 QStringLiteral("Serial ini tidak cocok dengan Nomor Mesin komputer ini.\n\n"
                                                "Pastikan seluruh serial tersalin utuh (diawali T1-) dan serial "
                                                "diterbitkan untuk Nomor Mesin %1.").arg(lisensi::nomorMesin()));
            return;
        }
        segarkan();
        perbaruiStatusLisensi();
        perbaruiStatusSunting();
        QMessageBox::information(&dlg, QStringLiteral("Aktivasi berhasil"),
                                 QStringLiteral("Terima kasih. TELISIK kini berlisensi: penyuntingan, Simpan ke DXF, "
                                                "dan MCP untuk Claude sudah terbuka."));
        dlg.accept();
    });
    dlg.exec();
}

// ---------------------------------------------------------------
// Lapisan aktif dan cetak
// ---------------------------------------------------------------

void JendelaUtama::pilihLapisanAktif()
{
    if (!dokumenAktif) {
        labelInfo->setText(QStringLiteral("Buka gambar dulu."));
        return;
    }
    QMenu menu(this);
    const std::string kini = hurufBesar(kanvas->lapisanAktif());
    for (const auto &[kunci, l] : dokumenAktif->lapisan) {
        QAction *a = menu.addAction(QString::fromStdString(l.nama));
        a->setCheckable(true);
        a->setChecked(kunci == kini);
        const std::string nama = l.nama;
        connect(a, &QAction::triggered, this, [this, nama] {
            kanvas->aturLapisanAktif(nama);
            aksiLapisanAktif->setToolTip(QStringLiteral("<b>Lapisan Aktif</b><br>Objek baru masuk ke lapisan: %1")
                                             .arg(QString::fromStdString(nama)));
            labelInfo->setText(QStringLiteral("Lapisan aktif: %1").arg(QString::fromStdString(nama)));
        });
    }
    if (menu.isEmpty())
        menu.addAction(QStringLiteral("0"))->setEnabled(false);
    menu.exec(QCursor::pos());
}

void JendelaUtama::bukaCetak()
{
    if (!dokumenAktif || !kanvas->adaGambar()) {
        labelInfo->setText(QStringLiteral("Buka gambar dulu sebelum mencetak."));
        return;
    }
    if (!perluLisensi(QStringLiteral("Cetak / PDF")))
        return;
    if (!dialogCetak) {
        dialogCetak = new DialogCetak(kanvas, this);
        dialogCetak->setProperty("berkas", dokumenAktif->jalurBerkas);
    }
    dialogCetak->aturBerkas(dokumenAktif->jalurBerkas);
    const int hasil = dialogCetak->exec();
    if (hasil == DialogCetak::PilihJendela) {
        menungguAreaCetak = true;
        kanvas->mulaiPilihArea();
        return;
    }
    if (hasil == QDialog::Accepted)
        labelInfo->setText(dialogCetak->property("hasil").toString());
}
