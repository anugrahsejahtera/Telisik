#include "ikon.h"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

#include <cmath>
#include <tuple>

namespace {

const QColor UTAMA(0x0F, 0x76, 0x6E);   // teal
const QColor AKSEN(0xD9, 0x77, 0x06);   // jingga sawo
const QColor ABU(0x5B, 0x6B, 0x70);

QPixmap gambar(const QString &k, int u)
{
    QPixmap px(u, u);
    px.fill(Qt::transparent);
    QPainter p(&px);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(u / 32.0, u / 32.0);
    QPen pen(UTAMA, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    QPen aksen(AKSEN, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    QPen tipis(ABU, 1.4, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    auto titik = [&](double x, double y) {
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(AKSEN);
        p.drawEllipse(QPointF(x, y), 2.6, 2.6);
        p.restore();
    };
    auto panahDimensi = [&](QPointF a, QPointF b) {
        p.drawLine(a, b);
        const QPointF d = (b - a) / std::hypot(b.x() - a.x(), b.y() - a.y());
        const QPointF n(-d.y(), d.x());
        p.drawLine(a, a + d * 4 + n * 2.5);
        p.drawLine(a, a + d * 4 - n * 2.5);
        p.drawLine(b, b - d * 4 + n * 2.5);
        p.drawLine(b, b - d * 4 - n * 2.5);
    };

    if (k == "buka") {
        p.drawPath([] { QPainterPath j; j.moveTo(4, 9); j.lineTo(12, 9); j.lineTo(14, 12); j.lineTo(27, 12);
                        j.lineTo(27, 26); j.lineTo(4, 26); j.closeSubpath(); return j; }());
        p.setPen(aksen);
        p.drawLine(QPointF(9, 19), QPointF(22, 19));
    } else if (k == "simpan" || k == "simpanSebagai") {
        p.drawPath([] { QPainterPath j; j.moveTo(5, 5); j.lineTo(23, 5); j.lineTo(27, 9); j.lineTo(27, 27);
                        j.lineTo(5, 27); j.closeSubpath(); return j; }());
        p.drawRect(QRectF(10, 5, 11, 7));
        p.setPen(aksen);
        p.drawRect(QRectF(9, 17, 14, 10));
        if (k == "simpanSebagai") {
            p.setPen(QPen(AKSEN, 2.6, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(17, 29), QPointF(29, 17));
        }
    } else if (k == "urungkan" || k == "ulangi") {
        if (k == "ulangi") {
            p.translate(32, 0);
            p.scale(-1, 1);
        }
        QPainterPath j;
        j.moveTo(9, 13);
        j.lineTo(20, 13);
        j.cubicTo(29, 13, 29, 26, 20, 26);
        j.lineTo(13, 26);
        p.drawPath(j);
        p.setPen(aksen);
        p.drawLine(QPointF(9, 13), QPointF(14, 8));
        p.drawLine(QPointF(9, 13), QPointF(14, 18));
    } else if (k == "keluar") {
        p.drawRect(QRectF(5, 5, 14, 22));
        p.setPen(aksen);
        p.drawLine(QPointF(14, 16), QPointF(28, 16));
        p.drawLine(QPointF(24, 12), QPointF(28, 16));
        p.drawLine(QPointF(24, 20), QPointF(28, 16));
    } else if (k == "png") {
        p.drawRect(QRectF(4, 6, 24, 20));
        p.setPen(aksen);
        p.drawPolyline(QPolygonF({QPointF(6, 23), QPointF(13, 15), QPointF(18, 20), QPointF(22, 16), QPointF(26, 21)}));
        titik(22, 11);
    } else if (k == "garis") {
        p.drawLine(QPointF(6, 26), QPointF(26, 6));
        titik(6, 26); titik(26, 6);
    } else if (k == "pline") {
        p.drawPolyline(QPolygonF({QPointF(4, 24), QPointF(12, 8), QPointF(20, 22), QPointF(28, 8)}));
        titik(4, 24); titik(28, 8);
    } else if (k == "persegi") {
        p.drawRect(QRectF(5, 8, 22, 16));
        titik(5, 24); titik(27, 8);
    } else if (k == "lingkaran") {
        p.drawEllipse(QPointF(16, 16), 11, 11);
        titik(16, 16);
    } else if (k == "busur") {
        p.drawArc(QRectF(5, 7, 22, 22), 20 * 16, 140 * 16);
        titik(26, 14); titik(6, 14);
    } else if (k == "elips") {
        p.drawEllipse(QPointF(16, 16), 12, 7);
    } else if (k == "awan") {
        for (int i = 0; i < 4; ++i)
            p.drawArc(QRectF(4 + i * 6, 6, 7, 7), 0, 180 * 16);
        for (int i = 0; i < 4; ++i)
            p.drawArc(QRectF(4 + i * 6, 20, 7, 7), 180 * 16, 180 * 16);
        p.drawArc(QRectF(1, 10, 7, 13), 90 * 16, 180 * 16);
        p.drawArc(QRectF(25, 10, 7, 13), -90 * 16, 180 * 16);
    } else if (k == "bebas") {
        QPainterPath j;
        j.moveTo(4, 22);
        j.cubicTo(8, 6, 14, 28, 18, 14);
        j.cubicTo(21, 6, 26, 20, 28, 10);
        p.drawPath(j);
    } else if (k == "pindah") {
        p.drawLine(QPointF(16, 4), QPointF(16, 28));
        p.drawLine(QPointF(4, 16), QPointF(28, 16));
        for (auto [a, b, c] : {std::tuple{QPointF(16, 4), QPointF(12, 8), QPointF(20, 8)},
                               std::tuple{QPointF(16, 28), QPointF(12, 24), QPointF(20, 24)},
                               std::tuple{QPointF(4, 16), QPointF(8, 12), QPointF(8, 20)},
                               std::tuple{QPointF(28, 16), QPointF(24, 12), QPointF(24, 20)}}) {
            p.drawLine(a, b);
            p.drawLine(a, c);
        }
    } else if (k == "putar") {
        p.drawArc(QRectF(6, 6, 20, 20), 60 * 16, 270 * 16);
        p.setPen(aksen);
        p.drawLine(QPointF(21, 7), QPointF(22, 2));
        p.drawLine(QPointF(21, 7), QPointF(26, 8));
    } else if (k == "salin") {
        p.drawRect(QRectF(5, 5, 15, 15));
        p.setPen(aksen);
        p.drawRect(QRectF(12, 12, 15, 15));
    } else if (k == "tempel") {
        p.drawRect(QRectF(7, 6, 18, 22));
        p.drawRect(QRectF(12, 3, 8, 5));
        p.setPen(aksen);
        p.drawLine(QPointF(11, 15), QPointF(21, 15));
        p.drawLine(QPointF(11, 20), QPointF(21, 20));
    } else if (k == "skala") {
        p.drawRect(QRectF(4, 16, 12, 12));
        p.setPen(aksen);
        p.drawRect(QRectF(4, 4, 24, 24));
        p.drawLine(QPointF(16, 16), QPointF(26, 6));
    } else if (k == "cermin") {
        p.setPen(tipis);
        p.drawLine(QPointF(16, 3), QPointF(16, 29));
        p.setPen(pen);
        p.drawPolygon(QPolygonF({QPointF(13, 8), QPointF(13, 24), QPointF(4, 24)}));
        p.setPen(aksen);
        p.drawPolygon(QPolygonF({QPointF(19, 8), QPointF(19, 24), QPointF(28, 24)}));
    } else if (k == "hapus") {
        p.drawRect(QRectF(8, 9, 16, 19));
        p.drawLine(QPointF(5, 9), QPointF(27, 9));
        p.drawLine(QPointF(13, 5), QPointF(19, 5));
        p.setPen(aksen);
        p.drawLine(QPointF(13, 14), QPointF(13, 23));
        p.drawLine(QPointF(19, 14), QPointF(19, 23));
    } else if (k == "bersihkan") {
        p.drawLine(QPointF(22, 4), QPointF(14, 18));
        p.setPen(aksen);
        p.drawPolygon(QPolygonF({QPointF(10, 17), QPointF(18, 21), QPointF(14, 28), QPointF(4, 25)}));
    } else if (k == "properti") {
        p.drawRect(QRectF(5, 4, 22, 24));
        for (int i = 0; i < 4; ++i) {
            p.setPen(pen);
            p.drawLine(QPointF(9, 10 + i * 5), QPointF(14, 10 + i * 5));
            p.setPen(aksen);
            p.drawLine(QPointF(17, 10 + i * 5), QPointF(23, 10 + i * 5));
        }
    } else if (k == "pilih") {
        QPainterPath j;
        j.moveTo(8, 4); j.lineTo(8, 25); j.lineTo(13, 20); j.lineTo(17, 28);
        j.lineTo(20, 26); j.lineTo(16, 19); j.lineTo(23, 19); j.closeSubpath();
        p.drawPath(j);
    } else if (k == "linear") {
        p.setPen(tipis);
        p.drawLine(QPointF(6, 26), QPointF(6, 10));
        p.drawLine(QPointF(26, 26), QPointF(26, 10));
        p.setPen(aksen);
        panahDimensi(QPointF(6, 13), QPointF(26, 13));
        p.setPen(pen);
        p.drawLine(QPointF(6, 26), QPointF(26, 22));
    } else if (k == "sejajar") {
        p.setPen(pen);
        p.drawLine(QPointF(5, 26), QPointF(24, 11));
        p.setPen(aksen);
        panahDimensi(QPointF(9, 20), QPointF(26, 6));
    } else if (k == "luas") {
        QColor isi = AKSEN;
        isi.setAlpha(70);
        p.setBrush(isi);
        p.drawPolygon(QPolygonF({QPointF(5, 24), QPointF(9, 7), QPointF(24, 5), QPointF(27, 20), QPointF(16, 27)}));
        titik(5, 24); titik(9, 7); titik(24, 5); titik(27, 20); titik(16, 27);
    } else if (k == "luasObjek") {
        QColor isi = AKSEN;
        isi.setAlpha(70);
        p.setBrush(isi);
        p.drawRoundedRect(QRectF(5, 7, 22, 18), 4, 4);
        p.setPen(QPen(ABU, 1.6));
        p.drawLine(QPointF(10, 13), QPointF(22, 13));
        p.drawLine(QPointF(10, 19), QPointF(18, 19));
    } else if (k == "koordinat") {
        p.setPen(tipis);
        p.drawLine(QPointF(4, 28), QPointF(4, 4));
        p.drawLine(QPointF(4, 28), QPointF(28, 28));
        p.drawLine(QPointF(4, 12), QPointF(20, 12));
        p.drawLine(QPointF(20, 12), QPointF(20, 28));
        p.setPen(pen);
        p.drawLine(QPointF(4, 4), QPointF(1.5, 8));
        p.drawLine(QPointF(4, 4), QPointF(6.5, 8));
        titik(20, 12);
    } else if (k == "jari") {
        p.drawEllipse(QPointF(16, 16), 11, 11);
        p.setPen(aksen);
        p.drawLine(QPointF(16, 16), QPointF(24, 8));
        p.drawLine(QPointF(24, 8), QPointF(19, 9));
        p.drawLine(QPointF(24, 8), QPointF(23, 13));
        titik(16, 16);
    } else if (k == "diameter") {
        p.drawEllipse(QPointF(16, 16), 11, 11);
        p.setPen(aksen);
        panahDimensi(QPointF(8.5, 23.5), QPointF(23.5, 8.5));
    } else if (k == "sudut") {
        p.drawLine(QPointF(5, 26), QPointF(28, 26));
        p.drawLine(QPointF(5, 26), QPointF(22, 6));
        p.setPen(aksen);
        p.drawArc(QRectF(-7, 14, 24, 24), 0, 50 * 16);
    } else if (k == "panjangBusur") {
        p.drawArc(QRectF(4, 8, 24, 24), 20 * 16, 140 * 16);
        p.setPen(aksen);
        p.drawArc(QRectF(0, 3, 32, 32), 25 * 16, 130 * 16);
    } else if (k == "editIsi") {
        p.setPen(aksen);
        panahDimensi(QPointF(4, 22), QPointF(28, 22));
        p.setPen(pen);
        p.drawText(QRectF(4, 2, 24, 16), Qt::AlignCenter, QStringLiteral("123"));
    } else if (k == "tampilDimensi") {
        p.setPen(aksen);
        panahDimensi(QPointF(4, 26), QPointF(28, 26));
        p.setPen(pen);
        QPainterPath j;
        j.moveTo(3, 12);
        j.quadTo(16, 0, 29, 12);
        j.quadTo(16, 24, 3, 12);
        p.drawPath(j);
        p.drawEllipse(QPointF(16, 12), 3.5, 3.5);
    } else if (k == "labelSetel") {
        p.drawRect(QRectF(4, 8, 18, 12));
        p.setPen(aksen);
        p.drawEllipse(QPointF(24, 22), 5, 5);
        p.drawLine(QPointF(24, 14), QPointF(24, 16));
        p.drawLine(QPointF(24, 28), QPointF(24, 30));
        p.drawLine(QPointF(16, 22), QPointF(18, 22));
        p.drawLine(QPointF(30, 22), QPointF(32, 22));
    } else if (k == "mteks") {
        QFont f;
        f.setPixelSize(15);
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRectF(2, 2, 20, 18), Qt::AlignCenter, QStringLiteral("A"));
        p.setPen(QPen(ABU, 1.6));
        for (int i = 0; i < 3; ++i)
            p.drawLine(QPointF(5, 21 + i * 3.5), QPointF(27 - i * 4, 21 + i * 3.5));
    } else if (k == "salinTeks") {
        QFont f;
        f.setPixelSize(10);
        f.setBold(true);
        p.setFont(f);
        p.drawRect(QRectF(3, 4, 15, 11));
        p.drawText(QRectF(3, 4, 15, 11), Qt::AlignCenter, QStringLiteral("1"));
        p.setPen(aksen);
        p.drawRect(QRectF(14, 17, 15, 11));
        p.drawText(QRectF(14, 17, 15, 11), Qt::AlignCenter, QStringLiteral("2"));
    } else if (k == "gayaTeks") {
        QFont f(QStringLiteral("Times New Roman"));
        f.setPixelSize(20);
        f.setItalic(true);
        p.setFont(f);
        p.drawText(QRectF(0, 0, 22, 26), Qt::AlignCenter, QStringLiteral("A"));
        p.setPen(aksen);
        p.drawText(QRectF(12, 6, 20, 26), Qt::AlignCenter, QStringLiteral("a"));
    } else if (k == "ekstrakTeks") {
        p.drawRect(QRectF(4, 4, 16, 22));
        p.setPen(QPen(ABU, 1.4));
        for (int i = 0; i < 4; ++i)
            p.drawLine(QPointF(7, 9 + i * 4.5), QPointF(17, 9 + i * 4.5));
        p.setPen(aksen);
        p.drawLine(QPointF(18, 20), QPointF(29, 20));
        p.drawLine(QPointF(25, 16), QPointF(29, 20));
        p.drawLine(QPointF(25, 24), QPointF(29, 20));
    } else if (k == "cariTeks") {
        p.drawEllipse(QPointF(13, 13), 8, 8);
        p.setPen(aksen);
        p.drawLine(QPointF(19, 19), QPointF(28, 28));
    } else if (k == "semua") {
        p.drawRect(QRectF(9, 9, 14, 14));
        p.setPen(aksen);
        for (auto [x, y, dx, dy] : {std::tuple{4, 4, 1, 1}, std::tuple{28, 4, -1, 1},
                                    std::tuple{4, 28, 1, -1}, std::tuple{28, 28, -1, -1}}) {
            p.drawLine(QPointF(x, y), QPointF(x + 6 * dx, y));
            p.drawLine(QPointF(x, y), QPointF(x, y + 6 * dy));
        }
    } else if (k == "perbesar" || k == "perkecil") {
        p.drawEllipse(QPointF(13, 13), 9, 9);
        p.drawLine(QPointF(20, 20), QPointF(28, 28));
        p.setPen(aksen);
        p.drawLine(QPointF(9, 13), QPointF(17, 13));
        if (k == "perbesar")
            p.drawLine(QPointF(13, 9), QPointF(13, 17));
    } else if (k == "gelap") {
        p.setBrush(QColor(0x1F, 0x29, 0x33));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(3, 6, 26, 20), 3, 3);
        p.setPen(QPen(QColor(0x5F, 0xD3, 0xC6), 2));
        p.drawLine(QPointF(7, 21), QPointF(25, 11));
        p.setPen(QPen(QColor(0xF5, 0x9E, 0x0B), 2));
        p.drawLine(QPointF(7, 12), QPointF(16, 21));
    } else if (k == "lapisan") {
        for (int i = 0; i < 3; ++i) {
            p.setPen(i == 0 ? aksen : pen);
            p.setBrush(QColor(255, 253, 247));
            p.drawPolygon(QPolygonF({QPointF(16, 4 + i * 6), QPointF(28, 10 + i * 6),
                                     QPointF(16, 16 + i * 6), QPointF(4, 10 + i * 6)}));
        }
    } else if (k == "tangkap") {
        p.drawRect(QRectF(9, 9, 14, 14));
        p.setPen(aksen);
        p.drawLine(QPointF(16, 2), QPointF(16, 30));
        p.drawLine(QPointF(2, 16), QPointF(30, 16));
    } else if (k == "hasilUkur") {
        p.drawRect(QRectF(4, 5, 24, 22));
        p.drawLine(QPointF(4, 11), QPointF(28, 11));
        p.setPen(aksen);
        p.drawLine(QPointF(8, 16), QPointF(24, 16));
        p.drawLine(QPointF(8, 21), QPointF(20, 21));
    } else if (k == "tentang") {
        p.drawEllipse(QPointF(16, 16), 12, 12);
        p.setPen(aksen);
        p.drawLine(QPointF(16, 14), QPointF(16, 23));
        titik(16, 9.5);
    } else if (k == "cetak") {
        // Printer: badan, kertas masuk, kertas keluar
        p.drawRect(QRectF(9, 4, 14, 8));
        p.drawRoundedRect(QRectF(4, 12, 24, 11), 2.5, 2.5);
        p.setPen(aksen);
        p.drawRect(QRectF(9, 19, 14, 9));
        p.drawLine(QPointF(12, 23), QPointF(20, 23));
        p.drawLine(QPointF(12, 26), QPointF(18, 26));
        titik(24, 16);
    } else if (k == "kunci") {
        // Gembok: lisensi / aktivasi
        p.drawRoundedRect(QRectF(7, 14, 18, 14), 2.5, 2.5);
        p.drawArc(QRectF(10, 5, 12, 16), 0, 180 * 16);
        p.drawLine(QPointF(10, 13), QPointF(10, 14));
        p.drawLine(QPointF(22, 13), QPointF(22, 14));
        p.setPen(aksen);
        p.drawLine(QPointF(16, 20), QPointF(16, 23.5));
        titik(16, 19.5);
    } else if (k == "pintasan") {
        p.drawRoundedRect(QRectF(3, 9, 26, 15), 3, 3);
        p.setPen(QPen(AKSEN, 2.6, Qt::SolidLine, Qt::RoundCap));
        for (int i = 0; i < 5; ++i)
            p.drawPoint(QPointF(8 + i * 4, 14));
        p.drawLine(QPointF(10, 19.5), QPointF(22, 19.5));
    } else if (k == "aplikasi") {
        // Logo TELISIK: kaca pembesar di atas denah
        p.setBrush(UTAMA);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(1, 1, 30, 30), 6, 6);
        p.setPen(QPen(QColor(255, 253, 247), 1.6));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(6, 6, 15, 15));
        p.drawLine(QPointF(13, 6), QPointF(13, 13));
        p.drawLine(QPointF(6, 13), QPointF(13, 13));
        p.setPen(QPen(QColor(0xF5, 0x9E, 0x0B), 2.6, Qt::SolidLine, Qt::RoundCap));
        p.drawEllipse(QPointF(19, 19), 6, 6);
        p.drawLine(QPointF(23.5, 23.5), QPointF(28, 28));
    } else {
        p.drawRect(QRectF(6, 6, 20, 20));
    }
    return px;
}

} // namespace

QIcon ikonTelisik(const QString &kode)
{
    QIcon ikon;
    for (int u : {16, 24, 32, 48, 64})
        ikon.addPixmap(gambar(kode, u));
    return ikon;
}
