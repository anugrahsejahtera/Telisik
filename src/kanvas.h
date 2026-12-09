#pragma once
#include "dokumen.h"
#include "indeks_objek.h"
#include "penyusun_adegan.h"
#include "penyunting.h"

#include <QGraphicsView>

#include <map>
#include <set>
#include <string>
#include <vector>

class QGraphicsScene;

// Alat interaktif pada kanvas (cara kerja ala SketchUp)
enum class Alat {
    Pilih,          // Spasi
    Geser,          // H — seret untuk menggeser tampilan
    Zoom,           // Z — seret naik/turun untuk zoom
    Meteran,        // T — jarak, ΔX, ΔY, dan sudut antara dua titik
    Luas,           // klik titik-titik bidang, atau klik sekali di dalam bidang tertutup
    Koordinat,
    JariJari,
    Diameter,
    Sudut,          // titik puncak lalu dua lengan
    PanjangBusur,   // panjang busur / objek yang diklik
    // Fase E2: alat gambar
    Garis,          // L — garis berantai
    Polyline,       // P
    Persegi,        // R
    Lingkaran,      // C
    Busur,          // A — tiga titik
    Teks,           // X
    // Fase E3: alat ubah (bekerja pada objek terpilih)
    Pindah,         // M
    Salin,          // Ctrl+M / O
    Putar,          // Q
    Skala,          // S
    Cermin,         // I
};

// Satu kelompok jalur yang tampil, untuk dicetak
struct ItemCetak {
    QPainterPath jalur;     // koordinat dunia
    QColor warna;           // warna asli gambar
    bool isian = false;
    bool latar = false;
};

// Kanvas gambar berbasis QGraphicsView. Sumbu Y dibalik agar mengikuti
// konvensi CAD (Y ke atas).
class Kanvas : public QGraphicsView {
    Q_OBJECT
public:
    explicit Kanvas(QWidget *induk = nullptr);

    void tampilkan(HasilSusun &&susun, Dokumen &dok);
    void kosongkan();
    void tampilkanSemua();
    void perbesar(double faktor);
    void zoomKePilihan();

    bool adaGambar() const { return punyaGambar; }

    // Latar gelap (hitam) seperti AutoCAD, atau latar terang (gading)
    void aturLatarGelap(bool gelap);
    bool latarGelap() const { return gelap; }

    // Alat dan tangkap titik
    void aturAlat(Alat alat);
    Alat alatAktif() const { return alat; }
    ModeTangkap modeTangkap() const { return mode; }
    void aturModeTangkap(const ModeTangkap &m);

    // Tampil/sembunyi lapisan (kunci huruf besar) dan dimensi
    void aturLapisanTampil(const std::string &kunci, bool tampil);
    bool lapisanTampil(const std::string &kunci) const { return !lapisanMati.count(kunci); }
    void isolasiLapisan(const std::string &kunci);
    void tampilkanSemuaLapisan();
    void aturDimensiTampil(bool tampil);
    bool dimensiTampil() const { return tampilDimensi; }

    // Objek berkoordinat dunia dan pilihan (pilihan = entitas tingkat atas)
    const std::vector<ObjekDatar> &objek() const { return daftarObjek; }
    const std::vector<long> &pilihan() const { return daftarPilihan; }
    std::vector<long> objekDariPilihan() const;    // objek (terurai) milik entitas terpilih
    const std::vector<long> &objekEntitas(long e) const;
    void pilihObjek(long indeksObjek, bool fokuskan); // memilih entitas pemilik objek
    void aturPilihan(const std::vector<long> &entitasBaru);
    void pilihSemua();
    void pilihSemuaDiLapisan(const std::string &kunci);
    void lepasPilihan();

    // Penyuntingan (Fase E1)
    Penyunting &penyunting() { return sunting; }
    const Penyunting &penyunting() const { return sunting; }
    const Dokumen *dokumen() const { return dok; }
    void hapusPilihan();
    void urungkan();
    void aturIzinSunting(bool izin);           // false = versi gratis (lihat & ukur saja)
    bool izinSunting() const { return bolehSunting; }
    void ulangi();

    // Fase E2/E3: lapisan untuk objek baru
    void aturLapisanAktif(const std::string &nama);
    const std::string &lapisanAktif() const { return lapisanAktifNama; }

    // Cetak: isi tampil, batas gambar, area layar, dan pemilihan area jendela
    std::vector<ItemCetak> itemUntukCetak() const;
    QRectF batasGambar() const { return batasUtama; }
    QRectF areaTampilan() const;
    void mulaiPilihArea();
    int kodeSatuanGambar() const { return kodeSatuan; }

