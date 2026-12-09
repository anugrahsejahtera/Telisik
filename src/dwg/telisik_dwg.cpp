// telisik-dwg — pengubah DWG (dan DXF biner) menjadi DXF ASCII untuk TELISIK.
//
// Program ini memakai libdxfrw dan karena itu berlisensi GNU GPL versi 2
// atau yang lebih baru (lihat GPL-2.0.txt). Ia program terpisah: TELISIK
// memanggilnya sebagai proses lain dan hanya membaca berkas DXF hasilnya.
//
// Pemakaian: telisik-dwg <masuk.dwg|dxf> <keluar.dxf>
// Kode keluar 0 = berhasil, 1 = gagal. Alasan gagal dan catatan bagian yang
// tidak ikut terkonversi dicetak ke stderr (catatan diawali "CATATAN: ").
#include <QCoreApplication>
#include <QDir>
#include <QStringList>

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <map>
#include <set>
#include <string>

#include <algorithm>

#include "dx_data.h"
#include "dx_iface.h"

namespace {
// Membaca handle blok dimensi (anggota terlindung) tanpa mengubah libdxfrw
struct AksesBlokDimensi : DRW_Dimension {
    static std::uint32_t handle(const DRW_Dimension *d) { return (d->*(&AksesBlokDimensi::blockH)).ref; }
};
} // namespace

