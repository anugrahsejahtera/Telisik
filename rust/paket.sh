#!/bin/bash
# Membangun TELISIK versi Rust lalu mengemasnya ke dist/TELISIK-<versi>/, ZIP, dan setup.exe.
# Jalankan dari shell MSYS2 (UCRT64):  rust/paket.sh
# Sumber telisik-dwg (Fase P) diambil dari ../src/dwg; ganti dengan DWG_SUMBER=<folder src/dwg>
# selama Fase P belum digabung ke cabang ini.
set -euo pipefail
export PATH=/ucrt64/bin:/usr/bin:$(cygpath -F 40)/.cargo/bin:$PATH   # 40 = folder profil Windows
cd "$(dirname "$0")"

VERSI=$(sed -n '/^\[workspace.package\]/,/^\[/ s/^version = "\(.*\)"/\1/p' Cargo.toml)
[ -n "$VERSI" ] || { echo "Versi tidak ditemukan di Cargo.toml"; exit 1; }
DWG_SUMBER=${DWG_SUMBER:-../src/dwg}
[ -f "$DWG_SUMBER/telisik_dwg.cpp" ] || { echo "Sumber telisik-dwg tidak ada di $DWG_SUMBER (Fase P)"; exit 1; }
LIBDXFRW=$DWG_SUMBER/../../third_party/libdxfrw
PATCHES=$DWG_SUMBER/../../patches
D=../dist/TELISIK-$VERSI
echo "== TELISIK (Rust) $VERSI"

echo "== Bangun Rust (release)"
cargo build --release -p telisik -p telisik-mcp -p telisik-cek

echo "== Bangun telisik-dwg (patch libdxfrw diterapkan bila belum)"
GIT=$(command -v git || echo "/c/Program Files/Git/cmd/git.exe")
for p in "$PATCHES"/*.patch; do
    if "$GIT" -C "$LIBDXFRW" apply --check "$(realpath "$p")" 2>/dev/null; then
        "$GIT" -C "$LIBDXFRW" apply "$(realpath "$p")" && echo "diterapkan: $(basename "$p")"
    fi
done
cmake -S "$DWG_SUMBER" -B target/dwg -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build target/dwg -j "$(nproc)"

echo "== Kumpulkan berkas ke $D"
rm -rf "$D" "$D.zip"
mkdir -p "$D/lisensi" "$D/sumber"
cp target/release/telisik.exe target/release/telisik-mcp.exe target/release/telisik-cek.exe target/dwg/telisik-dwg.exe "$D"/
strip "$D"/telisik-dwg.exe
# Semua program hanya boleh bergantung pada DLL bawaan Windows
for f in "$D"/*.exe; do
    if objdump -p "$f" | grep -i "DLL Name" | grep -viE "api-ms-win|kernel32|user32|gdi32|shell32|advapi32|ole32|oleaut32|combase|ntdll|ws2_32|bcrypt|opengl32|dwmapi|uxtheme|imm32|dxgi|dwrite|setupapi|shlwapi|userenv|propsys|rpcrt4|uiautomationcore|comctl32|comdlg32|winmm|version"; then
        echo "GAGAL: $f butuh DLL di luar Windows"; exit 1
    fi
done

echo "== Lisensi dan sumber GPL"
cp LISENSI.txt "$D"/
cp "$LIBDXFRW/COPYING" "$D/lisensi/GPL-2.0.txt"
cp ../third_party/monocypher/LICENCE.md "$D/lisensi/Monocypher-LICENCE.md"
python - "$D/PIHAK-KETIGA.txt" <<'PY'
import json, subprocess, sys
m = json.loads(subprocess.check_output(["cargo", "metadata", "--format-version", "1", "--filter-platform", "x86_64-pc-windows-gnu"]))
paket = {p["id"]: p for p in m["packages"]}
anggota = set(m["workspace_members"])
dipakai, antri = set(), list(anggota)
simpul = {n["id"]: n for n in m["resolve"]["nodes"]}
while antri:
    i = antri.pop()
    for d in simpul[i]["deps"]:
        if any(k["kind"] is None for k in d["dep_kinds"]) and d["pkg"] not in dipakai:
            dipakai.add(d["pkg"]); antri.append(d["pkg"])
baris = sorted(f'{paket[i]["name"]} {paket[i]["version"]} — {paket[i].get("license") or "lihat sumber"}' for i in dipakai - anggota)
open(sys.argv[1], "w", encoding="utf-8").write(
"""PUSTAKA PIHAK KETIGA DALAM TELISIK (versi Rust)
================================================

telisik-dwg.exe
  libdxfrw (https://github.com/LibreCAD/libdxfrw, commit d68fb1e) dengan patch
  TELISIK — GNU GPL v2 (lisensi/GPL-2.0.txt). Sumber lengkap: sumber/telisik-dwg-sumber.zip.
  Runtime MinGW-w64/GCC ditautkan statis — GPL v3 dengan GCC Runtime Library Exception.

telisik.exe, telisik-mcp.exe
  Monocypher (pemeriksa serial) — BSD 2-Clause atau CC0 (lisensi/Monocypher-LICENCE.md).
  Huruf bawaan egui: Ubuntu Light (Ubuntu Font Licence 1.0), Hack (MIT/Bitstream Vera),
  Noto Emoji (SIL Open Font License 1.1), emoji-icon-font (SIL OFL 1.1).

Pustaka Rust (crate) yang ikut dikompilasi, beserta lisensinya:
""" + "\n".join("  " + b for b in baris) + "\n")
PY
( cd "$DWG_SUMBER/../.." && /c/Windows/System32/tar.exe -a -cf "$(cygpath -w "$(realpath "$OLDPWD")/$D/sumber/telisik-dwg-sumber.zip")" \
    --exclude=.git --exclude=build src/dwg third_party/libdxfrw patches )

echo "== ZIP dan installer"
( cd ../dist && /c/Windows/System32/tar.exe -a -cf "TELISIK-$VERSI.zip" "TELISIK-$VERSI" )
ISCC="/c/Program Files (x86)/Inno Setup 6/ISCC.exe"
if [ -x "$ISCC" ]; then
    ( cd .. && MSYS2_ARG_CONV_EXCL='*' "$ISCC" /Q "/DVersi=$VERSI" "/DLisensi=..\\rust\\LISENSI.txt" installer\\installer.iss )
else
    echo "Inno Setup 6 tidak ada: setup.exe dilewati"
fi
echo "SELESAI: $D ($(du -sh "$D" | cut -f1)), $(ls -1 ../dist/TELISIK-"$VERSI"*.{zip,exe} 2>/dev/null | xargs -r du -sh | tr '\n' ' ')"
