#pragma once
// Penerima pengurai DXF: menerjemahkan entitas DXF menjadi primitif TELISIK
// di dalam Dokumen. DWG lebih dulu diubah ke DXF oleh telisik-dwg.exe.
#include "dokumen.h"
#include "dxf_baca.h"

class PembacaDxf : public PenerimaDxf {
public:
    explicit PembacaDxf(Dokumen &dokumen);

    void variabel(const std::string &nama, const EntitasDxf &nilai) override;
    void lapisan(const EntitasDxf &e) override;
    void awalBlok(const EntitasDxf &e) override;
    void akhirBlok() override;
    void entitas(const EntitasDxf &e) override;

private:
    void garis(const EntitasDxf &e);
    void busur(const EntitasDxf &e);
    void lingkaran(const EntitasDxf &e);
    void elips(const EntitasDxf &e);
    void lwPolyline(const EntitasDxf &e);
    void polyline(const EntitasDxf &e);
    void spline(const EntitasDxf &e);
    void sisipan(const EntitasDxf &e);
    void isianSegiEmpat(const EntitasDxf &e, const char *jenis);
    void muka3d(const EntitasDxf &e);
    void teks(const EntitasDxf &e);
    void mteks(const EntitasDxf &e);
    void dimensi(const EntitasDxf &e);
    void leader(const EntitasDxf &e);
    void mline(const EntitasDxf &e);
    void arsir(const EntitasDxf &e);

    void simpan(Primitif &&p, const EntitasDxf &e, const char *jenis);
    void tambahTeks(const EntitasDxf &t, bool atribut, const char *jenis);
    void lewati(const char *jenis);

    Dokumen &dok;
    Blok *blokAktif = nullptr;
    long urutanEntitas = 0;          // penghitung entitas tingkat atas (ENTITIES)
    long indeksSisipanTerakhir = -1; // INSERT ruang model terakhir (pemilik ATTRIB)
};

// Jalur glif satu baris teks pada titik (0,0) garis dasar, sumbu Y ke atas,
// tinggi huruf kapital = tinggi (dipakai juga untuk teks buatan TELISIK).
QPainterPath jalurTeksSatuBaris(const QString &teks, double tinggi, double faktorLebar, double *lebarKeluar);
