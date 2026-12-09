#pragma once
// Menyimpan hasil suntingan ke DXF dengan metode tambal teks: hanya kode
// koordinat entitas yang diubah yang ditulis ulang, entitas yang dihapus
// dibuang, dan seluruh isi lain berkas tetap sama persis.
#include <QByteArray>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QTransform>

#include <cstdint>
#include <string>
#include <vector>

struct SuntinganEntitas {
    // Penanda pencocokan
    long urutan = -1;                 // urutan entitas tingkat atas di bagian ENTITIES
    std::uint32_t handle = 0;         // kode 5 (0 bila tidak ada)
    std::string jenis;                // LINE, LWPOLYLINE, ...
    std::string lapisan;
    bool punyaTitikAsli = false;
    QPointF titikAsli;                // kode 10/20 pertama apa adanya (OCS)

    // Perubahan (koordinat berkas/OCS)
    bool hapus = false;
    QPointF geser;                    // pemindahan utuh
    bool tulisSimpul = false;         // LINE: 2 titik (10, 11); LWPOLYLINE: semua kode 10
    std::vector<QPointF> simpul;
    bool tulisPusat = false;          // CIRCLE/ARC: kode 10
    QPointF pusat;
    bool tulisJari = false;           // CIRCLE/ARC: kode 40
    double jari = 0.0;

    // Fase E3: tulis ulang tonjolan, sudut busur, dan transformasi umum
    bool tulisTonjolan = false;       // LWPOLYLINE: kode 42 per simpul
    std::vector<double> tonjolan;
    bool tulisSudut = false;          // ARC: kode 50/51 (derajat)
    double sudutAwal = 0.0;
    double sudutAkhir = 0.0;
    bool pakaiTransformasi = false;   // TEXT/MTEXT/INSERT(+ATTRIB): putar/skala/cermin
    QTransform transformasi;          // koordinat berkas, terhadap keadaan berkas

    // Fase E2: entitas baru ditulis dari data ini (jenis: LINE, LWPOLYLINE, CIRCLE, ARC, TEXT)
    bool baru = false;
    std::string lapisanAsli;          // nama lapisan apa adanya
    bool tertutup = false;
    QPointF titik;                    // TEXT: titik sisip
    QString teks;
    double tinggi = 0.0;
    double sudutTeks = 0.0;           // derajat

    // Salinan mentah: penanda (urutan, handle, ...) menunjuk entitas berkas asal;
    // teks entitas asal digandakan lalu digeser/ditransformasi.
    bool salinan = false;
};

struct HasilTambal {
    bool berhasil = false;
    QString pesan;
    int diterapkan = 0;
    QStringList gagal;                // entitas yang tidak dapat dicocokkan
    int ditambah = 0;                 // entitas baru/salinan yang ditulis
};

// Menambal isi DXF teks (ASCII). pakaiHandle = cocokkan lewat kode 5 bila ada.
HasilTambal tambalDxf(const QByteArray &asli, const std::vector<SuntinganEntitas> &suntingan,
                      bool pakaiHandle, QByteArray *keluar);

// Mengonversi DWG (atau DXF biner) ke DXF AutoCAD 2010 lewat program terpisah
// telisik-dwg.exe. *pesan berisi alasan gagal atau catatan bagian yang tidak ikut.
bool konversiDwgKeDxf(const QString &jalurDwg, const QString &jalurDxf, QString *pesan);

// Menulis berkas secara aman (berkas sementara lalu ganti nama). Bila buatCadangan
// dan tujuan sudah ada, salinan lama disimpan sebagai <tujuan>.bak.
bool tulisBerkasAman(const QString &tujuan, const QByteArray &isi, bool buatCadangan, QString *pesan);
