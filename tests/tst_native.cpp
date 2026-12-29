// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "core/backendprocess.h"
#include "core/nativecatalog.h"
#include "core/packagekit.h"

#include <QFile>
#include <QJsonArray>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestNative : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    std::unique_ptr<CatalogDb> m_db;
    std::unique_ptr<NativeCatalog> m_native;
    NativeCatalog::RepoPackages m_repo;

    void install(const QList<QStringList> &packages)
    {
        QJsonArray deb;
        for (const QStringList &p : packages)
            deb.append(QJsonArray{p.at(0), p.at(1), p.at(2)});
        QVERIFY(m_db->setInstalled({{u"deb"_s, deb}, {u"flatpak"_s, QJsonArray{}}, {u"desktop"_s, QJsonArray{}}}));
    }
    QVariantMap app(const QString &package) const
    {
        for (const auto &a : m_native->apps())
            if (a.package == package)
                return m_native->state(a, *m_db, m_repo);
        return {};
    }

private slots:
    void initTestCase()
    {
        QFile f(QStringLiteral(TEST_DATA "/../../data/native.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray json = f.readAll();
        QVERIFY(!json.contains("0.1."));                   // nenhuma versão fixa
        m_native = std::make_unique<NativeCatalog>(json);

        QProcess p;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(u"PSTORE_SWCATALOG"_s, QStringLiteral(TEST_DATA "/swcatalog"));
        env.insert(u"XDG_DATA_HOME"_s, m_dir.path());
        env.insert(u"FLATPAK_SYSTEM_DIR"_s, m_dir.path() + u"/flatpak"_s);
        p.setProcessEnvironment(env);
        p.start(BackendProcess::executable(), {u"index"_s, m_dir.filePath(u"c.db"_s), u"pt_BR"_s});
        QVERIFY(p.waitForFinished());
        m_db = std::make_unique<CatalogDb>(m_dir.filePath(u"c.db"_s));
        QVERIFY(m_db->open());
    }
    void nativeApps()
    {
        QStringList names;
        for (const auto &a : m_native->apps()) {
            names << a.name;
            QVERIFY(!a.id.isEmpty() && !a.executable.isEmpty() && a.desktopId == a.package + ".desktop"_L1);
            QCOMPARE(a.repository, "https://github.com/PerspicioOS/"_L1 + a.package);
        }
        QCOMPARE(names, (QStringList{u"Fine"_s, u"Vox"_s, u"PImage"_s, u"PText"_s, u"PMedia"_s, u"PPDF"_s, u"PShot"_s,
                                     u"PEmoji"_s, u"PCalc"_s, u"PZip"_s, u"Pulse"_s, u"PConfig"_s, u"PStore"_s}));
    }
    void versionsComeFromThePackageManager()
    {
        install({{u"pimage"_s, u"0.1.2"_s, u"Perspicio OS <x>"_s}});
        QCOMPARE(app(u"pimage"_s).value(u"installedVersion"_s).toString(), u"0.1.2"_s);
        install({{u"pimage"_s, u"0.9"_s, u"Perspicio OS <x>"_s}});
        QCOMPARE(app(u"pimage"_s).value(u"installedVersion"_s).toString(), u"0.9"_s);
    }
    void formerPackage()
    {
        install({{u"textus"_s, u"0.1.0"_s, u"Perspicio OS <x>"_s}});
        QVariantMap a = app(u"ptext"_s);
        QVERIFY(a.value(u"installed"_s).toBool());
        QCOMPARE(a.value(u"desktopId"_s).toString(), u"textus.desktop"_s);
        install({{u"textus"_s, u"0.1.0"_s, u"Perspicio OS <x>"_s}, {u"ptext"_s, u"0.1.1"_s, u"Perspicio OS <x>"_s}});
        a = app(u"ptext"_s);
        QCOMPARE(a.value(u"installedVersion"_s).toString(), u"0.1.1"_s);
        QCOMPARE(a.value(u"desktopId"_s).toString(), u"ptext.desktop"_s);
    }
    void sameNameFromDebianIsNotNative()
    {
        install({{u"pulse"_s, u"9"_s, u"Debian Maintainers"_s}});
        QVERIFY(!app(u"pulse"_s).value(u"installed"_s).toBool());
    }
    // Listas como o APT as guarda para https://perspicioos.github.io/perspicio-apt (trixie, alpha, main)
    void aptLists()
    {
        QTemporaryDir lists;
        auto write = [&](const QString &name, const QByteArray &data) {
            QFile f(lists.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(data);
        };
        QCOMPARE(m_native->readAptLists(lists.path()).found, false);   // nada baixado ainda

        write(u"deb.debian.org_debian_dists_trixie_InRelease"_s,
              "-----BEGIN PGP SIGNED MESSAGE-----\nHash: SHA512\n\nOrigin: Debian\nSuite: stable\n\n-----BEGIN PGP SIGNATURE-----\n");
        write(u"deb.debian.org_debian_dists_trixie_main_binary-amd64_Packages"_s, "Package: pulse\nVersion: 9.9\n");
        QCOMPARE(m_native->readAptLists(lists.path()).found, false);   // outro Origin

        const QString prefix = u"perspicioos.github.io_perspicio-apt_dists_trixie_"_s;
        write(prefix + u"InRelease"_s,
              "-----BEGIN PGP SIGNED MESSAGE-----\nHash: SHA512\n\nOrigin: Perspicio OS\nLabel: Perspicio OS\n"
              "Suite: alpha\nCodename: trixie\nComponents: main\nSHA256:\n 0123 100 main/binary-amd64/Packages\n\n"
              "-----BEGIN PGP SIGNATURE-----\nabc\n-----END PGP SIGNATURE-----\n");
        write(prefix + u"main_binary-amd64_Packages"_s,
              "Package: pcalc\nVersion: 0.1.0\nArchitecture: amd64\n\nPackage: pulse\nVersion: 0.1.0\n\n");
        const NativeCatalog::AptIndex index = m_native->readAptLists(lists.path());
        QVERIFY(index.found);
        QVERIFY(index.lists(u"pcalc"_s, u"0.1.0"_s));
        QVERIFY(index.lists(u"pulse"_s, u"0.1.0"_s));
        QVERIFY(!index.lists(u"pulse"_s, u"9.9"_s));                  // versão do Debian não conta
    }
    void dynamicCatalog()
    {
        QTemporaryDir dir;
        QFile release(dir.filePath(u"repo_InRelease"_s));
        QVERIFY(release.open(QIODevice::WriteOnly));
        release.write("Origin: Perspicio OS\n");
        release.close();
        const QByteArray entry = "Version: 1\nDescription: Aplicativo de teste\n"
                                 " X-PStore-Name: ignorado\nX-PStore-Name: PNovo\n\n";
        QByteArray data;
        for (const QByteArray &pkg : QByteArray("fine iris ../bad pnovo pnovo").split(' '))
            data += "Package: " + pkg + "\n" + entry;
        data += "Package: base\nVersion: 1\nDescription: Base\n X-PStore-Name: falso\n";
        QFile packages(dir.filePath(u"repo_main_binary-amd64_Packages"_s));
        QVERIFY(packages.open(QIODevice::WriteOnly));
        packages.write(data);
        packages.close();
        auto read = [&] { return m_native->withIndex(m_native->readAptLists(dir.path())); };
        const auto catalog = read();
        QCOMPARE(catalog.apps().size(), m_native->apps().size() + 1);
        QCOMPARE(catalog.apps().first().name, u"Fine"_s);
        QCOMPARE(catalog.apps().last().desktopId, u"pnovo.desktop"_s);
        QCOMPARE(catalog.apps().last().name, u"PNovo"_s);
        QCOMPARE(catalog.apps().last().description, u"Aplicativo de teste"_s);
        if (QFile::exists(u"/usr/lib/apt/apt-helper"_s)) {
            QCOMPARE(QProcess::execute(u"gzip"_s, {packages.fileName()}), 0);
            QCOMPARE(read().packageNames(), catalog.packageNames());
        }
        QVERIFY(release.remove());
        QCOMPARE(read().packageNames(), m_native->packageNames());
    }
    void packageKitOrigin()
    {
        auto origin = [](const char *data) { PkPackage p; p.id = QString::fromLatin1("pcalc;0.1.0;amd64;") + QLatin1String(data); return p.origin(); };
        QCOMPARE(origin("perspicio_os-alpha-main"), u"perspicio_os-alpha-main"_s);
        QCOMPARE(origin("manual:perspicio_os-alpha-main"), u"perspicio_os-alpha-main"_s);
        QCOMPARE(origin("installed:perspicio_os-alpha-main"), u"perspicio_os-alpha-main"_s);
        QCOMPARE(origin("auto:local+perspicio_os-alpha-main"), u"perspicio_os-alpha-main"_s);
        QVERIFY(origin("manual:local").isEmpty());
        QVERIFY(m_native->isOfficialOrigin(origin("perspicio_os-alpha-main")));
        QVERIFY(!m_native->isOfficialOrigin(origin("debian-stable-main")));
    }
    // Licença do pacote instalado, do arquivo copyright do Debian (DEP-5)
    void installedLicense()
    {
        QTemporaryDir doc;
        QDir().mkpath(doc.filePath(u"pcalc"_s));
        QFile f(doc.filePath(u"pcalc/copyright"_s));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/\n\n"
                "Files: debian/*\nLicense: GPL-2+\n\nFiles: *\nCopyright: 2026 Perspicio OS\nLicense: MIT\n Permission is hereby granted\n");
        f.close();
        QCOMPARE(NativeCatalog::installedLicense(u"pcalc"_s, doc.path()), u"MIT"_s);
        QVERIFY(NativeCatalog::installedLicense(u"inexistente"_s, doc.path()).isEmpty());
        QVERIFY(NativeCatalog::installedLicense(u"../pcalc"_s, doc.path()).isEmpty());
    }
    // Catálogo AppStream do repositório: ícone, descrição e capturas antes de instalar, numa ficha só
    void appStreamBeforeInstalling()
    {
        QProcess p;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(u"PSTORE_SWCATALOG"_s, QStringLiteral(TEST_DATA "/swcatalog-nativo"));
        env.insert(u"XDG_DATA_HOME"_s, m_dir.path());
        env.insert(u"FLATPAK_SYSTEM_DIR"_s, m_dir.path() + u"/flatpak"_s);
        p.setProcessEnvironment(env);
        p.start(BackendProcess::executable(), {u"index"_s, m_dir.filePath(u"n.db"_s), u"pt_BR"_s});
        QVERIFY(p.waitForFinished());
        CatalogDb db(m_dir.filePath(u"n.db"_s));
        QVERIFY(db.open());

        const NativeCatalog::App app{u"pnovo"_s, u"PNovo"_s, u"org.perspicioos.pnovo"_s, u"pnovo"_s, u"pnovo.desktop"_s,
                                     u"Aplicativo de teste"_s, u"https://github.com/PerspicioOS/pnovo"_s, {}};
        const QString icon = m_native->state(app, db, {}).value(u"icon"_s).toString();
        QVERIFY2(icon.endsWith("/64x64/pnovo_pnovo.png"_L1), qPrintable(icon));
        QVERIFY(db.catalogIcon(u"pnovo"_s, u"debian"_s).isEmpty());        // só da origem oficial

        CatalogDb::Extra native;
        native.id = CatalogDb::kNativeBase;
        native.key = u"pnovo"_s;
        native.matchKeys = {native.key};
        native.name = app.name;
        native.format = u"deb"_s;
        native.ref = app.package;
        native.homepage = app.repository;
        native.fillOrigin = m_native->origin();
        QVERIFY(db.setExtras({native}, {}));
        QCOMPARE(db.count({}), 1);
        const QVariantList offers = db.details(db.appForRef(u"deb"_s, u"pnovo"_s).value(u"id"_s).toLongLong()).value(u"offers"_s).toList();
        QCOMPARE(offers.size(), 1);
        const QVariantMap offer = offers.first().toMap();
        QCOMPARE(offer.value(u"screenshots"_s).toStringList(), QStringList{u"https://exemplo.invalid/media/screenshots/pnovo/1-inicio.png"_s});
        QVERIFY(offer.value(u"description"_s).toString().contains(u"Em português."_s));
        QCOMPARE(offer.value(u"homepage"_s).toString(), app.repository);

        // Um pacote de outra origem com o mesmo nome não é o nativo: a oferta oficial fica à parte
        native.fillOrigin = u"outra_origem"_s;
        QVERIFY(db.setExtras({native}, {}));
        QCOMPARE(db.count({}), 2);
    }
    void nothingIsAvailableWithoutTheRepository()
    {
        install({});
        for (const auto &a : m_native->apps())
            QVERIFY(!m_native->state(a, *m_db, m_repo).value(u"available"_s).toBool());
    }
};
QTEST_GUILESS_MAIN(TestNative)
#include "tst_native.moc"
