#pragma once
// Meratakan dokumen (termasuk blok bersarang) menjadi kumpulan jalur
// siap tampil, dikelompokkan per lapisan, warna, jenis, dan petak ruang.
#include "dokumen.h"

#include <QColor>
#include <QPainterPath>
#include <QRectF>
#include <QString>

#include <map>
#include <tuple>
#include <string>
#include <vector>

struct Ember {
    QString lapisan;        // nama lapisan efektif (untuk atur tampil di Fase 3)
    QColor warna;           // warna asli gambar (belum disesuaikan latar)
    bool isian = false;     // true: diisi penuh; false: garis
    bool tersembunyi = false; // lapisan padam/beku
    bool latar = false;     // digambar di belakang garis (isian arsir)
    bool dimensi = false;   // bagian dari tampilan DIMENSION
    QPainterPath jalur;
};

// Satu objek ruang model yang sudah ditempatkan pada koordinat dunia
// (blok diuraikan), lengkap dengan data untuk pencarian dan pengukuran.
struct ObjekDatar {
    std::string lapisan;        // lapisan efektif
    const char *jenis = "";     // jenis entitas asal
    QRgb warna = 0;
    bool isian = false;
    bool latar = false;
    QPainterPath jalur;         // koordinat dunia
    QString teks;               // isi teks bila objek teks
    QPointF titikTeks;
    bool tertutup = false;
    double luas = -1.0;         // satuan gambar² (koordinat dunia)
    double panjang = -1.0;      // keliling atau panjang (satuan gambar)

    QRectF batas;               // kotak batas jalur (koordinat dunia)
    bool dimensi = false;       // bagian dari tampilan DIMENSION
    const std::string *blokInduk = nullptr; // blok tingkat atas asal objek (bila ada)
    std::vector<QPointF> titikUjung;
    std::vector<QPointF> titikTengah;
    bool punyaPusat = false;
    QPointF pusat;
    double jari = -1.0;         // -1 bila tidak ada / skala tidak seragam
    double sapuan = 0.0;        // radian
    long entitas = -1;          // indeks entitas tingkat atas di Dokumen::ruangModel
    bool dihapus = false;       // sudah diganti/dihapus oleh penyuntingan
};

// Kunci pengelompokan ember: lapisan, warna, jenis, dan petak ruang
struct KunciEmber {
    std::string lapisan;
    QRgb warna = 0;
    bool isian = false, latar = false, dimensi = false;
    int px = 0, py = 0;
    bool operator<(const KunciEmber &o) const
    {
        return std::tie(lapisan, warna, isian, latar, dimensi, px, py)
               < std::tie(o.lapisan, o.warna, o.isian, o.latar, o.dimensi, o.px, o.py);
    }
};

struct HasilSusun {
    std::vector<Ember> ember;
    std::vector<ObjekDatar> objek; // objek berkoordinat dunia (pilih, tangkap, ukur)
    std::vector<std::vector<long>> anggotaEmber;  // indeks objek di tiap ember
    std::map<KunciEmber, long> indeksEmber;
    QRectF batasUtama;      // batas tampilan "Tampilkan Semua" (tanpa pencilan)
    QRectF batasSemua;      // batas seluruh geometri
    long jumlahObjek = 0;   // jumlah objek setelah blok diuraikan

    // Diagnosis
    std::map<std::string, long> blokHilang;       // INSERT ke blok yang tidak ada/kosong
    std::map<std::string, long> objekPerLapisan;  // nama lapisan -> jumlah objek tampil
};

struct HasilDatar {
    std::vector<ObjekDatar> objek;
    std::map<std::string, long> blokHilang;
    std::map<std::string, long> sisipanPerBlok;   // nama blok -> jumlah sisipan terurai
};

// Menguraikan ruang model menjadi objek-objek berkoordinat dunia.
HasilDatar ratakanRuangModel(const Dokumen &dok);

// Menguraikan satu entitas ruang model (beserta ATTRIB-nya) menjadi objek dunia.
std::vector<ObjekDatar> ratakanEntitas(const Dokumen &dok, long indeks);

// Kunci ember untuk objek dan memasukkannya ke ember (membuat ember baru bila perlu).
KunciEmber buatKunciEmber(const ObjekDatar &o, const QRectF &batasUtama);
long masukkanKeEmber(struct HasilSusun &hasil, const Dokumen &dok, const ObjekDatar &o, long indeksObjek);

// Menyusun isi ruang model. Aman dijalankan di utas latar.
HasilSusun susunRuangModel(const Dokumen &dok);
