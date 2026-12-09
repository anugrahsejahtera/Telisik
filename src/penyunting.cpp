#include "penyunting.h"
#include "geometri.h"
#include "pembangun_entitas.h"

#include <QTransform>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

bool jenisIs(const Primitif &p, const char *j)
{
    return std::strcmp(p.jenisEntitas, j) == 0;
}

bool jenisDapatDipindah(const Primitif &p)
{
    static const char *daftar[] = {"LINE", "LWPOLYLINE", "POLYLINE", "CIRCLE", "ARC", "ELLIPSE",
                                   "TEXT", "MTEXT", "INSERT", "SOLID", "TRACE", "3DFACE",
                                   "SPLINE", "LEADER"};
    for (const char *d : daftar)
        if (jenisIs(p, d))
            return true;
    return false;
}

// Memindahkan seluruh geometri primitif sejauh d (koordinat dunia)
void geserPrimitif(Primitif &p, const QPointF &d)
{
    const QTransform t = QTransform::fromTranslate(d.x(), d.y());
    p.jalur = t.map(p.jalur);
    for (QPointF &q : p.titikUjung)
        q += d;
    for (QPointF &q : p.titikTengah)
        q += d;
    for (QPointF &q : p.simpul)
        q += d;
    p.pusat += d;
    p.titikTeks += d;
    if (p.jenis == Primitif::Jenis::Sisipan) {
        const QPointF dOcs = p.cerminOcs ? QPointF(-d.x(), d.y()) : d;
        p.transformasi = p.transformasi * QTransform::fromTranslate(dOcs.x(), dOcs.y());
    }
    p.geserTotal += d;
    p.ubahTotal = p.ubahTotal * t;
}

QPointF keOcs(const Primitif &p, const QPointF &q)
{
    return p.ocsCermin ? QPointF(-q.x(), q.y()) : q;
}

} // namespace

void Penyunting::aturDokumen(Dokumen *dokumen)
{
    kosongkan();
    dok = dokumen;
    if (!dok)
        return;
    anak.assign(dok->ruangModel.size(), {});
    for (size_t i = 0; i < dok->ruangModel.size(); ++i) {
        const long induk = dok->ruangModel[i].induk;
        if (induk >= 0 && induk < static_cast<long>(anak.size()))
            anak[static_cast<size_t>(induk)].push_back(static_cast<long>(i));
    }
}

void Penyunting::kosongkan()
{
    dok = nullptr;
    anak.clear();
    langkah.clear();
    posisi = posisiTersimpan = 0;
    kini = nullptr;
    pernahDiubah.clear();
}

QPointF Penyunting::titikSisip(const Primitif &p)
{
    QPointF q = p.transformasi.map(QPointF(0, 0));
    if (p.cerminOcs)
        q.setX(-q.x());
    return q;
}

bool Penyunting::bisaDipindah(long e) const
{
    if (!dok || e < 0 || e >= static_cast<long>(dok->ruangModel.size()))
        return false;
    const Primitif &p = dok->ruangModel[static_cast<size_t>(e)];
    return !p.dihapus && p.induk < 0 && jenisDapatDipindah(p);
}

bool Penyunting::bisaGeserSimpul(long e) const
{
    if (!bisaDipindah(e))
        return false;
    const Primitif &p = dok->ruangModel[static_cast<size_t>(e)];
    return (jenisIs(p, "LINE") || jenisIs(p, "LWPOLYLINE")) && !p.simpul.empty();
}

bool Penyunting::bisaUbahJari(long e) const
{
    if (!bisaDipindah(e))
        return false;
    const Primitif &p = dok->ruangModel[static_cast<size_t>(e)];
    return (jenisIs(p, "CIRCLE") || jenisIs(p, "ARC")) && p.jari > 0;
}

