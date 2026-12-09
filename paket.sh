#!/bin/bash
# Membangun TELISIK (Release -O2) lalu mengemasnya ke dist/TELISIK-<versi>/ dan ZIP.
# Jalankan dari shell MSYS2 (UCRT64):  ./paket.sh
set -euo pipefail
export PATH=/ucrt64/bin:/usr/bin:$PATH
cd "$(dirname "$0")"

VERSI=$(sed -n 's/^project(telisik VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
[ -n "$VERSI" ] || { echo "Versi tidak ditemukan di CMakeLists.txt"; exit 1; }
B=build/rilis
D=dist/TELISIK-$VERSI
echo "== TELISIK $VERSI"

echo "== Patch libdxfrw"
GIT=$(command -v git || echo "/c/Program Files/Git/cmd/git.exe")
for p in patches/*.patch; do
    if "$GIT" -C third_party/libdxfrw apply --check "../../$p" 2>/dev/null; then
        "$GIT" -C third_party/libdxfrw apply "../../$p" && echo "diterapkan: $p"
    fi
done

echo "== Bangun Release (-O2)"
cmake -S . -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_C_FLAGS_RELEASE="-O2 -DNDEBUG" -DCMAKE_CXX_FLAGS_RELEASE="-O2 -DNDEBUG"
# telisik-kunci (alat penjual) dan alat uji pengembang sengaja tidak ikut paket
cmake --build "$B" -j "$(nproc)" --target telisik telisik-mcp telisik-cek telisik-uji-sunting telisik-dwg

echo "== Periksa bebas GPL"
# Program TELISIK tidak boleh memuat libdxfrw; hanya telisik-dwg.exe (GPL) yang boleh
for e in telisik telisik-mcp telisik-cek telisik-uji-sunting; do
    if nm -C "$B/$e.exe" | grep -qE 'DRW_|dxfRW|dwgR|dx_iface|dx_data'; then
        echo "GAGAL: $e.exe masih memuat simbol libdxfrw"; exit 1
    fi
done
nm -C "$B/telisik-dwg.exe" | grep -q 'dwgR' || { echo "GAGAL: telisik-dwg.exe tanpa libdxfrw?"; exit 1; }
echo "telisik, telisik-mcp, telisik-cek, telisik-uji-sunting: bebas libdxfrw"

echo "== Kumpulkan berkas ke $D"
rm -rf "$D" "$D.zip"
mkdir -p "$D"
cp "$B"/telisik.exe "$B"/telisik-mcp.exe "$B"/telisik-cek.exe "$B"/telisik-uji-sunting.exe "$B"/telisik-dwg.exe "$D"/
strip "$D"/*.exe
windeployqt6 --release --no-system-d3d-compiler --no-opengl-sw --no-quick-import \
             --no-translations --no-network --skip-plugin-types tls,networkinformation "$D"/telisik.exe

# DLL di luar Qt (runtime MinGW, ICU, zlib, freetype, dst.): ikuti ldd sampai tidak ada yang baru
while :; do
    baru=$(ldd "$D"/*.exe $(find "$D" -name '*.dll') 2>/dev/null \
           | awk '$3 ~ /^\/ucrt64\/bin\// {print $3}' | sort -u \
           | while read -r f; do [ -e "$D/$(basename "$f")" ] || echo "$f"; done)
    [ -z "$baru" ] && break
    cp $baru "$D"/
done
for wajib in libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll Qt6Core.dll platforms/qwindows.dll; do
    [ -e "$D/$wajib" ] || { echo "GAGAL: $wajib tidak ada di paket"; exit 1; }
done

echo "== Lisensi"
L=$D/lisensi
mkdir -p "$L/pihak-ketiga"
cp LISENSI.txt PIHAK-KETIGA.txt "$D"/
cp third_party/libdxfrw/COPYING "$L/GPL-2.0.txt"
cp /ucrt64/share/licenses/qt6-base/LGPL-3.0-only.txt "$L/LGPL-3.0.txt"
cp /ucrt64/share/licenses/qt6-base/GPL-3.0-only.txt "$L/GPL-3.0.txt"
cp third_party/monocypher/LICENCE.md "$L/Monocypher-LICENCE.md"
# Teks lisensi tiap paket MSYS2 yang DLL-nya ikut dikemas
for dll in $(find "$D" -name '*.dll' -printf '%f\n'); do
    pkg=$(pacman -Qqo "/ucrt64/bin/$dll" 2>/dev/null || pacman -Qqo "$(find /ucrt64/share/qt6/plugins -name "$dll" | head -1)" 2>/dev/null || true)
    pkg=${pkg#mingw-w64-ucrt-x86_64-}
    [ -n "$pkg" ] && [ -d "/ucrt64/share/licenses/$pkg" ] && cp -r "/ucrt64/share/licenses/$pkg" "$L/pihak-ketiga/"
done

echo "== Sumber GPL telisik-dwg.exe"
# GPL v2 pasal 3(a): kode sumber lengkap telisik-dwg.exe disertakan langsung di paket
SB=build/sumber-dwg/telisik-dwg-sumber
rm -rf build/sumber-dwg
mkdir -p "$SB/src/dwg" "$SB/third_party/libdxfrw" "$SB/patches" "$D/sumber"
cp src/dwg/CMakeLists.txt src/dwg/telisik_dwg.cpp "$SB/src/dwg/"
cp patches/*.patch "$SB/patches/"
"$GIT" -C third_party/libdxfrw archive HEAD | tar -x -C "$SB/third_party/libdxfrw"
cp third_party/libdxfrw/COPYING "$SB/GPL-2.0.txt"
LXREV=$("$GIT" -C third_party/libdxfrw rev-parse --short HEAD)
cat > "$SB/BACA-SUMBER.txt" <<TEKS
Kode sumber telisik-dwg.exe (TELISIK $VERSI)
============================================
telisik-dwg.exe mengubah berkas DWG menjadi DXF untuk TELISIK. Program ini
memakai libdxfrw (https://github.com/LibreCAD/libdxfrw, commit $LXREV) dan
berlisensi GNU GPL versi 2 atau yang lebih baru (GPL-2.0.txt).

Isi folder:
  src/dwg/                 kode telisik-dwg dan CMakeLists.txt-nya
  third_party/libdxfrw/    libdxfrw apa adanya pada commit $LXREV
  patches/                 perubahan TELISIK atas libdxfrw

Cara membangun (MSYS2 UCRT64; pasang dulu: pacman -S patch mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,qt6-base}):
  cd third_party/libdxfrw
  for p in ../../patches/*.patch; do patch -p1 < "\$p"; done
  cd ../..
  cmake -S src/dwg -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
  cmake --build build
Hasilnya build/telisik-dwg.exe.
TEKS
( cd build/sumber-dwg && /c/Windows/System32/tar.exe -a -cf "../../$D/sumber/telisik-dwg-sumber.zip" telisik-dwg-sumber )

echo "== ZIP"
( cd dist && /c/Windows/System32/tar.exe -a -cf "TELISIK-$VERSI.zip" "TELISIK-$VERSI" )
echo "SELESAI: $D ($(du -sh "$D" | cut -f1)), $D.zip ($(du -sh "$D.zip" | cut -f1))"
