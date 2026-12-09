#pragma once
// Indeks ruang (kisi seragam) atas objek ruang model, untuk memilih objek
// dan menangkap titik (object snap) di bawah kursor.
#include "penyusun_adegan.h"

#include <QPointF>
#include <QRectF>

#include <cstdint>
#include <functional>
#include <vector>

struct TitikTangkap {
    enum class Jenis { Tidak, Ujung, Tengah, Pusat, Sisip, Terdekat };
    Jenis jenis = Jenis::Tidak;
    QPointF titik;
    long objek = -1;
    bool ada() const { return jenis != Jenis::Tidak; }
};

struct ModeTangkap {
    bool aktif = true;
    bool ujung = true;
    bool tengah = true;
    bool pusat = true;
    bool sisip = true;
    bool terdekat = true;     // "Pada Garis"
};

class IndeksObjek {
public:
    using Saring = std::function<bool(const ObjekDatar &)>;

    void bangun(const std::vector<ObjekDatar> *objek, const QRectF &batas);
    void kosongkan();
    void tambah(long i);           // objek baru (hasil penyuntingan) dimasukkan ke kisi

    // Objek terdekat dari titik p dalam toleransi (satuan gambar); -1 bila tidak ada.
    long pilih(const QPointF &p, double toleransi, const Saring &terlihat) const;

    // Titik tangkap terbaik di sekitar p.
    TitikTangkap tangkap(const QPointF &p, double toleransi, const ModeTangkap &mode,
                         const Saring &terlihat) const;

    // Objek di dalam kotak: penuh = seluruh objek di dalam kotak (seret kiri→kanan);
    // selain itu objek yang tersentuh kotak (seret kanan→kiri).
    void dalamKotak(const QRectF &kotak, bool penuh, const Saring &terlihat,
                    std::vector<long> &keluar) const;

    // Bentuk tertutup terkecil yang memuat titik p; -1 bila tidak ada.
    long bidangTertutupDi(const QPointF &p, const Saring &terlihat) const;

    // Jarak titik ke objek; titik terdekat pada objek bila diminta.
    static double jarakKe(const ObjekDatar &o, const QPointF &p, QPointF *terdekat = nullptr);

private:
    void calon(const QRectF &r, std::vector<long> &keluar) const;
    int sel(double v, double awal, double ukuran) const;

    const std::vector<ObjekDatar> *daftar = nullptr;
    QRectF batasKisi;
    int n = 0;
    double lebarSel = 1.0, tinggiSel = 1.0;
    std::vector<std::vector<long>> kisi;
    std::vector<long> besar;                 // objek yang terlalu lebar untuk kisi
    mutable std::vector<std::uint32_t> cap;  // penanda kunjungan (hindari duplikat)
    mutable std::uint32_t putaran = 0;
};