    // Satuan gambar dan format angka hasil ukur
    void aturSatuan(int kodeInsunits);
    QString formatPanjang(double v) const;
    QString formatLuas(double v) const;
    QString formatAngka(double v, int desimal = 2) const;

signals:
    void koordinatBerubah(double x, double y);
    void berkasDijatuhkan(const QString &jalur);
    void pilihanBerubah();
    void hasilUkur(const QString &alat, const QString &nilai);
    void petunjukBerubah(const QString &petunjuk);
    void alatBerubah(Alat alat);
    void kotakUkurBerubah(const QString &label, const QString &nilai);
    void lapisanBerubah();
    void mintaMenuKonteks(const QPoint &posGlobal, long objekDiKlik);
    void dokumenBerubah();                      // ada suntingan baru / diurungkan
    void pesanStatus(const QString &pesan);
    void areaDipilih(const QRectF &area);       // kosong bila dibatalkan

protected:
    void wheelEvent(QWheelEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    void drawForeground(QPainter *painter, const QRectF &rect) override;

private:
    enum class Sumbu { Tidak, X, Y };

    struct Grip {
        enum class Jenis { Simpul, Jari, Pindah };
        Jenis jenis = Jenis::Pindah;
        QPointF titik;
        long entitas = -1;
        int indeks = -1;
    };
    std::vector<Grip> daftarGrip() const;
    int gripDi(const QPoint &posLayar) const;
    void gambarGrip(QPainter *p) const;
    void gambarPratinjauSeret(QPainter *p) const;
    void selesaikanSeretGrip();
    void segarkanEntitas(const std::vector<long> &indeksBerubah);
    class QGraphicsPathItem *buatItemEmber(const Ember &e);
    bool acuanSumbu(QPointF &acuan) const;
    void batalSeretGrip();
    // Fase E2/E3
    bool alatGambar() const;
    bool alatUbah() const;
    void klikSunting(const QPointF &titik, const QPoint &posLayar);
    void selesaikanPolyline(bool tutup);
    bool terapkanKetikan();
    void gambarSketsa(QPainter *p) const;
    QTransform transformasiUbah(const QPointF &kursor) const;
    void terimaPerubahan(const std::vector<long> &berubah);
    void tambahObjek(std::vector<Primitif> baru, const QString &nama);
    QString ketikan;                       // angka yang diketik (panjang/jarak/sudut/faktor)
    std::string lapisanAktifNama = "0";
    double tinggiTeksTerakhir = 0.0;
    bool modePilihArea = false;
    bool seretArea = false;
    QPoint awalArea;
    QPoint posArea;
    bool sedangSeretGrip = false;
    bool bolehSunting = false;
    bool gripMengambang = false;      // klik-lepas pada grip: klik berikutnya = tujuan
    bool gripBergerak = false;
    int gripSorot = -1;
    Grip gripAktif;
    QPointF posGripAwal;

    void geserSebanyak(const QPoint &delta);
    void warnaiItem(class QGraphicsPathItem *item) const;
    void perbaruiTampilItem();
    void bersihkanPilihanTersembunyi();
    bool objekTerlihat(const ObjekDatar &o) const;
    double toleransiDunia() const;
    QPointF titikTertangkap(const QPoint &posLayar);
    bool alatBerbasisTitik() const;
    void klikUkur(const QPointF &titik, const QPoint &posLayar);
    void selesaikanLuas();
    void mulaiUlangUkur();
    void perbaruiPetunjuk();
    void perbaruiKotakUkur();
    QString namaAlat() const;
    QString teksMeteran(const QPointF &a, const QPointF &b) const;
    void kirimHasil();
    void gambarUkuran(QPainter *p) const;
    void gambarLabel(QPainter *p, const QPointF &piksel, const QString &teks) const;
    void gambarPenanda(QPainter *p) const;
    void gambarPilihan(QPainter *p) const;
    QPointF kePiksel(const QPointF &dunia) const;
    QColor warnaUkur() const;
    void kursorAlat();

    QGraphicsScene *adegan;
    QRectF batasUtama;
    bool punyaGambar = false;
    bool gelap = false;

    // Navigasi
    bool sedangMenggeser = false;      // tombol tengah atau alat Geser
    bool sedangZoomSeret = false;      // alat Zoom
    QPoint posisiTerakhir;
    QPoint awalZoom;

    // Seret kotak pilihan
    bool tombolKiriDitekan = false;
    bool sedangSeretKotak = false;
    QPoint awalSeret;
    QPoint posSeret;

    // Data objek untuk pilih/tangkap/ukur
    std::vector<ObjekDatar> daftarObjek;
    IndeksObjek indeks;
    std::set<std::string> lapisanMati;
    std::set<std::string> semuaLapisan;
    bool tampilDimensi = true;
    std::vector<long> daftarPilihan;          // entitas terpilih
    std::vector<char> tandaPilihan;           // per entitas
    std::vector<std::vector<long>> objekPerEntitas;
    std::map<KunciEmber, long> indeksEmber;
    std::vector<std::vector<long>> anggotaEmber;
    std::vector<class QGraphicsPathItem *> itemEmber;
    std::vector<long> emberObjek;
    Dokumen *dok = nullptr;
    Penyunting sunting;

    // Keadaan alat ukur
    Alat alat = Alat::Pilih;
    ModeTangkap mode;
    std::vector<QPointF> titikUkur;
    long objekUkur = -1;
    bool ukurSelesai = false;
    QString labelHasil;            // teks hasil di kanvas setelah selesai
    QPointF posKursor;             // dunia (sudah tertangkap / terkunci sumbu)
    bool kursorDiKanvas = false;
    TitikTangkap tangkapKini;
    Sumbu sumbuKini = Sumbu::Tidak;

    int kodeSatuan = 0;
};