bool konversiDwgKeDxf(const QString &jalurDwg, const QString &jalurDxf, QString *pesan)
{
    dx_data data;
    dx_iface io;
    const QByteArray masuk = QDir::toNativeSeparators(jalurDwg).toLocal8Bit();
    const QByteArray keluar = QDir::toNativeSeparators(jalurDxf).toLocal8Bit();
    const bool debug = qEnvironmentVariableIsSet("TELISIK_DEBUG_KONVERSI");
    // Seperti pembaca C++ lama: bacaan yang gagal di tengah tetap dipakai bila sudah ada isinya.
    const bool terbaca = io.fileImport(masuk.toStdString(), &data, debug);
    bool adaIsi = data.mBlock && !data.mBlock->ent.empty();
    for (dx_ifaceBlock *b : data.blocks)
        adaIsi = adaIsi || (b && !b->ent.empty());
    if (!terbaca && !adaIsi) {
        if (pesan)
            *pesan = QStringLiteral("DWG tidak dapat dibaca untuk dikonversi.");
        return false;
    }
    // Di DWG, blok anonim (*U, *E, ...) bisa tersimpan tanpa nomor sehingga namanya
    // tidak unik. Beri nomor agar DXF hasil sah; INSERT/DIMENSION dicocokkan lewat handle.
    {
        auto besar = [](std::string s) {
            for (char &c : s)
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            return s;
        };
        std::set<std::string> dipakai;
        for (dx_ifaceBlock *b : data.blocks)
            if (b)
                dipakai.insert(besar(b->name));
        int nomor = 0;
        for (dx_ifaceBlock *b : data.blocks) {
            // Blok tanpa nama (ada di DWG R14 tertentu) juga dijadikan blok anonim *U<n>
            if (b && b->name.empty())
                b->name = "*U";
            if (!b || b->name.size() > 2 || b->name[0] != '*')
                continue;
            std::string baru;
            do
                baru = b->name + std::to_string(++nomor);
            while (dipakai.count(besar(baru)));
            dipakai.insert(besar(baru));
            b->name = baru;
        }
    }
    // Dimensi dan sisipan DWG merujuk bloknya lewat handle; pastikan nama blok
    // ikut tertulis (kode 2) agar tampilan tidak hilang di DXF hasil.
    {
        std::map<std::uint32_t, std::string> namaPerHandle;
        for (dx_ifaceBlock *b : data.blocks) {
            if (!b)
                continue;
            if (b->parentHandle != DRW::NoHandle)
                namaPerHandle[b->parentHandle] = b->name;
            if (b->handle != DRW::NoHandle)
                namaPerHandle[b->handle] = b->name;
        }
        auto perbaiki = [&](std::list<DRW_Entity *> &daftar) {
            for (DRW_Entity *e : daftar) {
                if (auto *ins = dynamic_cast<DRW_Insert *>(e)) {
                    auto it = namaPerHandle.find(ins->blockRecH.ref);
                    if (ins->blockRecH.ref != 0 && it != namaPerHandle.end() && !it->second.empty())
                        ins->name = it->second;
                    continue;
                }
                auto *dim = dynamic_cast<DRW_Dimension *>(e);
                if (!dim || !dim->getName().empty())
                    continue;
                auto it = namaPerHandle.find(AksesBlokDimensi::handle(dim));
                if (it != namaPerHandle.end() && !it->second.empty())
                    dim->setName(it->second);
            }
        };
        if (data.mBlock)
            perbaiki(data.mBlock->ent);
        for (dx_ifaceBlock *b : data.blocks)
            if (b)
                perbaiki(b->ent);
    }

    // libdxfrw menolak (fail-closed) data yang belum punya penulis DXF. Bila ekspor
    // gagal, buang bagian tersebut bertahap lalu ulangi; catat apa yang dibuang.
    QStringList dibuang;
    if (!terbaca)
        dibuang << QStringLiteral("sebagian isi DWG (berkas hanya terbaca sebagian)");
    auto ekspor = [&] {
        io.entitasDilewati = 0;
        return io.fileExport(keluar.toStdString(), DRW::AC1024, false, &data, debug);
    };
    bool ok = ekspor();
    if (!ok && !data.dynamicBlockObjects.empty()) {
        dibuang << QStringLiteral("parameter blok dinamis (%1 objek; bentuk blok tetap ada)")
                       .arg(data.dynamicBlockObjects.size());
        data.dynamicBlockObjects.clear();
        ok = ekspor();
    }
    if (!ok && (!data.dataStorageSections.empty() || !data.acshHistoryObjects.empty()
                || !data.evaluationGraphs.empty())) {
        dibuang << QStringLiteral("riwayat solid 3D (AcDs)");
        data.dataStorageSections.clear();
        data.acshHistoryObjects.clear();
        data.evaluationGraphs.clear();
        data.acdsHistoryDwgFrames.clear();
        ok = ekspor();
    }
    // XDATA entri tabel (lapisan, viewport, ...) yang tak lolos pemeriksaan libdxfrw
    auto adaXdata = [](const auto &daftar) {
        return std::any_of(daftar.begin(), daftar.end(), [](const auto &t) { return !t.extData.empty(); });
    };
    if (!ok && (adaXdata(data.lineTypes) || adaXdata(data.layers) || adaXdata(data.dimStyles)
                || adaXdata(data.VPorts) || adaXdata(data.textStyles) || adaXdata(data.appIds))) {
        dibuang << QStringLiteral("data tambahan (XDATA) pada tabel lapisan/gaya");
        auto buang = [](auto &daftar) { for (auto &t : daftar) t.extData.clear(); };
        buang(data.lineTypes); buang(data.layers); buang(data.dimStyles);
        buang(data.VPorts); buang(data.textStyles); buang(data.appIds);
        ok = ekspor();
    }
    if (!ok && !data.rawProxyObjects.empty()) {
        dibuang << QStringLiteral("objek proksi (%1)").arg(data.rawProxyObjects.size());
        data.rawProxyObjects.clear();
        ok = ekspor();
    }
    if (!ok) {
        if (pesan)
            *pesan = QStringLiteral("Konversi DWG ke DXF gagal ditulis (libdxfrw menolak isi berkas ini).");
        return false;
    }
    if (io.entitasDilewati > 0)
        dibuang << QStringLiteral("%1 objek yang tidak lolos pemeriksaan libdxfrw (mis. solid 3D, arsir rusak)")
                       .arg(io.entitasDilewati);
    if (pesan)
        *pesan = dibuang.isEmpty() ? QString()
                                   : QStringLiteral("Tidak ikut terkonversi: %1.").arg(dibuang.join(QStringLiteral("; ")));
    return true;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList arg = QCoreApplication::arguments();
    if (arg.size() != 3) {
        std::fprintf(stderr, "Pemakaian: telisik-dwg <masuk.dwg|dxf> <keluar.dxf>\n");
        return 1;
    }
    QString pesan;
    if (!konversiDwgKeDxf(arg.at(1), arg.at(2), &pesan)) {
        std::fprintf(stderr, "%s\n", pesan.toUtf8().constData());
        return 1;
    }
    if (!pesan.isEmpty())
        std::fprintf(stderr, "CATATAN: %s\n", pesan.toUtf8().constData());
    return 0;
}
