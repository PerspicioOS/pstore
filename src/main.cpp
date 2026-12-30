// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include <QCommandLineParser>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QLibraryInfo>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTextStream>
#include <QTimer>
#include <QTranslator>

#include <unistd.h>

#include "app/appimages.h"
#include "app/application.h"
#include "app/glyphprovider.h"
#include "app/iconprovider.h"
#include "app/network.h"
#include "app/settings.h"
#include "app/singleinstance.h"
#include "app/store.h"
#include "core/appimagelibrary.h"

using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
    QString importPath, runId, appKey;
    {
        // Linha de comando sem interface: --help e --version funcionam sem tela
        QCoreApplication core(argc, argv);
        core.setApplicationName(u"PStore"_s);
        core.setApplicationVersion(QStringLiteral(PSTORE_VERSION));
        QCommandLineParser parser;
        parser.setApplicationDescription(u"PStore - loja de aplicativos do Perspicio OS\nYour apps. Your choice."_s);
        const QCommandLineOption help = parser.addHelpOption();
        const QCommandLineOption version = parser.addVersionOption();
        const QCommandLineOption run(u"run-appimage"_s, u"Abre um AppImage já importado (usado pelo menu de aplicativos)."_s, u"id"_s);
        const QCommandLineOption show(u"app"_s, u"Abre a página de um aplicativo do catálogo."_s, u"identificador"_s);
        parser.addOptions({run, show});
        parser.addPositionalArgument(u"arquivo"_s, u"Arquivo AppImage local para importar."_s, u"[arquivo]"_s);
        if (!parser.parse(core.arguments())) {
            QTextStream(stderr) << parser.errorText() << "\nUse pstore --help para ver as opções.\n";
            return 2;
        }
        if (parser.isSet(help))
            parser.showHelp(0);
        if (parser.isSet(version))
            parser.showVersion();
        if (::geteuid() == 0) {
            QTextStream(stderr) << "A PStore não deve ser aberta como administrador (root). A senha é pedida só quando for necessária.\n";
            return 1;
        }
        runId = parser.value(run);
        appKey = CatalogDb::normalizeId(parser.value(show).trimmed().left(256));
        if (!parser.positionalArguments().isEmpty()) {
            importPath = QFileInfo(parser.positionalArguments().first()).absoluteFilePath();
            if (!QFileInfo(importPath).isFile()) {
                QTextStream(stderr) << "pstore: «" << importPath << "» não existe.\n";
                return 1;
            }
        }
        // Pelo menu do sistema: se o arquivo ainda é o que o usuário confirmou, abre direto, sem
        // janela. Primeira vez ou arquivo alterado: segue para a janela, que pergunta.
        if (!runId.isEmpty()) {
            AppImageLibrary library(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation), QDir::homePath() + u"/Applications"_s);
            if (library.verify(runId) == AppImageLibrary::Check::Trusted && AppImageLibrary::launch(library.entry(runId).path))
                return 0;
        }
        if (SingleInstance::sendToRunning(importPath, runId, appKey))
            return 0;
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName(u"PStore"_s);
    app.setOrganizationName(u"Perspicio"_s);
    app.setApplicationDisplayName(u"PStore"_s);
    app.setApplicationVersion(QStringLiteral(PSTORE_VERSION));
    QGuiApplication::setDesktopFileName(u"pstore"_s);
    app.setWindowIcon(QIcon::fromTheme(u"pstore"_s, QIcon(u":/pstore/icons/pstore.svg"_s)));
    // Textos do próprio Qt (menus de contexto, mensagens de sistema) no idioma do sistema
    QTranslator qtTranslator;
    if (qtTranslator.load(QLocale(), u"qt"_s, u"_"_s, QLibraryInfo::path(QLibraryInfo::TranslationsPath))
        || qtTranslator.load(QLocale(), u"qtbase"_s, u"_"_s, QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app.installTranslator(&qtTranslator);
    QQuickStyle::setStyle(u"Basic"_s);
    if (QIcon::themeName().isEmpty() || QIcon::themeName() == "hicolor"_L1)
        QIcon::setThemeName(u"breeze"_s);
    QIcon::setFallbackThemeName(u"hicolor"_s);

    Settings settings(nullptr);
    Store store(QStandardPaths::writableLocation(QStandardPaths::CacheLocation), nullptr);
    AppImages appImages(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation), QDir::homePath() + u"/Applications"_s, nullptr);
    App pstore(nullptr);
    // AppImages importados, substituídos ou removidos: pesquisa e fichas acompanham
    QObject::connect(&appImages, &AppImages::changed, &store, &Store::applyExtras);

    SingleInstance instance;
    instance.listen();
    QObject::connect(&instance, &SingleInstance::requested, &app, [&](const QString &path, const QString &id, const QString &key) {
        pstore.raiseMainWindow();
        if (!path.isEmpty())
            emit pstore.importRequested(path);
        if (!id.isEmpty())
            emit pstore.runAppImageRequested(id);
        if (!key.isEmpty())
            emit pstore.showAppRequested(key);
    });

    ImageNetworkFactory network(App::imageCacheDir());
    QQmlApplicationEngine qml;
    qml.setNetworkAccessManagerFactory(&network);
    qml.addImageProvider(u"icon"_s, new IconProvider);
    qml.addImageProvider(u"glyph"_s, new GlyphProvider);
    pstore.setEngine(&qml);
    qml.loadFromModule("PStore", "Main");
    if (qml.rootObjects().isEmpty())
        return 1;
    auto *window = qobject_cast<QQuickWindow *>(qml.rootObjects().constFirst());
    pstore.setMainWindow(window);

    // O trabalho em segundo plano só começa depois que a janela já apareceu
    QObject::connect(window, &QQuickWindow::frameSwapped, &app, [&] {
        if (qEnvironmentVariableIsSet("PSTORE_BENCH")) {
            QTextStream(stdout) << "PROBE " << QDateTime::currentMSecsSinceEpoch() << Qt::endl;
        }
        QTimer::singleShot(150, &store, &Store::startUp);
        QTimer::singleShot(4000, &appImages, &AppImages::completeMetadata);
        if (!importPath.isEmpty())
            emit pstore.importRequested(importPath);
        if (!runId.isEmpty())
            emit pstore.runAppImageRequested(runId);
        if (!appKey.isEmpty())
            emit pstore.showAppRequested(appKey);
    }, Qt::ConnectionType(Qt::QueuedConnection | Qt::SingleShotConnection));

    return app.exec();
}
