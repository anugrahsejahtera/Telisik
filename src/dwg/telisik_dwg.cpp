// telisik-dwg — pengubah DWG (dan DXF biner) menjadi DXF ASCII untuk TELISIK.
//
// Program ini memakai libdxfrw dan karena itu berlisensi GNU GPL versi 2
// atau yang lebih baru (lihat GPL-2.0.txt). Ia program terpisah: TELISIK
// memanggilnya sebagai proses lain dan hanya membaca berkas DXF hasilnya.
//
// Pemakaian: telisik-dwg <masuk.dwg|dxf> <keluar.dxf>
// Kode keluar 0 = berhasil, 1 = gagal. Alasan gagal dan catatan bagian yang
// tidak ikut terkonversi dicetak ke stderr (catatan diawali "CATATAN: ").
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>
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

// Tanpa Qt agar program ini cukup ditemani runtime MinGW (dipakai juga oleh TELISIK versi Rust).
// Jalur diteruskan ke libdxfrw dalam halaman kode ANSI, sama seperti QString::toLocal8Bit dulu.
bool konversiDwgKeDxf(const std::string &masuk, const std::string &keluar, std::string *pesan)
{
    dx_data data;
    dx_iface io;
    const bool debug = std::getenv("TELISIK_DEBUG_KONVERSI") != nullptr;
    // Seperti pembaca C++ lama: bacaan yang gagal di tengah tetap dipakai bila sudah ada isinya.
    const bool terbaca = io.fileImport(masuk, &data, debug);
    bool adaIsi = data.mBlock && !data.mBlock->ent.empty();
    for (dx_ifaceBlock *b : data.blocks)
        adaIsi = adaIsi || (b && !b->ent.empty());
    if (!terbaca && !adaIsi) {
        if (pesan)
            *pesan = "DWG tidak dapat dibaca untuk dikonversi.";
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
    std::vector<std::string> dibuang;
    if (!terbaca)
        dibuang.push_back("sebagian isi DWG (berkas hanya terbaca sebagian)");
    auto ekspor = [&] {
        io.entitasDilewati = 0;
        return io.fileExport(keluar, DRW::AC1024, false, &data, debug);
    };
    bool ok = ekspor();
    if (!ok && !data.dynamicBlockObjects.empty()) {
        dibuang.push_back("parameter blok dinamis (" + std::to_string(data.dynamicBlockObjects.size()) + " objek; bentuk blok tetap ada)");
        data.dynamicBlockObjects.clear();
        ok = ekspor();
    }
    if (!ok && (!data.dataStorageSections.empty() || !data.acshHistoryObjects.empty()
                || !data.evaluationGraphs.empty())) {
        dibuang.push_back("riwayat solid 3D (AcDs)");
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
        dibuang.push_back("data tambahan (XDATA) pada tabel lapisan/gaya");
        auto buang = [](auto &daftar) { for (auto &t : daftar) t.extData.clear(); };
        buang(data.lineTypes); buang(data.layers); buang(data.dimStyles);
        buang(data.VPorts); buang(data.textStyles); buang(data.appIds);
        ok = ekspor();
    }
    if (!ok && !data.rawProxyObjects.empty()) {
        dibuang.push_back("objek proksi (" + std::to_string(data.rawProxyObjects.size()) + ")");
        data.rawProxyObjects.clear();
        ok = ekspor();
    }
    if (!ok) {
        if (pesan)
            *pesan = "Konversi DWG ke DXF gagal ditulis (libdxfrw menolak isi berkas ini).";
        return false;
    }
    if (io.entitasDilewati > 0)
        dibuang.push_back(std::to_string(io.entitasDilewati)
                          + " objek yang tidak lolos pemeriksaan libdxfrw (mis. solid 3D, arsir rusak)");
    if (pesan) {
        pesan->clear();
        for (size_t i = 0; i < dibuang.size(); ++i)
            *pesan += (i ? "; " : "Tidak ikut terkonversi: ") + dibuang[i];
        if (!dibuang.empty())
            *pesan += ".";
    }
    return true;
}

// Argumen sebagai teks halaman kode ANSI (jalur untuk libdxfrw), dari baris perintah Unicode.
static std::vector<std::string> argumen(int argc, char **argv)
{
    std::vector<std::string> a;
#ifdef _WIN32
    int n = 0;
    if (LPWSTR *w = CommandLineToArgvW(GetCommandLineW(), &n)) {
        for (int i = 0; i < n; ++i) {
            const int panjang = WideCharToMultiByte(CP_ACP, 0, w[i], -1, nullptr, 0, nullptr, nullptr);
            std::string s(panjang > 0 ? panjang - 1 : 0, '\0');
            if (panjang > 1)
                WideCharToMultiByte(CP_ACP, 0, w[i], -1, s.data(), panjang, nullptr, nullptr);
            a.push_back(s);
        }
        LocalFree(w);
        return a;
    }
#endif
    a.assign(argv, argv + argc);
    return a;
}

int main(int argc, char **argv)
{
    const std::vector<std::string> arg = argumen(argc, argv);
    if (arg.size() != 3) {
        std::fprintf(stderr, "Pemakaian: telisik-dwg <masuk.dwg|dxf> <keluar.dxf>\n");
        return 1;
    }
    std::string pesan;
    if (!konversiDwgKeDxf(arg[1], arg[2], &pesan)) {
        std::fprintf(stderr, "%s\n", pesan.c_str());
        return 1;
    }
    if (!pesan.empty())
        std::fprintf(stderr, "CATATAN: %s\n", pesan.c_str());
    return 0;
}