std::vector<long> Penyunting::keluarga(long e) const
{
    std::vector<long> k{e};
    if (e >= 0 && e < static_cast<long>(anak.size()))
        k.insert(k.end(), anak[static_cast<size_t>(e)].begin(), anak[static_cast<size_t>(e)].end());
    return k;
}

void Penyunting::mulai(const QString &nama)
{
    // Membuang langkah yang sudah diurungkan
    langkah.resize(static_cast<size_t>(posisi));
    if (posisiTersimpan > posisi)
        posisiTersimpan = -1;               // keadaan tersimpan tidak lagi dapat dicapai
    langkah.push_back({nama, {}});
    kini = &langkah.back();
}

void Penyunting::catatSebelum(long i)
{
    for (const Rekam &r : kini->rekam)
        if (r.indeks == i)
            return;
    kini->rekam.push_back({i, dok->ruangModel[static_cast<size_t>(i)], Primitif()});
}

std::vector<long> Penyunting::selesai()
{
    std::vector<long> berubah;
    for (Rekam &r : kini->rekam) {
        r.sesudah = dok->ruangModel[static_cast<size_t>(r.indeks)];
        berubah.push_back(r.indeks);
        pernahDiubah.insert(r.indeks);
    }
    if (kini->rekam.empty()) {
        langkah.pop_back();
    } else {
        posisi = static_cast<int>(langkah.size());
    }
    kini = nullptr;
    return berubah;
}

std::vector<long> Penyunting::hapus(const std::vector<long> &entitas)
{
    if (!dok)
        return {};
    mulai(entitas.size() == 1 ? QStringLiteral("Hapus objek") : QStringLiteral("Hapus %1 objek").arg(entitas.size()));
    for (long e : entitas) {
        if (e < 0 || e >= static_cast<long>(dok->ruangModel.size()))
            continue;
        if (dok->ruangModel[static_cast<size_t>(e)].dihapus || dok->ruangModel[static_cast<size_t>(e)].induk >= 0)
            continue;
        for (long i : keluarga(e)) {
            catatSebelum(i);
            dok->ruangModel[static_cast<size_t>(i)].dihapus = true;
        }
    }
    return selesai();
}

std::vector<long> Penyunting::pindah(const std::vector<long> &entitas, const QPointF &d)
{
    if (!dok || (d.x() == 0.0 && d.y() == 0.0))
        return {};
    mulai(entitas.size() == 1 ? QStringLiteral("Pindah objek") : QStringLiteral("Pindah %1 objek").arg(entitas.size()));
    for (long e : entitas) {
        if (!bisaDipindah(e))
            continue;
        for (long i : keluarga(e)) {
            catatSebelum(i);
            geserPrimitif(dok->ruangModel[static_cast<size_t>(i)], d);
        }
    }
    return selesai();
}

std::vector<long> Penyunting::geserSimpul(long e, int k, const QPointF &baru)
{
    if (!bisaGeserSimpul(e))
        return {};
    Primitif &p = dok->ruangModel[static_cast<size_t>(e)];
    if (k < 0 || k >= static_cast<int>(p.simpul.size()))
        return {};
    mulai(QStringLiteral("Geser titik"));
    catatSebelum(e);
    p.simpul[static_cast<size_t>(k)] = baru;
    bangunUlangPolyline(p);
    p.simpulDiubah = true;
    return selesai();
}

std::vector<long> Penyunting::ubahJari(long e, double jariBaru)
{
    if (!bisaUbahJari(e) || jariBaru <= 0)
        return {};
    Primitif &p = dok->ruangModel[static_cast<size_t>(e)];
    const double s = jariBaru / p.jari;
    if (std::fabs(s - 1.0) < 1e-12)
        return {};
    mulai(QStringLiteral("Ubah jari-jari"));
    catatSebelum(e);
    const QPointF c = p.pusat;
    const QTransform t = QTransform::fromTranslate(-c.x(), -c.y()) * QTransform::fromScale(s, s)
                         * QTransform::fromTranslate(c.x(), c.y());
    p.jalur = t.map(p.jalur);
    for (QPointF &q : p.titikUjung)
        q = t.map(q);
    for (QPointF &q : p.titikTengah)
        q = t.map(q);
    p.jari = jariBaru;
    if (p.luas >= 0)
        p.luas *= s * s;
    if (p.keliling >= 0)
        p.keliling *= s;
    p.jariDiubah = true;
    return selesai();
}

