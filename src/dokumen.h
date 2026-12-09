#pragma once
// Model data gambar TELISIK: lapisan, blok, dan primitif geometri.
// Semua koordinat dalam satuan gambar (WCS untuk ruang model, koordinat
// lokal blok untuk isi blok).
#include <QPainterPath>
#include <QPointF>
#include <QString>
#include <QTransform>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

// Nilai warna khusus mengikuti konvensi DXF
constexpr int WARNA_IKUT_BLOK = 0;     // BYBLOCK
constexpr int WARNA_IKUT_LAPISAN = 256; // BYLAYER

struct Primitif {
    enum class Jenis {
        Garis,     // jalur digambar sebagai garis (tanpa isian)
        Isian,     // jalur diisi penuh (teks, SOLID, TRACE)
        Sisipan,   // rujukan ke blok (INSERT, DIMENSION)
    };

    Jenis jenis = Jenis::Garis;
    std::string lapisan = "0";
    int warna = WARNA_IKUT_LAPISAN; // ACI 0–256
    int warna24 = -1;               // warna 24-bit, -1 bila tidak dipakai

    QPainterPath jalur;             // untuk Garis dan Isian
    bool latar = false;             // digambar di lapisan belakang (isian arsir)

    // Data untuk pencarian dan pengukuran (MCP)
    const char *jenisEntitas = "";  // LINE, LWPOLYLINE, TEXT, ...
    QString teks;                   // isi teks (TEXT/MTEXT/ATTRIB)
    QPointF titikTeks;              // titik sisip teks
    bool tertutup = false;          // bentuk tertutup (punya luas)
    double luas = -1.0;             // luas tepat dalam koordinat lokal (-1: tidak ada)
    double keliling = -1.0;         // keliling/panjang tepat dalam koordinat lokal

    // Titik tangkap (object snap) dan data busur/lingkaran
    std::vector<QPointF> titikUjung;  // ujung dan simpul
    std::vector<QPointF> titikTengah; // titik tengah segmen lurus / busur
    bool punyaPusat = false;
    QPointF pusat;                    // pusat lingkaran/busur/elips
    double jari = -1.0;               // jari-jari lingkaran/busur
    double sapuan = 0.0;              // sudut sapuan busur (radian)

    // Khusus Sisipan
    std::string namaBlok;           // nama blok (huruf besar)
    std::uint32_t handleBlok = 0;   // handle BLOCK_RECORD (DWG); 0 bila tidak ada
    QTransform transformasi;        // lokal blok -> OCS induk (kolom/baris 0)
    int jumlahKolom = 1;
    int jumlahBaris = 1;
    double jarakKolom = 0.0;
    double jarakBaris = 0.0;
    double sudut = 0.0;             // radian, arah larik kolom/baris
    bool cerminOcs = false;         // ekstrusi (0,0,-1): cerminkan sumbu X

    // Data penyuntingan (Fase E1)
    std::uint32_t handle = 0;       // kode 5 (0 bila tidak ada)
    long urutan = -1;               // urutan entitas tingkat atas di bagian ENTITIES
    long induk = -1;                // ATTRIB: indeks INSERT pemiliknya di ruangModel
    bool punyaTitikAsli = false;
    QPointF titikAsli;              // kode 10/20 pertama apa adanya (OCS) — penanda pencocokan
    bool ocsCermin = false;         // ekstrusi (0,0,-1): koordinat berkas = X dicerminkan
    std::vector<QPointF> simpul;    // LINE (2 titik) / LWPOLYLINE, koordinat dunia
    std::vector<double> tonjolan;   // bulge per segmen (sudah disesuaikan ke koordinat dunia)
    bool simpulTertutup = false;
    bool dihapus = false;
    QPointF geserTotal;             // akumulasi pemindahan utuh (koordinat dunia)
    bool simpulDiubah = false;      // simpul/pusat ditulis mutlak saat menyimpan
    bool jariDiubah = false;

    // Data penyuntingan lanjutan (Fase E2/E3)
    bool baru = false;              // dibuat/disalin di TELISIK, belum ada di berkas
    long sumberSalinan = -1;        // salinan mentah: indeks entitas berkas asal di ruangModel
    QTransform ubahTotal;           // transformasi kumulatif sejak keadaan berkas (koordinat dunia)
    bool ubahUmum = false;          // ubahTotal memuat putar/skala/cermin (bukan sekadar geser)
    bool pusatDiubah = false;       // CIRCLE/ARC: pusat ditulis mutlak
    bool sudutDiubah = false;       // ARC: sudut awal/akhir ditulis mutlak
    bool tonjolanDiubah = false;    // LWPOLYLINE: tonjolan (bulge) ditulis ulang
    double tinggiTeks = 0.0;        // TEXT buatan TELISIK
    double sudutTeks = 0.0;         // TEXT buatan TELISIK (derajat)

    // Transformasi lengkap untuk salinan larik ke-(kolom, baris)
    QTransform transformasiLarik(int kolom, int baris) const;
};

struct Blok {
    std::string nama;               // nama asli
    QPointF titikDasar;
    std::vector<Primitif> isi;
};

struct Lapisan {
    std::string nama;
    int warna = 7;                  // ACI; negatif berarti lapisan dimatikan
    int warna24 = -1;
    bool padam = false;             // lapisan OFF
    bool beku = false;              // lapisan FROZEN
};

struct Dokumen {
    QString jalurBerkas;
    QString jenisBerkas;            // "DWG" atau "DXF"

    std::map<std::string, Lapisan> lapisan;   // kunci huruf besar
    std::map<std::string, Blok> blok;         // kunci huruf besar
    std::map<std::uint32_t, std::string> blokPerHandle; // handle -> kunci blok
    std::vector<Primitif> ruangModel;
    std::vector<Primitif> ruangKertas;

    int satuanSisip = 0;            // $INSUNITS
    long jumlahEntitas = 0;
    long jumlahDilewati = 0;        // entitas yang belum didukung

    // Statistik diagnosis
    std::map<std::string, long> jenisTerbaca;   // jenis entitas -> jumlah
    std::map<std::string, long> jenisDilewati;  // jenis yang belum ditampilkan
    std::map<std::string, std::string> blokXref; // nama blok xref -> jalur berkas

    const Lapisan *cariLapisan(const std::string &nama) const;
    // Blok untuk sebuah sisipan: lewat handle (DWG) lalu nama
    const Blok *cariBlok(const Primitif &sisipan) const;
};

// Mengubah teks ke huruf besar ASCII (kunci peta lapisan/blok).
std::string hurufBesar(const std::string &s);

// Nama satuan dari kode $INSUNITS.
QString namaSatuan(int kodeInsunits);

// Faktor satuan gambar ke meter dari kode $INSUNITS (0 bila tidak diketahui).
double faktorSatuanMeter(int kodeInsunits);

// Hasil pemuatan berkas
struct HasilMuat {
    bool berhasil = false;
    QString pesan;
    std::shared_ptr<Dokumen> dokumen;
};

// Membaca berkas DWG atau DXF (berjalan di utas latar).
HasilMuat muatBerkas(const QString &jalur);
