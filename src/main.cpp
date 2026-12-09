// TELISIK — penampil dan pengukur gambar DWG/DXF
#include "jendela_utama.h"

#include <QApplication>
#include <QFileInfo>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("Firdaus Dabamona"));
    QApplication::setApplicationName(QStringLiteral("TELISIK"));
    QApplication::setApplicationVersion(QStringLiteral(TELISIK_VERSI));

    // Tombol dialog standar Qt (OK, Batal, Ya, Tidak) dalam bahasa Indonesia bila tersedia
    QTranslator terjemahQt;
    const QLocale id(QLocale::Indonesian, QLocale::Indonesia);
    if (terjemahQt.load(id, QStringLiteral("qtbase"), QStringLiteral("_"),
                        QLibraryInfo::path(QLibraryInfo::TranslationsPath))
        || terjemahQt.load(id, QStringLiteral("qtbase"), QStringLiteral("_"),
                           QApplication::applicationDirPath() + QStringLiteral("/translations")))
        QApplication::installTranslator(&terjemahQt);

    JendelaUtama jendela;
    jendela.show();

    // Berkas dari baris perintah atau "Buka dengan" di Windows Explorer
    const QStringList arg = QApplication::arguments();
    if (arg.size() > 1 && QFileInfo::exists(arg.at(1)))
        jendela.bukaBerkas(arg.at(1));

    return app.exec();
}
