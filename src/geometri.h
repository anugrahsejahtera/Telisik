#pragma once
// Fungsi geometri bersama: busur, polyline bertonjolan (bulge), titik tangkap.
#include "dokumen.h"

#include <QPainterPath>
#include <QPointF>

#include <vector>

constexpr double GEO_PI = 3.14159265358979323846;

int jumlahSegmenBusur(double sapuan);

// Busur berpusat c, jari-jari r, dari sudut a0 menyapu sebesar sapuan (radian, CCW positif)
void tambahBusur(QPainterPath &jalur, const QPointF &c, double r, double a0,
                 double sapuan, bool mulaiBaru);

// Segmen polyline dengan tonjolan (bulge) dari p1 ke p2
void tambahSegmenTonjolan(QPainterPath &jalur, const QPointF &p1,
                          const QPointF &p2, double tonjolan);

// Luas (rumus Green) dan keliling polyline bertonjolan secara tepat.
void ukurPolyline(const std::vector<QPointF> &titik, const std::vector<double> &tonjolan,
                  bool tertutup, double *luas, double *panjang);

// Simpul polyline sebagai titik ujung; tengah segmen sebagai titik tengah
void tangkapPolyline(Primitif &p, const std::vector<QPointF> &titik,
                     const std::vector<double> &tonjolan, bool tertutup);

// Membangun ulang jalur, ukuran, dan titik tangkap LINE/LWPOLYLINE dari simpulnya
void bangunUlangPolyline(Primitif &p);
