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
    void twelveApps()
    {
        QStringList names;
        for (const auto &a : m_native->apps()) {
            names << a.name;
            QVERIFY(!a.id.isEmpty() && !a.executable.isEmpty() && a.desktopId == a.package + ".desktop"_L1);
            QCOMPARE(a.repository, "https://github.com/PerspicioOS/"_L1 + a.package);
        }
        QCOMPARE(names, (QStringList{u"Fine"_s, u"Vox"_s, u"PImage"_s, u"PText"_s, u"PMedia"_s, u"PPDF"_s, u"PShot"_s,
                                     u"PCalc"_s, u"PZip"_s, u"Pulse"_s, u"PConfig"_s, u"PStore"_s}));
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
    void nothingIsAvailableWithoutTheRepository()
    {
        install({});
        for (const auto &a : m_native->apps())
            QVERIFY(!m_native->state(a, *m_db, m_repo).value(u"available"_s).toBool());
    }
};
QTEST_GUILESS_MAIN(TestNative)
#include "tst_native.moc"
