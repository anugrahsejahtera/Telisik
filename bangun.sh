#!/bin/bash
# Membangun TELISIK dengan toolchain MSYS2 UCRT64
export PATH=/ucrt64/bin:$PATH
GIT="/c/Program Files/Git/cmd/git.exe"
cd "/c/Users/A C E R/telisik" || exit 1
LOG=build/bangun.log
mkdir -p build
{
  echo "== Patch libdxfrw $(date)"
  for p in patches/*.patch; do
    if "$GIT" -C third_party/libdxfrw apply --check "../../$p" 2>/dev/null; then
      "$GIT" -C third_party/libdxfrw apply "../../$p" && echo "diterapkan: $p"
    else
      echo "sudah/ tidak berlaku: $p"
    fi
  done
  echo "== Konfigurasi"
  cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && \
  echo "== Kompilasi" && \
  cmake --build build -j "$(nproc)"
  echo "SELESAI_KODE=$?"
} > "$LOG" 2>&1