std::vector<long> Penyunting::urungkan()
{
    if (!dok || !bisaUrungkan())
        return {};
    Langkah &l = langkah[static_cast<size_t>(--posisi)];
    std::vector<long> berubah;
    for (const Rekam &r : l.rekam) {
        dok->ruangModel[static_cast<size_t>(r.indeks)] = r.sebelum;
        berubah.push_back(r.indeks);
    }
    return berubah;
}

std::vector<long> Penyunting::ulangi()
{
    if (!dok || !bisaUlangi())
        return {};
    Langkah &l = langkah[static_cast<size_t>(posisi++)];
    std::vector<long> berubah;
    for (const Rekam &r : l.rekam) {
        dok->ruangModel[static_cast<size_t>(r.indeks)] = r.sesudah;
        berubah.push_back(r.indeks);
    }
    return berubah;
}

QString Penyunting::namaUrungkan() const
{
    return bisaUrungkan() ? langkah[static_cast<size_t>(posisi - 1)].nama : QString();
}

QString Penyunting::namaUlangi() const
{
    return bisaUlangi() ? langkah[static_cast<size_t>(posisi)].nama : QString();
}

std::vector<SuntinganEntitas> Penyunting::daftarSuntingan() const
{
    std::vector<SuntinganEntitas> hasil;
    if (!dok)
        return hasil;
    auto isiPenanda = [](SuntinganEntitas &s, const Primitif &asal) {
        s.urutan = asal.urutan;
        s.handle = asal.handle;
        s.jenis = asal.jenisEntitas;
        s.lapisan = hurufBesar(asal.lapisan);
        s.punyaTitikAsli = asal.punyaTitikAsli;
        s.titikAsli = asal.titikAsli;
    };
    // Entitas berkas yang diubah/dihapus, lalu entitas baru (urut indeks)
    std::vector<long> baruUrut;
    for (long i : pernahDiubah) {
        const Primitif &p = dok->ruangModel[static_cast<size_t>(i)];
        if (p.induk >= 0)
            continue;                        // ATTRIB ikut INSERT pemiliknya
        if (p.baru) {
            if (!p.dihapus)
                baruUrut.push_back(i);
            continue;
        }
        SuntinganEntitas s;
        isiPenanda(s, p);
        if (p.dihapus) {
            s.hapus = true;
            hasil.push_back(s);
            continue;
        }
        const bool cermin = p.ocsCermin || (p.jenis == Primitif::Jenis::Sisipan && p.cerminOcs);
        const QPointF g = cermin ? QPointF(-p.geserTotal.x(), p.geserTotal.y()) : p.geserTotal;
        if (p.ubahUmum) {
            s.pakaiTransformasi = true;
            s.transformasi = p.ubahTotal;
        } else if (p.simpulDiubah) {
            s.tulisSimpul = true;
            for (const QPointF &q : p.simpul)
                s.simpul.push_back(keOcs(p, q));
            if (p.tonjolanDiubah) {
                s.tulisTonjolan = true;
                s.tonjolan = p.tonjolan;
            }
        } else if (p.pusatDiubah) {
            s.tulisPusat = true;
            s.pusat = keOcs(p, p.pusat);
        } else {
            s.geser = g;
        }
        if (p.jariDiubah) {
            s.tulisJari = true;
            s.jari = p.jari;
        }
        if (p.sudutDiubah) {
            const double a0 = sudutAwalBusur(p);
            s.tulisSudut = true;
            s.sudutAwal = a0 * 180.0 / GEO_PI;
            s.sudutAkhir = (a0 + p.sapuan) * 180.0 / GEO_PI;
        }
        const bool adaUbah = s.pakaiTransformasi || s.tulisSimpul || s.tulisPusat || s.tulisJari || s.tulisSudut
                             || s.geser.x() != 0.0 || s.geser.y() != 0.0;
        if (adaUbah)
            hasil.push_back(s);
    }
    std::sort(baruUrut.begin(), baruUrut.end());
    for (long i : baruUrut) {
        const Primitif &p = dok->ruangModel[static_cast<size_t>(i)];
        SuntinganEntitas s;
        s.jenis = p.jenisEntitas;
        s.lapisanAsli = p.lapisan;
        if (p.sumberSalinan >= 0) {
            // Salinan mentah: penanda menunjuk entitas berkas asal
            const Primitif &asal = dok->ruangModel[static_cast<size_t>(p.sumberSalinan)];
            isiPenanda(s, asal);
            s.salinan = true;
            const bool cermin = asal.ocsCermin || (asal.jenis == Primitif::Jenis::Sisipan && asal.cerminOcs);
            if (p.ubahUmum) {
                s.pakaiTransformasi = true;
                s.transformasi = p.ubahTotal;
            } else {
                const QPointF g(p.ubahTotal.dx(), p.ubahTotal.dy());
                s.geser = cermin ? QPointF(-g.x(), g.y()) : g;
            }
        } else {
            s.baru = true;
            s.lapisan = hurufBesar(p.lapisan);
            if (std::strcmp(p.jenisEntitas, "LINE") == 0 || std::strcmp(p.jenisEntitas, "LWPOLYLINE") == 0) {
                s.simpul = p.simpul;
                s.tonjolan = p.tonjolan;
                s.tertutup = p.simpulTertutup;
            } else if (std::strcmp(p.jenisEntitas, "CIRCLE") == 0 || std::strcmp(p.jenisEntitas, "ARC") == 0) {
                s.pusat = p.pusat;
                s.jari = p.jari;
                const double a0 = sudutAwalBusur(p);
                s.sudutAwal = a0 * 180.0 / GEO_PI;
                s.sudutAkhir = (a0 + p.sapuan) * 180.0 / GEO_PI;
            } else if (std::strcmp(p.jenisEntitas, "TEXT") == 0) {
                s.titik = p.titikTeks;
                s.teks = p.teks;
                s.tinggi = p.tinggiTeks;
                s.sudutTeks = p.sudutTeks;
            } else {
                continue;   // jenis lain tidak dapat dibuat dari memori
            }
        }
        hasil.push_back(s);
    }
    return hasil;
}

