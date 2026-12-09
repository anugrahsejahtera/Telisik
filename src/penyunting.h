#pragma once
// Model penyuntingan TELISIK (Fase E1): hapus, pindah utuh, geser simpul,
// ubah jari-jari, serta urungkan/ulangi. Bekerja pada entitas tingkat atas
// Dokumen::ruangModel; ATTRIB ikut INSERT pemiliknya.
#include "dokumen.h"
#include "penyimpan_dxf.h"

#include <QPointF>
#include <QString>
#include <QTransform>

#include <set>
#include <vector>

class Penyunting {
public:
    void aturDokumen(Dokumen *dokumen);
    void kosongkan();

    // Kemampuan per entitas
    bool bisaDipindah(long entitas) const;
    bool bisaGeserSimpul(long entitas) const;   // LINE, LWPOLYLINE
    bool bisaUbahJari(long entitas) const;      // CIRCLE, ARC

    // Operasi — mengembalikan indeks ruangModel yang berubah (termasuk ATTRIB anak)
    std::vector<long> hapus(const std::vector<long> &entitas);
    std::vector<long> pindah(const std::vector<long> &entitas, const QPointF &geser);
    std::vector<long> geserSimpul(long entitas, int indeks, const QPointF &baru);
    std::vector<long> ubahJari(long entitas, double jariBaru);

    // Fase E2: objek baru (tingkat atas). Mengembalikan indeks yang berubah;
    // indeksBaru (bila diberikan) diisi indeks entitas baru.
    std::vector<long> tambah(std::vector<Primitif> baru, const QString &nama, std::vector<long> *indeksBaru = nullptr);

    // Fase E3: salin dengan transformasi, dan ubah bentuk (putar/skala/cermin)
    bool bisaDiubahBentuk(long entitas) const;
    std::vector<long> salin(const std::vector<long> &entitas, const QTransform &t, const QString &nama,
                            std::vector<long> *indeksBaru = nullptr, int *dilewati = nullptr);
    std::vector<long> ubahBentuk(const std::vector<long> &entitas, const QTransform &t, const QString &nama,
                                 int *dilewati = nullptr);

    std::vector<long> urungkan();
    std::vector<long> ulangi();
    bool bisaUrungkan() const { return posisi > 0; }
    bool bisaUlangi() const { return posisi < static_cast<int>(langkah.size()); }
    QString namaUrungkan() const;
    QString namaUlangi() const;

    bool adaPerubahan() const { return posisi != posisiTersimpan; }
    void tandaiTersimpan() { posisiTersimpan = posisi; }

    // Daftar perubahan untuk ditambalkan ke DXF
    std::vector<SuntinganEntitas> daftarSuntingan() const;
    int jumlahEntitasBerubah() const;

    // Titik sisip INSERT (koordinat dunia)
    static QPointF titikSisip(const Primitif &p);

private:
    struct Rekam {
        long indeks;
        Primitif sebelum;
        Primitif sesudah;
    };
    struct Langkah {
        QString nama;
        std::vector<Rekam> rekam;
    };

    std::vector<long> keluarga(long entitas) const;   // entitas + ATTRIB anaknya
    long sisipkanKosong();                             // slot entitas baru (tercatat sebagai belum ada)
    void mulai(const QString &nama);
    void catatSebelum(long indeks);
    std::vector<long> selesai();

    Dokumen *dok = nullptr;
    std::vector<std::vector<long>> anak;   // indeks ATTRIB per INSERT
    std::vector<Langkah> langkah;
    int posisi = 0;
    int posisiTersimpan = 0;
    Langkah *kini = nullptr;
    std::set<long> pernahDiubah;
};
