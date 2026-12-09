# TELISIK — penampil dan pengukur gambar DWG/DXF
cmake_minimum_required(VERSION 3.21)
project(telisik VERSION 0.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets Concurrent PrintSupport)

# ---------------------------------------------------------------
# telisik-dwg — program terpisah pengubah DWG ke DXF (libdxfrw, lisensi GPL).
# Hanya program ini yang menautkan libdxfrw; telisik.exe dkk. memanggilnya
# sebagai proses lain dan membaca DXF hasilnya.
# ---------------------------------------------------------------
add_subdirectory(src/dwg)

find_package(Qt6 REQUIRED COMPONENTS Gui)

# ---------------------------------------------------------------
# Monocypher (tanda tangan EdDSA untuk serial, lisensi BSD-2/CC0)
# ---------------------------------------------------------------
add_library(monocypher STATIC third_party/monocypher/monocypher.c)
target_include_directories(monocypher PUBLIC ${CMAKE_SOURCE_DIR}/third_party/monocypher)

# ---------------------------------------------------------------
# Inti bersama (pembaca + penyusun) — dipakai aplikasi, MCP, dan alat cek
# ---------------------------------------------------------------
add_library(telisik_inti STATIC
    src/warna_aci.h
    src/warna_aci.cpp
    src/dokumen.h
    src/dokumen.cpp
    src/dxf_baca.h
    src/dxf_baca.cpp
    src/pembaca_dxf.h
    src/pembaca_dxf.cpp
    src/penyusun_adegan.h
    src/penyusun_adegan.cpp
    src/indeks_objek.h
    src/indeks_objek.cpp
    src/geometri.h
    src/geometri.cpp
    src/penyimpan_dxf.h
    src/penyimpan_dxf.cpp
    src/penyunting.h
    src/penyunting.cpp
    src/pembangun_entitas.h
    src/pembangun_entitas.cpp
    src/lisensi.h
    src/lisensi.cpp
    src/lisensi_kunci_publik.h
)
target_include_directories(telisik_inti PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(telisik_inti PUBLIC Qt6::Gui monocypher)
# Bukan tautan: hanya memastikan telisik-dwg.exe ikut dibangun bersama program pemakai inti
add_dependencies(telisik_inti telisik-dwg)

# ---------------------------------------------------------------
# Aplikasi
# ---------------------------------------------------------------
add_executable(telisik WIN32
    src/main.cpp
    src/kanvas.h
    src/kanvas.cpp
    src/jendela_utama.h
    src/jendela_utama.cpp
    src/ikon.h
    src/ikon.cpp
    src/cetak.h
    src/cetak.cpp
)
if(WIN32)
    # Ikon dan info versi Windows; versi diambil dari project(VERSION) di atas
    configure_file(res/telisik.rc.in ${CMAKE_BINARY_DIR}/telisik.rc @ONLY)
    target_sources(telisik PRIVATE ${CMAKE_BINARY_DIR}/telisik.rc)
endif()
target_link_libraries(telisik PRIVATE Qt6::Widgets Qt6::Concurrent Qt6::PrintSupport telisik_inti)
target_compile_definitions(telisik PRIVATE TELISIK_VERSI="${PROJECT_VERSION}")

# Alat diagnosis baris perintah
add_executable(telisik-cek src/alat/telisik_cek.cpp)
target_link_libraries(telisik-cek PRIVATE telisik_inti)

add_executable(telisik-uji-sunting src/alat/uji_sunting.cpp)
target_link_libraries(telisik-uji-sunting PRIVATE telisik_inti Qt6::Gui)

# Alat PENJUAL penerbit serial (jangan ikut dikirim ke pembeli)
add_executable(telisik-kunci src/alat/telisik_kunci.cpp)
target_link_libraries(telisik-kunci PRIVATE telisik_inti)

# Server MCP (stdio) untuk Claude
add_executable(telisik-mcp src/mcp/server_mcp.cpp)
target_link_libraries(telisik-mcp PRIVATE telisik_inti)
target_compile_definitions(telisik-mcp PRIVATE TELISIK_VERSI="${PROJECT_VERSION}")

# Uji Fase E2/E3 (alat pengembang)
add_executable(telisik-uji-e23 src/alat/uji_e23.cpp)
target_link_libraries(telisik-uji-e23 PRIVATE telisik_inti Qt6::Gui)

# Uji antarmuka (alat pengembang; hanya dibangun bila Qt Test tersedia)
find_package(Qt6 QUIET COMPONENTS Test)
if(Qt6Test_FOUND)
    add_executable(telisik-uji-gui src/alat/uji_gui.cpp src/kanvas.cpp src/cetak.cpp)
    target_link_libraries(telisik-uji-gui PRIVATE telisik_inti Qt6::Widgets Qt6::PrintSupport Qt6::Test)
endif()
