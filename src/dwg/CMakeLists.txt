# telisik-dwg — pengubah DWG ke DXF (GPL v2, memakai libdxfrw)
# Bisa dibangun sendiri dari paket sumber (folder src/dwg, third_party/libdxfrw,
# patches) atau sebagai bagian dari CMakeLists TELISIK.
cmake_minimum_required(VERSION 3.21)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(telisik_dwg LANGUAGES C CXX)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    if(NOT CMAKE_BUILD_TYPE)
        set(CMAKE_BUILD_TYPE Release)
    endif()
endif()

# libdxfrw dibangun sebagai pustaka statis tanpa -Werror agar tahan beda kompiler
set(LIBDXFRW_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/libdxfrw)
include(${LIBDXFRW_DIR}/libdxfrw_sources.cmake)
add_library(dxfrw_telisik STATIC ${LIBDXFRW_SOURCES})
target_include_directories(dxfrw_telisik PUBLIC ${LIBDXFRW_DIR}/src)

# Konverter dari contoh libdxfrw (dwg2dxf)
add_library(dxfrw_konversi STATIC ${LIBDXFRW_DIR}/dwg2dxf/dx_iface.cpp)
target_include_directories(dxfrw_konversi PUBLIC ${LIBDXFRW_DIR}/src ${LIBDXFRW_DIR}/dwg2dxf)
target_link_libraries(dxfrw_konversi PUBLIC dxfrw_telisik)

foreach(t dxfrw_telisik dxfrw_konversi)
    if(MSVC)
        target_compile_options(${t} PRIVATE /W0 /bigobj)
    else()
        target_compile_options(${t} PRIVATE -w)
        if(MINGW)
            target_compile_options(${t} PRIVATE -Wa,-mbig-obj)
        endif()
    endif()
endforeach()

add_executable(telisik-dwg telisik_dwg.cpp)
target_link_libraries(telisik-dwg PRIVATE dxfrw_konversi)
if(MINGW)
    # Runtime MinGW ditautkan statis: telisik-dwg.exe berdiri sendiri tanpa DLL tambahan
    target_link_options(telisik-dwg PRIVATE -static)
endif()
# Diletakkan di samping telisik.exe agar ditemukan saat dipanggil
set_target_properties(telisik-dwg PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
