// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "core/appimagelibrary.h"

#include <QDir>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <elf.h>

using namespace Qt::StringLiterals;

// AppImages montados aqui: um cabeçalho ELF mínimo (que não executa) seguido de um SquashFS
class TestAppImages : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;

    static void write(const QString &path, const QByteArray &data)
    {
        QDir().mkpath(QFileInfo(path).path());
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(data);
    }
    QString make(const QString &file, const QByteArray &name, const QByteArray &version, bool hostileIcon = false)
    {
        const QString root = m_dir.filePath(u"src-"_s + file), fs = root + u".sqfs"_s, out = m_dir.filePath(file);
        write(root + u"/t.desktop"_s, "[Desktop Entry]\nName=" + name + "\nIcon=t\nExec=t\n" + (version.isEmpty() ? QByteArray() : "X-AppImage-Version=" + version + "\n")
                                      + "[Desktop Action x]\nName=Errado\n");
        if (hostileIcon) {
            QFile::link(u"/etc/passwd"_s, root + u"/t.png"_s);
            QFile::link(u"../../../../etc/hostname"_s, root + u"/.DirIcon"_s);
        } else {
            write(root + u"/usr/t.png"_s, QByteArray("\x89PNG\r\n\x1a\n", 8) + "dados");
            QFile::link(u"usr/t.png"_s, root + u"/t.png"_s);
        }
        QProcess::execute(u"mksquashfs"_s, {root, fs, u"-noappend"_s, u"-quiet"_s, u"-no-progress"_s});
        Elf64_Ehdr h = {};
        memcpy(h.e_ident, ELFMAG, SELFMAG);
        h.e_ident[EI_CLASS] = ELFCLASS64;
        h.e_ident[EI_DATA] = ELFDATA2LSB;
        h.e_ident[8] = 'A'; h.e_ident[9] = 'I'; h.e_ident[10] = 2;
        h.e_machine = EM_X86_64;
        h.e_shoff = sizeof h;
        h.e_shentsize = 64;
        h.e_shnum = 1;
        QFile s(fs);
        if (!s.open(QIODevice::ReadOnly))
            return {};
        write(out, QByteArray(reinterpret_cast<const char *>(&h), sizeof h) + QByteArray(64, '\0') + s.readAll());
        return out;
    }

private slots:
    void initTestCase()
    {
        if (QStandardPaths::findExecutable(u"mksquashfs"_s).isEmpty())
            QSKIP("squashfs-tools não está instalado");
        qputenv("XDG_DATA_HOME", m_dir.filePath(u"home"_s).toUtf8());         // a lixeira também fica aqui
    }
    void rejectsOtherFiles()
    {
        const QString p = m_dir.filePath(u"falso.AppImage"_s);
        write(p, "#!/bin/sh\necho não sou um AppImage\n");
        QVERIFY(!AppImageFile::read(p).valid);
    }
    void namesAndVersions()
    {
        QCOMPARE(AppImageFile::nameFromFileName(u"Meu_App-1.2.3-x86_64.AppImage"_s), u"Meu App"_s);
        QCOMPARE(AppImageFile::versionFromFileName(u"Meu_App-1.2.3-x86_64.AppImage"_s), u"1.2.3"_s);
        QVERIFY(AppImageFile::versionFromFileName(u"App-x86_64.AppImage"_s).isEmpty());
    }
    void readsMetadata()
    {
        const auto i = AppImageFile::read(make(u"a-9.9.AppImage"_s, "Editor", "2.0"));
        QVERIFY(i.valid);
        QCOMPARE(i.name, u"Editor"_s);
        QCOMPARE(i.version, u"2.0"_s);
        QCOMPARE(i.iconSuffix, u"png"_s);
    }
    void iconLinksCannotEscape()
    {
        const auto i = AppImageFile::read(make(u"mau.AppImage"_s, "Mau", "1", true));
        QVERIFY(i.valid);
        QVERIFY(i.icon.isEmpty());
    }
    void lifeCycle()
    {
        AppImageLibrary lib(m_dir.filePath(u"home"_s), m_dir.filePath(u"Applications"_s));
        const QString v1 = make(u"v1.AppImage"_s, "Bloco \"100%\" $(reboot)", "1.0"), v2 = make(u"v2.AppImage"_s, "Bloco \"100%\" $(reboot)", "1.1");
        const auto i1 = AppImageFile::read(v1), i2 = AppImageFile::read(v2);
        QString id;
        QCOMPARE(lib.import(v1, i1, false, {}, &id), QString());
        QVERIFY(QFile::exists(v1));                                      // original preservado
        auto e = lib.entry(id);
        QVERIFY(!(QFile::permissions(e.path) & QFile::ExeOwner));        // ainda não pode ser executado
        QVERIFY(lib.findIdentical(i1.sha256).isValid());
        QCOMPARE(lib.findByName(i2.name).size(), 1);
        auto desktop = [&] { QFile f(lib.desktopFile(id)); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
        QVERIFY(desktop().contains("Exec=pstore --run-appimage " + id.toUtf8()));
        QVERIFY(lib.trust(id));
        QVERIFY(QFile::permissions(e.path) & QFile::ExeOwner);
        QVERIFY(desktop().contains("Exec=\"" + e.path.toUtf8() + "\""));
        QVERIFY(!QFileInfo(e.path).fileName().contains(u'$') && !QFileInfo(e.path).fileName().contains(u'"'));

        QCOMPARE(lib.replace(id, v2, i2, false, {}), QString());
        QVERIFY(!QFile::exists(e.path));                                 // a versão antiga foi para a lixeira
        e = lib.entry(id);
        QCOMPARE(e.version, u"1.1"_s);
        QVERIFY(!e.trusted);                                             // arquivo novo, nova confirmação
        QCOMPARE(lib.remove(id), QString());
        QVERIFY(!QFile::exists(e.path) && !QFile::exists(lib.desktopFile(id)));
        QVERIFY(lib.entries().isEmpty());
        QVERIFY(QFile::exists(v1) && QFile::exists(v2));
    }
    void moveOnlyWhenAsked()
    {
        AppImageLibrary lib(m_dir.filePath(u"home"_s), m_dir.filePath(u"Applications"_s));
        const QString p = make(u"mover.AppImage"_s, "Mover", "1");
        QCOMPARE(lib.import(p, AppImageFile::read(p), true, {}), QString());
        QVERIFY(!QFile::exists(p));
    }
    void changedFileIsRefused()
    {
        AppImageLibrary lib(m_dir.filePath(u"home"_s), m_dir.filePath(u"Applications"_s));
        const QString p = make(u"troca.AppImage"_s, "Troca", "1");
        const auto info = AppImageFile::read(p);
        QFile f(p);
        QVERIFY(f.open(QIODevice::Append));
        f.write("x");
        f.close();
        QVERIFY(!lib.import(p, info, false, {}).isEmpty());
        QVERIFY(lib.findByName(u"Troca"_s).isEmpty());
    }
};
QTEST_GUILESS_MAIN(TestAppImages)
#include "tst_appimages.moc"
