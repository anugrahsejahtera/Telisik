#pragma once
// Pembangun entitas buatan TELISIK (Fase E2) dan transformasi bentuk entitas
// (Fase E3: putar, skala, cermin). Semua koordinat dalam koordinat dunia.
#include "dokumen.h"

#include <QPointF>
#include <QString>
#include <QTransform>

#include <string>
#include <vector>

// --- Entitas baru ---------------------------------------------------
Primitif buatGaris(const QPointF &a, const QPointF &b, const std::string &lapisan);
Primitif buatPolyline(const std::vector<QPointF> &titik, const std::vector<double> &tonjolan, bool tertutup,
                      const std::string &lapisan);
Primitif buatLingkaran(const QPointF &pusat, double jari, const std::string &lapisan);
// Busur berlawanan arah jarum jam dari sudutAwal (radian) sejauh sapuan (radian, > 0)
Primitif buatBusur(const QPointF &pusat, double jari, double sudutAwal, double sapuan, const std::string &lapisan);
// Busur melalui tiga titik (awal, tengah, akhir). Mengembalikan false bila segaris.
bool busurTigaTitik(const QPointF &a, const QPointF &b, const QPointF &c, QPointF *pusat, double *jari,
                    double *sudutAwal, double *sapuan);
// Teks satu baris rata kiri garis dasar; sudut dalam derajat
Primitif buatTeks(const QPointF &titik, const QString &isi, double tinggi, double sudutDerajat,
                  const std::string &lapisan);

// --- Busur & lingkaran ---------------------------------------------
// Sudut awal busur di koordinat dunia (memperhitungkan ekstrusi terbalik)
double sudutAwalBusur(const Primitif &p);
// Membangun ulang jalur, ukuran, dan titik tangkap CIRCLE/ARC dari pusat, jari, sudut awal, sapuan
void bangunUlangBusur(Primitif &p, double sudutAwal);

// --- Transformasi bentuk -------------------------------------------
struct UraianTransformasi {
    double skala = 1.0;        // faktor skala seragam
    bool cermin = false;       // memuat pencerminan
    double sudut = 0.0;        // radian: arah sumbu X setelah transformasi
    bool geserSaja = false;    // hanya translasi
    QPointF geser;
    bool seragam = true;       // skala seragam dan sudut siku tetap (similaritas)
};
UraianTransformasi uraikanTransformasi(const QTransform &t);

// Jenis entitas yang dapat diputar/diskala/dicerminkan di memori dan berkas
bool jenisDapatDiubahBentuk(const Primitif &p);
// Jenis yang ditulis ulang dari memori bila disalin (entitas baru penuh)
bool jenisDitulisDariMemori(const Primitif &p);

// Menerapkan transformasi similaritas ke primitif di memori dan menandai
// data yang perlu ditulis. Mengembalikan false bila jenis tidak didukung.
bool terapkanBentuk(Primitif &p, const QTransform &t);
