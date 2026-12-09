#pragma once
// Pengurai DXF ASCII buatan TELISIK. Tidak memakai pustaka pihak ketiga:
// berkas dipecah menjadi pasangan kode-nilai, lalu dikelompokkan per entitas
// dan diserahkan ke penerima (PembacaDxf) untuk diterjemahkan.
#include <QByteArray>
#include <QPointF>
#include <QString>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// Satu entitas (atau rekaman tabel/blok/variabel header) apa adanya
struct EntitasDxf {
    std::string jenis;                             // LINE, LWPOLYLINE, ... (huruf besar)
    std::vector<std::pair<int, std::string>> kode; // pasangan berurutan, teks sudah UTF-8
    std::vector<EntitasDxf> anak;                  // VERTEX milik POLYLINE, ATTRIB milik INSERT

    // Nilai ke-`ke` (mulai 0) dari suatu kode; nullptr bila tidak ada
    const std::string *cari(int k, int ke = 0) const;
    bool ada(int k) const { return cari(k) != nullptr; }
    std::string s(int k) const;
    double d(int k, double bawaan = 0.0, int ke = 0) const;
    int i(int k, int bawaan = 0) const;
    QPointF titik(int kx, int ke = 0) const { return {d(kx, 0.0, ke), d(kx + 10, 0.0, ke)}; }
    std::uint32_t handle() const;                  // kode 5 (heksadesimal), 0 bila tidak ada
    bool ruangKertas() const { return i(67) == 1; }
    bool ocsCermin() const { return d(230, 1.0) < 0; } // ekstrusi (0,0,-1)
};

double angkaDxf(const std::string &s);
int bulatDxf(const std::string &s);

class PenerimaDxf {
public:
    virtual ~PenerimaDxf() = default;
    virtual void variabel(const std::string &, const EntitasDxf &) {} // HEADER ($INSUNITS, ...)
    virtual void lapisan(const EntitasDxf &) {}                      // TABLES/LAYER
    virtual void awalBlok(const EntitasDxf &) {}                     // BLOCKS/BLOCK
    virtual void akhirBlok() {}
    virtual void entitas(const EntitasDxf &) {}                      // BLOCKS dan ENTITIES
};

// true bila isi diawali penanda DXF biner
bool dxfBiner(const QByteArray &isi);

// Mengurai DXF ASCII. false bila bukan DXF atau rusak sebelum ada isi terbaca.
bool bacaDxf(const QByteArray &isi, PenerimaDxf &penerima, QString *pesan);
