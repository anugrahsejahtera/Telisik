#!/bin/bash
# Rilis TELISIK dalam satu perintah (shell MSYS2 UCRT64):  ./rilis.sh
# rust/paket.sh (bangun, ZIP, setup.exe) -> tag v<versi> -> GitHub Release berisi ZIP + setup.exe.
# Versi diambil dari [workspace.package] version di rust/Cargo.toml; naikkan di sana dan commit dulu.
set -euo pipefail
cd "$(dirname "$0")"
# Git for Windows membaca setelan (nama, email) dari profil Windows, bukan HOME milik MSYS2
export HOME=$(cygpath -F 40)   # 40 = CSIDL_PROFILE, folder profil Windows

REPO=anugrahsejahtera/Telisik
AKUN=anugrahsejahtera
# Git for Windows dulu: login akun usaha tersimpan di Git Credential Manager miliknya
GIT="/c/Program Files/Git/cmd/git.exe"; [ -x "$GIT" ] || GIT=git
GH=$(command -v gh || echo "/c/Program Files/GitHub CLI/gh.exe")
ISCC="/c/Program Files (x86)/Inno Setup 6/ISCC.exe"
VERSI=$(sed -n '/^\[workspace.package\]/,/^\[/ s/^version = "\(.*\)"/\1/p' rust/Cargo.toml)
[ -n "$VERSI" ] || { echo "Versi tidak ditemukan di rust/Cargo.toml"; exit 1; }
TAG=v$VERSI

echo "== Periksa sebelum rilis $TAG"
[ -z "$("$GIT" status --porcelain --ignore-submodules=dirty)" ] || { echo "Ada perubahan belum di-commit. Commit dulu."; exit 1; }
if "$GIT" rev-parse -q --verify "refs/tags/$TAG" >/dev/null; then
    echo "Tag $TAG sudah ada. Naikkan versi di rust/Cargo.toml dulu."; exit 1
fi
[ -x "$ISCC" ] || { echo "Inno Setup 6 tidak ditemukan: $ISCC"; exit 1; }

./rust/paket.sh
ZIP=dist/TELISIK-$VERSI.zip
SETUP=dist/TELISIK-$VERSI-setup.exe
[ -f "$ZIP" ] && [ -f "$SETUP" ] || { echo "GAGAL: $ZIP atau $SETUP tidak ada"; exit 1; }

echo "== Tag dan push"
"$GIT" push origin main
"$GIT" tag -a "$TAG" -m "TELISIK $VERSI"
"$GIT" push origin "$TAG"

echo "== GitHub Release"
# Token akun usaha diambil dari Git Credential Manager (login saat push pertama); tidak dicetak dan tidak disimpan
GH_TOKEN=$(printf 'protocol=https\nhost=github.com\nusername=%s\n\n' "$AKUN" | "$GIT" credential fill | sed -n 's/^password=//p')
[ -n "$GH_TOKEN" ] || { echo "Token $AKUN tidak ditemukan di Git Credential Manager."; exit 1; }
export GH_TOKEN
"$GH" release create "$TAG" "$ZIP" "$SETUP" --repo "$REPO" --title "TELISIK $VERSI" --generate-notes \
    --notes "TELISIK versi Rust. telisik.exe bebas GPL; telisik-dwg.exe (GPL v2) ikut sebagai program terpisah beserta sumbernya. Lihat LISENSI.txt."
echo "SELESAI: https://github.com/$REPO/releases/tag/$TAG"