int Penyunting::jumlahEntitasBerubah() const
{
    return static_cast<int>(daftarSuntingan().size());
}

// ---------------------------------------------------------------
// Fase E2/E3: objek baru, salin, ubah bentuk
// ---------------------------------------------------------------

long Penyunting::sisipkanKosong()
{
    Primitif kosong;
    kosong.baru = true;
    kosong.dihapus = true;          // keadaan "sebelum": belum ada
    dok->ruangModel.push_back(std::move(kosong));
    anak.emplace_back();
    const long i = static_cast<long>(dok->ruangModel.size()) - 1;
    catatSebelum(i);
    return i;
}

std::vector<long> Penyunting::tambah(std::vector<Primitif> baru, const QString &nama, std::vector<long> *indeksBaru)
{
    if (!dok || baru.empty())
        return {};
    mulai(nama);
    for (Primitif &p : baru) {
        const long i = sisipkanKosong();
        p.baru = true;
        p.dihapus = false;
        p.urutan = -1;
        p.handle = 0;
        p.induk = -1;
        dok->ruangModel[static_cast<size_t>(i)] = std::move(p);
        if (indeksBaru)
            indeksBaru->push_back(i);
    }
    return selesai();
}

bool Penyunting::bisaDiubahBentuk(long e) const
{
    if (!bisaDipindah(e))
        return false;
    const Primitif &p = dok->ruangModel[static_cast<size_t>(e)];
    if (!jenisDapatDiubahBentuk(p))
        return false;
    if (p.ocsCermin || p.cerminOcs)
        return p.baru && jenisDitulisDariMemori(p);
    for (long a : keluarga(e))
        if (a != e && (dok->ruangModel[static_cast<size_t>(a)].ocsCermin))
            return false;
    return true;
}

