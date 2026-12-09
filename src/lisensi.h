// TELISIK — lisensi berbasis nomor mesin
//
// Alur: aplikasi menampilkan Nomor Mesin -> pembeli mengirimkannya ke penjual ->
// penjual menerbitkan serial dengan alat telisik-kunci (kunci privat hanya di
// komputer penjual) -> pembeli memasukkan serial -> aplikasi memeriksa tanda
// tangan EdDSA serial dengan kunci publik yang tertanam di aplikasi.
#pragma once

#include <QByteArray>
#include <QString>

namespace lisensi {

// Nomor mesin komputer ini, mis. "TLSK-7F3A-92C1-0B4E-55D0"
QString nomorMesin();

// Menormalkan tulisan nomor mesin (huruf besar, buang spasi). Mengembalikan
// 16 digit heksadesimal tanpa awalan, atau kosong bila tidak sah.
QString intiNomorMesin(const QString &nomor);

// Pesan yang ditandatangani untuk satu nomor mesin
QByteArray pesanTandaTangan(const QString &intiNomor);

// Pengodean serial (Base32 Crockford, dikelompokkan per 8 huruf, awalan "T1-")
QString kodekanSerial(const QByteArray &tandaTangan64);
QByteArray dekodekanSerial(const QString &serial);   // kosong bila tidak sah

// Memeriksa serial untuk nomor mesin tertentu dengan kunci publik tertanam
bool periksaSerial(const QString &serial, const QString &nomorMesin);

// Serial yang tersimpan di komputer ini (registri pengguna)
QString serialTersimpan();
bool simpanSerial(const QString &serial);   // false bila serial tidak cocok
void hapusSerial();

// true bila serial tersimpan sah untuk komputer ini
bool aktif();

// true bila aplikasi masih memakai kunci publik sementara (belum dibuat pasangan kunci)
bool kunciSementara();

// Pesan baku untuk fitur yang terkunci
QString pesanTerkunci(const QString &fitur);

} // namespace lisensi
