#pragma once
// Dialog cetak TELISIK: ke printer atau PDF, dengan pilihan kertas, area,
// skala tetap, hitam-putih, tebal garis, dan etiket umum.
#include <QDialog>
#include <QRectF>

class Kanvas;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPainter;
class QPrinter;
class QRadioButton;

class DialogCetak : public QDialog {
    Q_OBJECT
public:
    enum { PilihJendela = 2 };   // kode hasil exec(): pengguna ingin menarik area di kanvas

    DialogCetak(Kanvas *kanvas, QWidget *induk = nullptr);

    void aturBerkas(const QString &jalurBerkas);
    void aturAreaJendela(const QRectF &area);   // area hasil tarikan kanvas (kosong = batal)

    // Menggambar satu halaman ke printer yang sudah diatur kertasnya
    void gambarHalaman(QPrinter *printer);

private slots:
    void cetak();
    void pratinjau();
    void perbaruiRingkasan();

private:
    void aturKertas(QPrinter *printer) const;
    QRectF areaTerpilih() const;
    double mmPerSatuan() const;        // milimeter nyata per satuan gambar
    double skalaKertas(const QRectF &areaGambar, const QSizeF &ruangMm) const;   // mm kertas per satuan gambar
    void gambarEtiket(QPainter &p, const QRectF &kotakMm, double dpm, double skala) const;
    void simpanPilihan() const;

    Kanvas *kanvas;
    QString jalurBerkas;
    QRectF areaJendela;

    QComboBox *pilihPrinter = nullptr;
    QComboBox *pilihKertas = nullptr;
    QComboBox *pilihOrientasi = nullptr;
    QRadioButton *areaSemua = nullptr;
    QRadioButton *areaLayar = nullptr;
    QRadioButton *areaKotak = nullptr;
    QLabel *labelKotak = nullptr;
    QComboBox *pilihSkala = nullptr;
    QComboBox *pilihSatuan = nullptr;
    QCheckBox *hitamPutih = nullptr;
    QDoubleSpinBox *tebalGaris = nullptr;
    QCheckBox *pakaiEtiket = nullptr;
    QLineEdit *isiJudul = nullptr;
    QLineEdit *isiDigambar = nullptr;
    QLineEdit *isiDiperiksa = nullptr;
    QLineEdit *isiLembar = nullptr;
    QLabel *ringkasan = nullptr;
};
