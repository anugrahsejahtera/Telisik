#pragma once
#include "dokumen.h"
#include "kanvas.h"
#include "penyusun_adegan.h"

#include <QFutureWatcher>
#include <QMainWindow>

class QAction;
class QCloseEvent;
class QActionGroup;
class QDockWidget;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QProgressBar;
class QTabWidget;
class QTextBrowser;
class QTableWidget;
class QTreeWidget;
class QTreeWidgetItem;

// Hasil kerja utas latar: dokumen terbaca dan adegan tersusun
struct HasilBuka {
    HasilMuat muat;
    HasilSusun susun;
    qint64 milidetik = 0;
};

class JendelaUtama : public QMainWindow {
    Q_OBJECT
public:
    explicit JendelaUtama(QWidget *induk = nullptr);

    void bukaBerkas(const QString &jalur);

private slots:
    void pilihBerkas();
    void selesaiMembuka();
    void perbaruiKoordinat(double x, double y);
    void tampilkanTentang();
    void tampilkanPintasan();
    void tampilkanPilihan();
    void tampilkanMenuKonteks(const QPoint &posGlobal, long objekDiKlik);
    void sinkronLapisan();
    void catatHasilUkur(const QString &alat, const QString &nilai);
    void cariTeks();
    void ekstrakTeks();
    void simpanTampilanPng();
    void perbaruiStatusSunting();
    void tampilkanAktivasi();
    void bukaCetak();
    void pilihLapisanAktif();

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    void bangunAntarmuka();
    void bangunPita();
    void bangunPanel();
    void isiPanelLapisan(const std::map<std::string, long> &objekPerLapisan);
    void perbaruiBerkasTerakhir(const QString &jalurBaru = QString());
    void aturSibuk(bool sibuk, const QString &pesan = QString());
    void terapkanTangkap();
    void tampilkanRingkasanPilihan();
    void perbaruiInstruktur();
    bool simpan(bool sebagai, bool muatUlang = true);
    bool konfirmasiBuang();
    bool perluLisensi(const QString &fitur);   // true bila berlisensi (menawarkan aktivasi bila belum)
    void perbaruiStatusLisensi();

    QAction *buatAksi(const QString &kodeIkon, const QString &teks, const QString &tip);
    QAction *buatAksiSegera(const QString &kodeIkon, const QString &teks, const QString &fase);
    QAction *buatAksiAlat(const QString &kodeIkon, const QString &teks, const QString &tip, Alat alat);

    Kanvas *kanvas = nullptr;
    QTabWidget *pita = nullptr;
    QLabel *labelKotakUkur = nullptr;
    QLabel *nilaiKotakUkur = nullptr;
    QString petunjukKini;
    QLabel *labelKoordinat = nullptr;
    QLabel *labelSatuan = nullptr;
    QLabel *labelInfo = nullptr;
    class QToolButton *tombolLisensi = nullptr;
    class DialogCetak *dialogCetak = nullptr;
    bool menungguAreaCetak = false;
    QAction *aksiLapisanAktif = nullptr;
    QProgressBar *indikator = nullptr;
    QMenu *menuTerakhir = nullptr;

    QActionGroup *grupAlat = nullptr;
    QAction *aksiTangkap = nullptr;
    QAction *aksiTangkapUjung = nullptr;
    QAction *aksiTangkapTengah = nullptr;
    QAction *aksiTangkapPusat = nullptr;
    QAction *aksiTangkapSisip = nullptr;
    QAction *aksiTangkapTerdekat = nullptr;
    QAction *aksiDimensi = nullptr;
    QAction *aksiSimpan = nullptr;
    QAction *aksiSimpanSebagai = nullptr;
    QAction *aksiUrungkan = nullptr;
    QAction *aksiUlangi = nullptr;
    QAction *aksiHapus = nullptr;
    QString pesanSetelahMuat;
    QString pesanSunting;

    // Panel
    QDockWidget *dokInstruktur = nullptr;
    QTextBrowser *instruktur = nullptr;
    QDockWidget *dokProperti = nullptr;
    QDockWidget *dokLapisan = nullptr;
    QDockWidget *dokCari = nullptr;
    QDockWidget *dokHasil = nullptr;
    QTreeWidget *pohonProperti = nullptr;
    QTreeWidget *pohonLapisan = nullptr;
    QLineEdit *isianCari = nullptr;
    QLabel *labelCari = nullptr;
    QListWidget *daftarCari = nullptr;
    QTableWidget *tabelHasil = nullptr;
    bool sedangIsiLapisan = false;

    QFutureWatcher<HasilBuka> pengawas;
    std::shared_ptr<Dokumen> dokumenAktif;
    QString jalurSedangDibuka;
};
