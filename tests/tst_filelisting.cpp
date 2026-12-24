// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "core/filelisting.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

// Seletor de arquivos: o que aparece em cada pasta e os locais
class TestFileListing : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;

    void touch(const QString &name)
    {
        QFile f(m_dir.filePath(name));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("x");
    }
    static QStringList names(const QList<FileListing::Item> &items)
    {
        QStringList out;
        for (const auto &i : items)
            out << i.name;
        return out;
    }

private slots:
    void initTestCase()
    {
        for (const char *n : {"App 10.AppImage", "App 2.AppImage", "b.appimage", "notas.txt", ".oculto.AppImage"})
            touch(QString::fromUtf8(n));
        QDir(m_dir.path()).mkdir(u"Zeta"_s);
        QDir(m_dir.path()).mkdir(u"alfa"_s);
        QDir(m_dir.path()).mkdir(u".escondida"_s);
    }
    void foldersFirstNaturalOrder()
    {
        bool readable = false;
        const auto items = FileListing::list(m_dir.path(), false, &readable);
        QVERIFY(readable);
        QCOMPARE(names(items), (QStringList{u"alfa"_s, u"Zeta"_s, u"App 2.AppImage"_s, u"App 10.AppImage"_s,
                                            u"b.appimage"_s, u"notas.txt"_s}));
        QVERIFY(items.first().dir);
        QCOMPARE(items.at(2).size, 1);
    }
    void onlyAppImages()
    {
        QCOMPARE(names(FileListing::list(m_dir.path(), true)),
                 (QStringList{u"alfa"_s, u"Zeta"_s, u"App 2.AppImage"_s, u"App 10.AppImage"_s, u"b.appimage"_s}));
    }
    void missingFolder()
    {
        bool readable = true;
        QVERIFY(FileListing::list(m_dir.filePath(u"não existe"_s), true, &readable).isEmpty());
        QVERIFY(!readable);
    }
    void places()
    {
        const auto list = FileListing::places(m_dir.path(), m_dir.filePath(u"alfa"_s));
        QVERIFY(list.size() >= 3);
        QCOMPARE(list.at(0).kind, u"home"_s);
        QCOMPARE(list.at(1).kind, u"downloads"_s);
        QCOMPARE(list.at(2).path, u"/"_s);
        for (const auto &p : list)
            QVERIFY(p.kind != u"device"_s || FileListing::isExternalMount(p.path, u"/dev/x"_s));
        // Downloads que não existe não aparece
        QCOMPARE(FileListing::places(m_dir.path(), m_dir.filePath(u"nada"_s)).at(1).kind, u"root"_s);
    }
    void externalMounts()
    {
        QVERIFY(FileListing::isExternalMount(u"/media/ana/PENDRIVE"_s, u"/dev/sdb1"_s));
        QVERIFY(FileListing::isExternalMount(u"/run/media/ana/HD"_s, u"/dev/sdc1"_s));
        QVERIFY(!FileListing::isExternalMount(u"/"_s, u"/dev/sda2"_s));
        QVERIFY(!FileListing::isExternalMount(u"/home"_s, u"/dev/sda3"_s));
        QVERIFY(!FileListing::isExternalMount(u"/media/ana/rede"_s, u"servidor:/compartilhado"_s));
    }
};
QTEST_GUILESS_MAIN(TestFileListing)
#include "tst_filelisting.moc"
