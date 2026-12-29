// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "core/appimagelibrary.h"

#include <QDir>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QSqlDatabase>
#include <QSqlQuery>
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
    QString make(const QString &file, const QByteArray &name, const QByteArray &version, bool hostileIcon = false,
                 const QByteArray &metainfo = {}, const QByteArray &desktopName = "t.desktop")
    {
        const QString root = m_dir.filePath(u"src-"_s + file), fs = root + u".sqfs"_s, out = m_dir.filePath(file);
        if (!metainfo.isEmpty())
            write(root + u"/usr/share/metainfo/"_s + QString::fromUtf8(desktopName).chopped(8) + u".metainfo.xml"_s, metainfo);
        // Se fosse executado, criaria este arquivo
        write(root + u"/AppRun"_s, "#!/bin/sh\ntouch " + m_dir.filePath(u"executou"_s).toUtf8() + "\n");
        QFile::setPermissions(root + u"/AppRun"_s, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        write(root + u'/' + QString::fromUtf8(desktopName), "[Desktop Entry]\nName=" + name + "\nIcon=t\nExec=t\n" + (version.isEmpty() ? QByteArray() : "X-AppImage-Version=" + version + "\n")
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
        QCOMPARE(lib.verify(id), AppImageLibrary::Check::NotTrusted);
        QVERIFY(lib.trust(id));
        QVERIFY(QFile::permissions(e.path) & QFile::ExeOwner);
        // O menu continua passando pela conferência da PStore
        QVERIFY(desktop().contains("Exec=pstore --run-appimage " + id.toUtf8()));
        QVERIFY(!desktop().contains("TryExec"));
        QCOMPARE(lib.verify(id), AppImageLibrary::Check::Trusted);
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
    // A confiança é do conteúdo: arquivo alterado depois da confirmação pede confirmação de novo
    void trustFollowsContent()
    {
        AppImageLibrary lib(m_dir.filePath(u"home"_s), m_dir.filePath(u"Applications"_s));
        const QString p = make(u"conteudo.AppImage"_s, "Conteudo", "1");
        QString id;
        QCOMPARE(lib.import(p, AppImageFile::read(p), false, {}, &id), QString());
        QVERIFY(lib.trust(id));
        const QString path = lib.entry(id).path;
        // Assinatura gravada: abrir de novo não precisa ler o arquivo inteiro
        QCOMPARE(lib.entry(id).trustedStat, AppImageLibrary::fileSignature(path));
        QCOMPARE(lib.verify(id), AppImageLibrary::Check::Trusted);

        // Mesmo tamanho, outro conteúdo, data restaurada: a assinatura muda (ctime) e a soma não bate
        const QDateTime modified = QFileInfo(path).lastModified();
        QTest::qSleep(20);                                    // o relógio dos arquivos avança em passos de alguns ms
        {
            QFile f(path);
            QVERIFY(f.open(QIODevice::ReadWrite));
            f.seek(f.size() - 1);
            const char last = f.read(1).at(0);
            f.seek(f.size() - 1);
            f.write(QByteArray(1, char(last ^ 0x55)));
            f.setFileTime(modified, QFileDevice::FileModificationTime);
        }
        QCOMPARE(lib.verify(id), AppImageLibrary::Check::Changed);
        QCOMPARE(lib.verify(id), AppImageLibrary::Check::Changed);    // continua alterado até confirmar
        // Se o usuário confiar outra vez em outro arquivo e depois voltar ao original, também muda
        QVERIFY(lib.trust(id));                               // nova confirmação, para o conteúdo novo
        QCOMPARE(lib.verify(id), AppImageLibrary::Check::Trusted);

        // Só a data mudou (touch): o conteúdo é conferido e a confiança continua
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadWrite));
        QVERIFY(f.setFileTime(QDateTime::currentDateTime().addSecs(60), QFileDevice::FileModificationTime));
        f.close();
        QCOMPARE(lib.verify(id), AppImageLibrary::Check::Trusted);

        QVERIFY(QFile::remove(path));
        QCOMPARE(lib.verify(id), AppImageLibrary::Check::Missing);
        QCOMPARE(lib.remove(id), QString());
    }
    // AppStream embutido: só o que o arquivo traz, escapado, e nada é executado
    void readsAppStream()
    {
        QFile::remove(m_dir.filePath(u"executou"_s));
        const QByteArray xml = R"(<?xml version="1.0"?>
<component type="desktop-application">
  <id>org.exemplo.Editor</id>
  <name>Editor do AppStream</name>
  <name xml:lang="pt_BR">Editor em português</name>
  <summary>Edita textos</summary>
  <project_license>GPL-3.0-or-later</project_license>
  <developer id="org.exemplo"><name>Exemplo &amp; Cia</name></developer>
  <url type="homepage">https://exemplo.org</url>
  <url type="bugtracker">javascript:alert(1)</url>
  <description>
    <p>Primeiro &lt;b&gt;parágrafo&lt;/b&gt;.</p>
    <p xml:lang="de">Nicht hier.</p>
    <ul><li>Rápido</li><li>Leve</li></ul>
  </description>
  <screenshots>
    <screenshot type="default"><image type="thumbnail">https://exemplo.org/p.png</image><image type="source">https://exemplo.org/g.png</image></screenshot>
    <screenshot><image>file:///etc/passwd</image></screenshot>
  </screenshots>
</component>)";
        const auto i = AppImageFile::read(make(u"meta.AppImage"_s, "Editor", "3.1", false, xml, "org.exemplo.Editor.desktop"));
        QVERIFY(i.valid);
        QCOMPARE(i.name, u"Editor"_s);                         // o nome do menu vem do .desktop
        QCOMPARE(i.desktopId, u"org.exemplo.Editor.desktop"_s);
        QCOMPARE(i.appstreamId, u"org.exemplo.Editor"_s);
        QCOMPARE(i.summary, u"Edita textos"_s);
        QCOMPARE(i.license, u"GPL-3.0-or-later"_s);
        QCOMPARE(i.developer, u"Exemplo & Cia"_s);
        QCOMPARE(i.homepage, u"https://exemplo.org"_s);
        QCOMPARE(i.screenshots, QStringList{u"https://exemplo.org/g.png"_s});
        QVERIFY(i.description.contains(u"<p>Primeiro &lt;b&gt;parágrafo&lt;/b&gt;.</p>"_s));
        QVERIFY(i.description.contains(u"<ul><li>Rápido</li><li>Leve</li></ul>"_s));
        QVERIFY(!i.description.contains(u"Nicht"_s));
        QVERIFY(!QFile::exists(m_dir.filePath(u"executou"_s)));

        // Sem AppStream: campos vazios, nada inventado
        const auto plain = AppImageFile::read(make(u"simples.AppImage"_s, "Simples", "1"));
        QVERIFY(plain.appstreamId.isEmpty() && plain.license.isEmpty() && plain.developer.isEmpty()
                && plain.homepage.isEmpty() && plain.description.isEmpty() && plain.screenshots.isEmpty());

        // Guardado na importação; setMetadata completa um registro antigo
        AppImageLibrary lib(m_dir.filePath(u"home"_s), m_dir.filePath(u"Applications"_s));
        QString id;
        QCOMPARE(lib.import(m_dir.filePath(u"meta.AppImage"_s), i, false, {}, &id), QString());
        QCOMPARE(lib.entry(id).license, u"GPL-3.0-or-later"_s);
        QCOMPARE(lib.entry(id).metadata, AppImageLibrary::kMetadataVersion);
        QCOMPARE(lib.remove(id), QString());
    }
    // Banco da 0.1.3: quem confiou continua confiando no conteúdo importado; o menu passa a conferir
    void migratesFromOldVersion()
    {
        QTemporaryDir home;
        const QString data = home.filePath(u"data"_s), apps = home.filePath(u"Applications"_s);
        const QString p = make(u"antigo.AppImage"_s, "Antigo", "1");
        const auto info = AppImageFile::read(p);
        QDir().mkpath(apps);
        QDir().mkpath(data + u"/pstore"_s);
        QDir().mkpath(data + u"/applications"_s);
        QVERIFY(QFile::copy(p, apps + u"/Antigo-1.AppImage"_s));
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"antigo"_s);
            db.setDatabaseName(data + u"/pstore/appimages.db"_s);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec(u"CREATE TABLE appimages(id TEXT PRIMARY KEY, name TEXT NOT NULL, version TEXT, comment TEXT,"
                           " categories TEXT, wmclass TEXT, path TEXT NOT NULL, icon TEXT, sha256 TEXT NOT NULL, size INTEGER,"
                           " trusted INTEGER NOT NULL DEFAULT 0, added INTEGER NOT NULL)"_s));
            QVERIFY(q.exec(u"INSERT INTO appimages VALUES('velho','Antigo','1','','','','%1','','%2',%3,1,0)"_s
                               .arg(apps + u"/Antigo-1.AppImage"_s, QString::fromLatin1(info.sha256)).arg(info.size)));
            db.close();
        }
        QSqlDatabase::removeDatabase(u"antigo"_s);
        write(data + u"/applications/pstore-appimage-velho.desktop"_s, "[Desktop Entry]\nExec=\"/caminho/direto\"\n");

        AppImageLibrary lib(data, apps);
        const auto e = lib.entry(u"velho"_s);
        QVERIFY(e.trusted);
        QCOMPARE(e.trustedSha256, info.sha256);
        QCOMPARE(e.metadata, 0);                               // será lido de novo em segundo plano
        QFile desktop(lib.desktopFile(u"velho"_s));
        QVERIFY(desktop.open(QIODevice::ReadOnly));
        QVERIFY(desktop.readAll().contains("Exec=pstore --run-appimage velho"));
        QCOMPARE(lib.verify(u"velho"_s), AppImageLibrary::Check::Trusted);
        QVERIFY(lib.setMetadata(u"velho"_s, info));
        QCOMPARE(lib.entry(u"velho"_s).metadata, AppImageLibrary::kMetadataVersion);
        QVERIFY(lib.entry(u"velho"_s).trusted);                // ler metadados não mexe na confiança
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
