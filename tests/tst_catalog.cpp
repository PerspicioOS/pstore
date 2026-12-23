// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "core/backendprocess.h"
#include "core/catalog.h"

#include <QJsonArray>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

// Índice gerado pelo pstore-backend de verdade, a partir de um catálogo DEP-11 pequeno
class TestCatalog : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    std::unique_ptr<CatalogDb> m_db;

    QByteArray index()
    {
        QProcess p;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(u"PSTORE_SWCATALOG"_s, QStringLiteral(TEST_DATA "/swcatalog"));
        env.insert(u"HOME"_s, m_dir.path());
        env.insert(u"XDG_DATA_HOME"_s, m_dir.path() + u"/data"_s);
        env.insert(u"FLATPAK_SYSTEM_DIR"_s, m_dir.path() + u"/flatpak"_s);
        p.setProcessEnvironment(env);
        p.start(BackendProcess::executable(), {u"index"_s, m_dir.filePath(u"catalog.db"_s), u"pt_BR"_s});
        p.waitForFinished();
        return p.readAllStandardOutput();
    }
    QStringList names(const CatalogDb::Query &q) const
    {
        QStringList out;
        for (const auto &r : m_db->find(q, 0, 100))
            out << r.name;
        return out;
    }
    static CatalogDb::Query text(const QString &t) { CatalogDb::Query q; q.text = t; return q; }

private slots:
    void initTestCase()
    {
        const QByteArray out = index();
        QVERIFY2(out.contains("\"changed\":true"), out);
        QVERIFY(index().contains("\"changed\":false"));          // nada mudou: não refaz
        m_db = std::make_unique<CatalogDb>(m_dir.filePath(u"catalog.db"_s));
        QVERIFY(m_db->open());
    }
    void onlyUserApps() { QCOMPARE(m_db->count({}), 3); }       // sem biblioteca e sem complemento
    void search()
    {
        QCOMPARE(names(text(u"vlc"_s)), QStringList{u"VLC"_s});
        QCOMPARE(names(text(u"gimp"_s)), QStringList{u"GNU Image Manipulation Program"_s});
        QCOMPARE(names(text(u"cafe rap"_s)), QStringList{u"Café Rápido"_s});       // sem acento e por prefixo
        QCOMPARE(names(text(u"fotografias"_s)).size(), 1);
        QVERIFY(names(text(u"inexistente"_s)).isEmpty());
        // Operadores e aspas são só texto
        QVERIFY(names(text(u"\" OR vlc NOT ("_s)).isEmpty());
        QVERIFY(names(text(u"\"*"_s)).isEmpty());
    }
    void category()
    {
        CatalogDb::Query q;
        q.category = 2;
        QCOMPARE(names(q), QStringList{u"GNU Image Manipulation Program"_s});
    }
    void markupIsCleaned()
    {
        const QVariantMap app = m_db->details(m_db->idForKey(u"org.videolan.vlc"_s));
        const QVariantMap offer = app.value(u"offers"_s).toList().first().toMap();
        const QString d = offer.value(u"description"_s).toString();
        QVERIFY(d.contains("everything"_L1));
        QVERIFY(!d.contains("script"_L1) && !d.contains("img"_L1) && !d.contains("http"_L1));
        QCOMPARE(app.value(u"summary"_s).toString(), u"Reprodutor de mídia"_s);
        QVERIFY(offer.value(u"version"_s).toString().isEmpty());            // a fonte não informa: não inventa
    }
    void installedState()
    {
        const QJsonObject desktop{{u"package"_s, u"fine"_s}, {u"desktop"_s, u"fine.desktop"_s}, {u"name"_s, u"Fine"_s}, {u"summary"_s, u"Arquivos"_s}, {u"icon"_s, u"theme:fine"_s}, {u"categories"_s, 512}};
        const QJsonObject message{{u"deb"_s, QJsonArray{QJsonArray{u"vlc"_s, u"3.0"_s, u"x"_s}, QJsonArray{u"libexemplo1"_s, u"1"_s, u"x"_s}, QJsonArray{u"fine"_s, u"0.1.4"_s, u"Perspicio OS"_s}}},
                                  {u"flatpak"_s, QJsonArray{}}, {u"desktop"_s, QJsonArray{desktop}}};
        for (int i = 0; i < 3; ++i)                 // repetir não pode duplicar
            QVERIFY(m_db->setInstalled(message));
        CatalogDb::Query q;
        q.installedOnly = true;
        QCOMPARE(names(q), (QStringList{u"Fine"_s, u"VLC"_s}));
        QCOMPARE(names(text(u"fine"_s)), QStringList{u"Fine"_s});
        QCOMPARE(m_db->installedVersion(u"deb"_s, u"vlc"_s), u"3.0"_s);
        // Removido: some da pesquisa
        QVERIFY(m_db->setInstalled({{u"deb"_s, QJsonArray{}}, {u"flatpak"_s, QJsonArray{}}, {u"desktop"_s, QJsonArray{}}}));
        QVERIFY(names(text(u"fine"_s)).isEmpty());
        QCOMPARE(m_db->count({}), 3);
    }
};
QTEST_GUILESS_MAIN(TestCatalog)
#include "tst_catalog.moc"
