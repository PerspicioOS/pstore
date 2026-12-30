// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "core/backendprocess.h"
#include "core/catalog.h"

#include <QJsonArray>
#include <QProcess>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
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
    void publicContract()    // docs/CATALOGO.md: o que outros aplicativos podem consultar
    {
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"contrato"_s);
            db.setConnectOptions(u"QSQLITE_OPEN_READONLY"_s);
            db.setDatabaseName(m_dir.filePath(u"catalog.db"_s));
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec(u"SELECT value FROM meta WHERE key='api'"_s) && q.next());
            QCOMPARE(q.value(0).toString(), u"1"_s);
            QVERIFY2(q.exec(u"SELECT v.id, v.key, v.name, v.summary, v.icon, v.package, v.formats, v.installed FROM search s"
                            " JOIN api1_apps v ON v.id=s.rowid WHERE search MATCH 'vlc*'"_s), qPrintable(q.lastError().text()));
            QVERIFY(q.next());
            QCOMPARE(q.value(1).toString(), u"org.videolan.vlc"_s);
            QCOMPARE(q.value(2).toString(), u"VLC"_s);
            QCOMPARE(q.value(5).toString(), u"vlc"_s);
            QCOMPARE(q.value(6).toString(), u"deb"_s);
            QCOMPARE(q.value(7).toInt(), 0);
            QVERIFY(!q.next());
        }
        QSqlDatabase::removeDatabase(u"contrato"_s);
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
    // AppImages e nativos na mesma ficha e na pesquisa, sem duplicar e sem associar por nome
    void extras()
    {
        auto appImage = [](qint64 rowid, const QString &id, const QString &name, const QStringList &keys) {
            CatalogDb::Extra e;
            e.id = CatalogDb::kAppImageBase + rowid;
            e.key = u"appimage:"_s + id;
            e.matchKeys = keys;
            e.name = name;
            e.format = u"appimage"_s;
            e.ref = id;
            e.version = u"9.0"_s;
            e.installed = true;
            return e;
        };
        CatalogDb::Extra native;
        native.id = CatalogDb::kNativeBase;
        native.key = u"org.perspicioos.pcalc"_s;
        native.matchKeys = {native.key};
        native.name = u"PCalc"_s;
        native.summary = u"Calculadora compacta"_s;
        native.format = u"deb"_s;
        native.ref = u"pcalc"_s;
        native.origin = u"Perspicio OS"_s;
        native.version = u"0.1.0"_s;
        const QList<CatalogDb::Extra> images{
            appImage(1, u"aaa"_s, u"VLC media player"_s, {u"org.videolan.vlc"_s}),       // mesmo identificador
            appImage(2, u"bbb"_s, u"GIMP"_s, {u"gimp"_s}),                                // só o nome parecido
            appImage(3, u"ccc"_s, u"Calculadora"_s, {u"org.perspicioos.pcalc"_s})};       // mesmo do nativo
        const QJsonObject empty{{u"deb"_s, QJsonArray{}}, {u"flatpak"_s, QJsonArray{}}, {u"desktop"_s, QJsonArray{}}};
        for (int i = 0; i < 2; ++i) {                  // refazer (setInstalled + extras) não duplica
            QVERIFY(m_db->setInstalled(empty));
            QVERIFY(m_db->setExtras({native}, images));
        }
        // VLC: uma ficha só, com DEB e AppImage; versões e estados independentes
        QCOMPARE(names(text(u"vlc"_s)), QStringList{u"VLC"_s});
        const QVariantMap vlc = m_db->details(m_db->idForKey(u"org.videolan.vlc"_s));
        QStringList formats;
        for (const QVariant &o : vlc.value(u"offers"_s).toList())
            formats << o.toMap().value(u"format"_s).toString() + u':' + (o.toMap().value(u"installed"_s).toBool() ? u"1"_s : u"0"_s);
        QCOMPARE(formats, (QStringList{u"appimage:1"_s, u"deb:0"_s}));
        QCOMPARE(m_db->appForRef(u"appimage"_s, u"aaa"_s).value(u"id"_s).toLongLong(), m_db->idForKey(u"org.videolan.vlc"_s));
        // GIMP do AppImage não é o do catálogo: duas fichas
        QCOMPARE(names(text(u"gimp"_s)).size(), 2);
        QVERIFY(m_db->appForRef(u"appimage"_s, u"bbb"_s).value(u"id"_s).toLongLong() != m_db->idForKey(u"org.gimp.GIMP"_s));
        // Nativo não instalado: na pesquisa, com a origem; o AppImage do mesmo identificador entra na ficha dele
        QCOMPARE(names(text(u"pcalc"_s)), QStringList{u"PCalc"_s});
        QCOMPARE(m_db->details(CatalogDb::kNativeBase).value(u"offers"_s).toList().size(), 2);
        QCOMPARE(m_db->details(CatalogDb::kNativeBase).value(u"offers"_s).toList().constLast().toMap().value(u"origin"_s).toString(), u"Perspicio OS"_s);
        CatalogDb::Query installed;
        installed.installedOnly = true;
        QCOMPARE(names(installed).size(), 3);          // os três AppImages contam como instalados
        // Removidos: somem da pesquisa e das fichas
        QVERIFY(m_db->setExtras({}, {}));
        QVERIFY(names(text(u"pcalc"_s)).isEmpty());
        QCOMPARE(names(text(u"gimp"_s)).size(), 1);
        QCOMPARE(m_db->details(m_db->idForKey(u"org.videolan.vlc"_s)).value(u"offers"_s).toList().size(), 1);
        QCOMPARE(m_db->count({}), 3);
    }
    // Nativo instalado: completa a oferta existente sem trocar o que o sistema informou
    void installedNative()
    {
        const QJsonObject desktop{{u"package"_s, u"pcalc"_s}, {u"desktop"_s, u"org.perspicioos.pcalc.desktop"_s}, {u"name"_s, u"PCalc"_s}, {u"summary"_s, u""_s}, {u"icon"_s, u"theme:pcalc"_s}, {u"categories"_s, 0}};
        QVERIFY(m_db->setInstalled({{u"deb"_s, QJsonArray{QJsonArray{u"pcalc"_s, u"0.1.0"_s, u"Perspicio OS <x@y>"_s}}}, {u"flatpak"_s, QJsonArray{}}, {u"desktop"_s, QJsonArray{desktop}}}));
        CatalogDb::Extra native;
        native.id = CatalogDb::kNativeBase;
        native.key = u"org.perspicioos.pcalc"_s;
        native.matchKeys = {native.key};
        native.format = u"deb"_s;
        native.ref = u"pcalc"_s;
        native.origin = u"Perspicio OS"_s;
        native.homepage = u"https://github.com/PerspicioOS/pcalc"_s;
        native.license = u"MIT"_s;
        native.fillExisting = true;
        QVERIFY(m_db->setExtras({native}, {}));
        QCOMPARE(names(text(u"pcalc"_s)), QStringList{u"PCalc"_s});
        const QVariantList offers = m_db->details(m_db->idForKey(u"org.perspicioos.pcalc"_s)).value(u"offers"_s).toList();
        QCOMPARE(offers.size(), 1);
        QCOMPARE(offers.first().toMap().value(u"origin"_s).toString(), u"Perspicio OS"_s);
        QCOMPARE(offers.first().toMap().value(u"license"_s).toString(), u"MIT"_s);
        QVERIFY(offers.first().toMap().value(u"installed"_s).toBool());
    }
};
QTEST_GUILESS_MAIN(TestCatalog)
#include "tst_catalog.moc"