std::vector<long> Penyunting::salin(const std::vector<long> &entitas, const QTransform &t, const QString &nama,
                                    std::vector<long> *indeksBaru, int *dilewati)
{
    if (!dok)
        return {};
    const bool geserSaja = uraikanTransformasi(t).geserSaja;
    // Salin daftar sumber lebih dulu: ruangModel akan bertambah
    std::vector<long> sumber;
    for (long e : entitas) {
        if (!bisaDipindah(e))
            continue;
        const Primitif &ps = dok->ruangModel[static_cast<size_t>(e)];
        const bool tulisUlang = std::strcmp(ps.jenisEntitas, "LINE") == 0 || std::strcmp(ps.jenisEntitas, "LWPOLYLINE") == 0
                                || std::strcmp(ps.jenisEntitas, "CIRCLE") == 0 || std::strcmp(ps.jenisEntitas, "ARC") == 0;
        if (!geserSaja && !tulisUlang && !bisaDiubahBentuk(e)) {
            if (dilewati)
                ++*dilewati;
            continue;
        }
        sumber.push_back(e);
    }
    if (sumber.empty())
        return {};
    mulai(nama);
    for (long e : sumber) {
        const std::vector<long> kel = keluarga(e);
        long indukBaru = -1;
        for (long a : kel) {
            Primitif q = dok->ruangModel[static_cast<size_t>(a)];
            const bool dariMemori = jenisDitulisDariMemori(q);
            if (!(q.baru && q.sumberSalinan < 0)) {
                // Entitas berkas (atau salinan mentah): rujuk entitas berkas asalnya
                if (dariMemori && a == e) {
                    q.sumberSalinan = -1;          // LINE/LWPOLYLINE/CIRCLE/ARC: tulis ulang penuh
                } else {
                    q.sumberSalinan = q.baru ? q.sumberSalinan : a;
                }
            }
            q.baru = true;
            q.dihapus = false;
            q.urutan = -1;
            q.handle = 0;
            q.induk = (a == e) ? -1 : indukBaru;
            if (q.sumberSalinan < 0) {
                // Ditulis dari memori: keadaan berkas tidak lagi relevan
                q.ubahTotal = QTransform();
                q.ubahUmum = false;
            }
            terapkanBentuk(q, t);
            const long i = sisipkanKosong();
            dok->ruangModel[static_cast<size_t>(i)] = std::move(q);
            if (a == e) {
                indukBaru = i;
                if (indeksBaru)
                    indeksBaru->push_back(i);
            } else if (indukBaru >= 0) {
                anak[static_cast<size_t>(indukBaru)].push_back(i);
            }
        }
    }
    return selesai();
}

std::vector<long> Penyunting::ubahBentuk(const std::vector<long> &entitas, const QTransform &t, const QString &nama,
                                         int *dilewati)
{
    if (!dok)
        return {};
    std::vector<long> sah;
    for (long e : entitas) {
        if (bisaDiubahBentuk(e))
            sah.push_back(e);
        else if (dilewati && bisaDipindah(e))
            ++*dilewati;
    }
    if (sah.empty())
        return {};
    mulai(nama);
    for (long e : sah)
        for (long a : keluarga(e)) {
            catatSebelum(a);
            terapkanBentuk(dok->ruangModel[static_cast<size_t>(a)], t);
        }
    return selesai();
}
