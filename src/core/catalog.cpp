// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "catalog.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

using namespace Qt::StringLiterals;

namespace {

constexpr qint64 kLocalBase = 10'000'000;     // identificadores dos aplicativos fora do catálogo

constexpr auto kRowColumns =
    "a.id, a.key, a.name, a.summary, a.icon,"
    " (SELECT group_concat(DISTINCT format) FROM (SELECT format FROM offers WHERE app=a.id ORDER BY format)),"
    " (SELECT group_concat(DISTINCT format) FROM (SELECT o.format FROM offers o JOIN installed i"
    "   ON i.format=o.format AND i.ref=o.ref AND i.scope=o.scope WHERE o.app=a.id ORDER BY o.format))"_L1;

constexpr auto kInstalledExists =
    "EXISTS(SELECT 1 FROM offers o JOIN installed i ON i.format=o.format AND i.ref=o.ref AND i.scope=o.scope"
    " WHERE o.app=a.id)"_L1;

CatalogDb::Row readRow(const QSqlQuery &q)
{
    CatalogDb::Row r;
    r.id = q.value(0).toLongLong();
    r.key = q.value(1).toString();
    r.name = q.value(2).toString();
    r.summary = q.value(3).toString();
    r.icon = q.value(4).toString();
    r.formats = q.value(5).toString().split(u',', Qt::SkipEmptyParts);
    r.installed = q.value(6).toString().split(u',', Qt::SkipEmptyParts);
    return r;
}

// Texto nunca nulo: as colunas do catálogo são NOT NULL
QString s(const QJsonValue &v) { return v.toString() + ""_L1; }

}   // namespace

CatalogDb::CatalogDb(const QString &path)
    : m_path(path)
    , m_connection(u"catalog-"_s + QUuid::createUuid().toString(QUuid::Id128))
{
}

CatalogDb::~CatalogDb() { close(); }

bool CatalogDb::open()
{
    close();
    if (!QFileInfo::exists(m_path))
        return false;
    m_db = QSqlDatabase::addDatabase(u"QSQLITE"_s, m_connection);
    m_db.setDatabaseName(m_path);
    m_db.setConnectOptions(u"QSQLITE_BUSY_TIMEOUT=2000"_s);
    if (!m_db.open())
        return false;
    QSqlQuery q(m_db);
    q.exec(u"PRAGMA journal_mode=MEMORY"_s);
    q.exec(u"PRAGMA cache_size=-2000"_s);          // no máximo 2 MB em memória
    return q.exec(u"SELECT 1 FROM apps LIMIT 1"_s);
}

void CatalogDb::close()
{
    if (!m_db.isValid())
        return;
    m_db.close();
    m_db = {};
    QSqlDatabase::removeDatabase(m_connection);
}

QString CatalogDb::normalizeId(QString id)
{
    id = id.toLower();
    if (id.endsWith(".desktop"_L1))
        id.chop(8);
    return id;
}

// Cada palavra digitada vira um prefixo entre aspas: nada do que o usuário escreve é
// interpretado como operador da pesquisa
QString CatalogDb::ftsExpression(const QString &text)
{
    QStringList words;
    QString word;
    const QString padded = text + u' ';
    for (const QChar c : padded) {
        if (c.isLetterOrNumber() || c.isMark()) {
            word += c;
        } else if (!word.isEmpty()) {
            words << u'"' + word + "\"*"_L1;
            word.clear();
        }
    }
    return words.join(u' ');
}

QString CatalogDb::where(const Query &q, QVariantList &binds, bool &fts) const
{
    QStringList parts;
    const QString expression = ftsExpression(q.text);
    fts = !expression.isEmpty();
    if (fts) {
        parts << u"search MATCH ?"_s;
        binds << expression;
    } else if (!q.text.trimmed().isEmpty()) {
        parts << u"0"_s;             // só pontuação: nada a encontrar
    }
    if (q.category) {
        parts << u"(a.categories & ?) != 0"_s;
        binds << q.category;
    }
    if (!q.format.isEmpty()) {
        parts << (q.installedOnly
            ? u"EXISTS(SELECT 1 FROM offers o JOIN installed i ON i.format=o.format AND i.ref=o.ref AND i.scope=o.scope WHERE o.app=a.id AND o.format=?)"_s
            : u"EXISTS(SELECT 1 FROM offers WHERE app=a.id AND format=?)"_s);
        binds << q.format;
    } else if (q.installedOnly) {
        parts << kInstalledExists;
    }
    if (!q.keys.isEmpty()) {
        parts << "a.key IN ("_L1 + QStringList(q.keys.size(), u"?"_s).join(u',') + u')';
        for (const QString &k : q.keys)
            binds << k;
    }
    return parts.isEmpty() ? QString() : " WHERE "_L1 + parts.join(" AND "_L1);
}

bool CatalogDb::hasCatalog() const
{
    QSqlQuery q(m_db);
    return isOpen() && q.exec(u"SELECT 1 FROM apps WHERE local=0 LIMIT 1"_s) && q.next();
}

int CatalogDb::count(const Query &q) const
{
    if (!isOpen())
        return 0;
    QVariantList binds;
    bool fts = false;
    const QString condition = where(q, binds, fts);
    QSqlQuery sql(m_db);
    sql.prepare((fts ? "SELECT count(*) FROM search JOIN apps a ON a.id=search.rowid"_L1 : "SELECT count(*) FROM apps a"_L1) + condition);
    for (const QVariant &b : binds)
        sql.addBindValue(b);
    return sql.exec() && sql.next() ? sql.value(0).toInt() : 0;
}

QList<CatalogDb::Row> CatalogDb::find(const Query &q, int offset, int limit) const
{
    QList<Row> rows;
    if (!isOpen())
        return rows;
    QVariantList binds;
    bool fts = false;
    const QString condition = where(q, binds, fts);
    QString text = "SELECT "_L1 + kRowColumns + (fts ? " FROM search JOIN apps a ON a.id=search.rowid"_L1 : " FROM apps a"_L1) + condition;
    if (fts) {
        // Nome igual, nome que começa igual e depois a relevância do texto (nome > pacote > resumo)
        const QString typed = q.text.trimmed();
        text += " ORDER BY CASE WHEN a.name = ? COLLATE NOCASE THEN 0"
                " WHEN EXISTS(SELECT 1 FROM offers WHERE app=a.id AND format='deb' AND ref=?) THEN 0"
                " WHEN substr(a.name,1,?) = ? COLLATE NOCASE THEN 1 ELSE 2 END,"
                " bm25(search, 10.0, 6.0, 3.0, 1.0), a.name COLLATE NOCASE"_L1;
        binds << typed << typed.toLower() << typed.size() << typed;
    } else {
        text += " ORDER BY a.name COLLATE NOCASE, a.id"_L1;
    }
    text += " LIMIT ? OFFSET ?"_L1;
    binds << limit << offset;

    QSqlQuery sql(m_db);
    sql.setForwardOnly(true);
    sql.prepare(text);
    for (const QVariant &b : binds)
        sql.addBindValue(b);
    if (!sql.exec()) {
        qWarning("PStore: %s", qPrintable(sql.lastError().text()));
        return rows;
    }
    while (sql.next())
        rows.append(readRow(sql));
    if (!q.keys.isEmpty())
        std::sort(rows.begin(), rows.end(), [&](const Row &a, const Row &b) { return q.keys.indexOf(a.key) < q.keys.indexOf(b.key); });
    return rows;
}

qint64 CatalogDb::idForKey(const QString &key) const
{
    QSqlQuery q(m_db);
    q.prepare(u"SELECT id FROM apps WHERE key=?"_s);
    q.addBindValue(key);
    return q.exec() && q.next() ? q.value(0).toLongLong() : 0;
}

QVariantMap CatalogDb::details(qint64 id) const
{
    if (!isOpen())
        return {};
    QSqlQuery q(m_db);
    q.prepare("SELECT "_L1 + kRowColumns + " FROM apps a WHERE a.id=?"_L1);
    q.addBindValue(id);
    if (!q.exec() || !q.next())
        return {};
    const Row r = readRow(q);

    QVariantList offers;
    QSqlQuery o(m_db);
    o.prepare(u"SELECT o.id, o.format, o.ref, o.origin, o.scope, o.version, o.license, o.homepage, o.developer,"
              " o.summary, o.description, o.desktop_id, o.screenshots, o.appstream_id, i.version IS NOT NULL, i.version"
              " FROM offers o LEFT JOIN installed i ON i.format=o.format AND i.ref=o.ref AND i.scope=o.scope"
              " WHERE o.app=? ORDER BY o.format, o.scope, o.id"_s);
    o.addBindValue(id);
    o.exec();
    while (o.next()) {
        QStringList shots;
        const QJsonArray list = QJsonDocument::fromJson(o.value(12).toByteArray()).array();
        for (const QJsonValue &v : list)
            shots << v.toString();
        offers.append(QVariantMap{
            {u"id"_s, o.value(0)}, {u"format"_s, o.value(1)}, {u"ref"_s, o.value(2)}, {u"origin"_s, o.value(3)},
            {u"scope"_s, o.value(4)}, {u"version"_s, o.value(5)}, {u"license"_s, o.value(6)}, {u"homepage"_s, o.value(7)},
            {u"developer"_s, o.value(8)}, {u"summary"_s, o.value(9)}, {u"description"_s, o.value(10)},
            {u"desktopId"_s, o.value(11)}, {u"screenshots"_s, shots}, {u"appId"_s, o.value(13)},
            {u"installed"_s, o.value(14).toBool()}, {u"installedVersion"_s, o.value(15).toString()}});
    }
    return {{u"id"_s, r.id}, {u"key"_s, r.key}, {u"name"_s, r.name}, {u"summary"_s, r.summary}, {u"icon"_s, r.icon},
            {u"formats"_s, r.formats}, {u"installed"_s, r.installed}, {u"offers"_s, offers}};
}

QString CatalogDb::catalogIcon(const QString &ref, const QString &origin) const
{
    if (!isOpen() || origin.isEmpty())
        return {};
    QSqlQuery q(m_db);
    q.prepare(u"SELECT a.icon FROM offers o JOIN apps a ON a.id=o.app WHERE o.format='deb' AND o.ref=? AND o.local=0"
              " AND instr(lower(o.origin), lower(?))>0 AND a.icon LIKE '/%' LIMIT 1"_s);
    q.addBindValue(ref);
    q.addBindValue(origin);
    return q.exec() && q.next() ? q.value(0).toString() : QString();
}

QVariantMap CatalogDb::appForRef(const QString &format, const QString &ref) const
{
    QSqlQuery q(m_db);
    q.prepare(u"SELECT a.id, a.key, a.name, a.icon, o.version FROM offers o JOIN apps a ON a.id=o.app"
              " WHERE o.format=? AND o.ref=? LIMIT 1"_s);
    q.addBindValue(format);
    q.addBindValue(ref);
    if (!q.exec() || !q.next())
        return {};
    return {{u"id"_s, q.value(0)}, {u"key"_s, q.value(1)}, {u"name"_s, q.value(2)}, {u"icon"_s, q.value(3)}, {u"version"_s, q.value(4)}};
}

bool CatalogDb::isInstalled(const QString &format, const QString &ref, const QString &scope) const
{
    // A versão pode ser vazia num Flatpak: confere a presença, não a versão
    QSqlQuery q(m_db);
    q.prepare(u"SELECT 1 FROM installed WHERE format=? AND ref=? AND scope=?"_s);
    q.addBindValue(format);
    q.addBindValue(ref);
    q.addBindValue(scope + ""_L1);
    return q.exec() && q.next();
}

QString CatalogDb::installedVersion(const QString &format, const QString &ref, const QString &scope) const
{
    QSqlQuery q(m_db);
    q.prepare(u"SELECT version FROM installed WHERE format=? AND ref=? AND scope=?"_s);
    q.addBindValue(format);
    q.addBindValue(ref);
    q.addBindValue(scope + ""_L1);
    return q.exec() && q.next() ? q.value(0).toString() : QString();
}

QString CatalogDb::installedOrigin(const QString &format, const QString &ref) const
{
    QSqlQuery q(m_db);
    q.prepare(u"SELECT origin FROM installed WHERE format=? AND ref=?"_s);
    q.addBindValue(format);
    q.addBindValue(ref);
    return q.exec() && q.next() ? q.value(0).toString() : QString();
}

bool CatalogDb::setInstalled(const QJsonObject &message)
{
    if (!isOpen() || !m_db.transaction())
        return false;

    QSqlQuery q(m_db);
    // Desfaz os acréscimos anteriores (a tabela de pesquisa exige os mesmos textos da inclusão)
    // Os extras (2: AppImages, 3: nativos) dependem destes: são refeitos logo depois (setExtras)
    q.exec(u"INSERT INTO search(search,rowid,name,alt,keywords,summary)"
           " SELECT 'delete', a.id, a.name, a.key, '', a.summary FROM apps a WHERE a.local IN (1,2,3)"_s);
    q.exec(u"DELETE FROM offers WHERE local IN (1,2,3)"_s);
    q.exec(u"DELETE FROM apps WHERE local IN (1,2,3)"_s);
    q.exec(u"DELETE FROM installed"_s);

    QSqlQuery add(m_db);
    add.prepare(u"INSERT OR REPLACE INTO installed(format,ref,scope,version,origin) VALUES(?,?,?,?,?)"_s);
    auto addInstalled = [&](const QString &format, const QString &ref, const QString &scope, const QString &version, const QString &origin) {
        add.addBindValue(format);
        add.addBindValue(ref);
        add.addBindValue(scope);
        add.addBindValue(version);
        add.addBindValue(origin);
        return add.exec();
    };

    QHash<QString, QString> packages;
    const QJsonArray deb = message.value("deb"_L1).toArray();
    for (const QJsonValue &v : deb) {
        const QJsonArray p = v.toArray();
        packages.insert(p.at(0).toString(), p.at(1).toString());
        addInstalled(u"deb"_s, s(p.at(0)), u""_s, s(p.at(1)), s(p.at(2)));
    }

    QSqlQuery newApp(m_db), newOffer(m_db), newSearch(m_db);
    newApp.prepare(u"INSERT INTO apps(id,key,name,summary,icon,categories,local) VALUES(?,?,?,?,?,?,1)"_s);
    newOffer.prepare(u"INSERT INTO offers(app,format,ref,appstream_id,origin,scope,version,license,homepage,developer,"
                     "summary,description,desktop_id,screenshots,local) VALUES(?,?,?,?,?,?,?,?,'','',?,'',?,'[]',1)"_s);
    newSearch.prepare(u"INSERT INTO search(rowid,name,alt,keywords,summary) VALUES(?,?,?,'',?)"_s);
    qint64 nextId = kLocalBase;
    auto addLocal = [&](const QString &format, const QString &ref, const QString &scope, const QString &origin,
                        const QString &version, const QString &desktop, const QJsonObject &o) {
        // Mesmo identificador de um aplicativo do catálogo: entra nele em vez de repetir
        const QString key = normalizeId(desktop) + ""_L1;
        qint64 app = idForKey(key);
        if (app == 0) {
            app = nextId++;
            const QString name = s(o.value("name"_L1)).isEmpty() ? key : s(o.value("name"_L1));
            const QString summary = s(o.value("summary"_L1));
            const QVariantList values{app, key, name, summary, s(o.value("icon"_L1)), o.value("categories"_L1).toInt()};
            for (const QVariant &v : values)
                newApp.addBindValue(v);
            newApp.exec();
            newSearch.addBindValue(app);
            newSearch.addBindValue(name);
            newSearch.addBindValue(key);
            newSearch.addBindValue(summary);
            newSearch.exec();
        }
        const QVariantList values{app, format, ref, desktop, origin, scope, version, s(o.value("license"_L1)),
                                  s(o.value("summary"_L1)), desktop};
        for (const QVariant &v : values)
            newOffer.addBindValue(v);
        newOffer.exec();
    };

    QSqlQuery known(m_db);
    known.prepare(u"SELECT 1 FROM offers WHERE format=? AND ref=? AND scope=?"_s);
    auto isKnown = [&](const QString &format, const QString &ref, const QString &scope) {
        known.addBindValue(format);
        known.addBindValue(ref);
        known.addBindValue(scope);
        return known.exec() && known.next();
    };
    const QJsonArray flatpaks = message.value("flatpak"_L1).toArray();
    for (const QJsonValue &v : flatpaks) {
        const QJsonObject o = v.toObject();
        const QString ref = s(o.value("ref"_L1)), scope = s(o.value("scope"_L1));
        addInstalled(u"flatpak"_s, ref, scope, s(o.value("version"_L1)), s(o.value("origin"_L1)));
        if (!isKnown(u"flatpak"_s, ref, scope))
            addLocal(u"flatpak"_s, ref, scope, s(o.value("origin"_L1)), s(o.value("version"_L1)), ref.section(u'/', 1, 1), o);
    }
    QSet<QString> seen;
    const QJsonArray desktops = message.value("desktop"_L1).toArray();
    for (const QJsonValue &v : desktops) {
        const QJsonObject o = v.toObject();
        const QString package = o.value("package"_L1).toString();
        if (seen.contains(package) || !packages.contains(package))
            continue;
        seen.insert(package);
        if (!isKnown(u"deb"_s, package, u""_s))
            addLocal(u"deb"_s, package, u""_s, u""_s, packages.value(package), o.value("desktop"_L1).toString(), o);
    }
    return m_db.commit();
}

bool CatalogDb::setExtras(const QList<Extra> &natives, const QList<Extra> &appImages)
{
    if (!isOpen() || !m_db.transaction())
        return false;
    QSqlQuery q(m_db);
    q.exec(u"INSERT INTO search(search,rowid,name,alt,keywords,summary)"
           " SELECT 'delete', a.id, a.name, a.key, '', a.summary FROM apps a WHERE a.local IN (2,3)"_s);
    q.exec(u"DELETE FROM offers WHERE local IN (2,3)"_s);
    q.exec(u"DELETE FROM apps WHERE local IN (2,3)"_s);
    q.exec(u"DELETE FROM installed WHERE format='appimage'"_s);

    QSqlQuery newApp(m_db), newOffer(m_db), newSearch(m_db), fill(m_db), installed(m_db), existing(m_db);
    newApp.prepare(u"INSERT INTO apps(id,key,name,summary,icon,categories,local) VALUES(?,?,?,?,?,0,?)"_s);
    newOffer.prepare(u"INSERT INTO offers(app,format,ref,appstream_id,origin,scope,version,license,homepage,developer,"
                     "summary,description,desktop_id,screenshots,local) VALUES(?,?,?,?,?,'',?,?,?,?,?,?,?,?,?)"_s);
    newSearch.prepare(u"INSERT INTO search(rowid,name,alt,keywords,summary) VALUES(?,?,?,'',?)"_s);
    fill.prepare(u"UPDATE offers SET origin=CASE WHEN origin='' THEN ? ELSE origin END,"
                 " homepage=CASE WHEN homepage='' THEN ? ELSE homepage END,"
                 " developer=CASE WHEN developer='' THEN ? ELSE developer END,"
                 " license=CASE WHEN license='' THEN ? ELSE license END,"
                 " summary=CASE WHEN summary='' THEN ? ELSE summary END WHERE format=? AND ref=?"_s);
    installed.prepare(u"INSERT OR REPLACE INTO installed(format,ref,scope,version,origin) VALUES(?,?,'',?,'')"_s);
    existing.prepare(u"SELECT 1 FROM offers WHERE format=? AND ref=? AND instr(lower(origin), lower(?))>0 LIMIT 1"_s);

    auto add = [&](const Extra &e, int local) {
        auto bind = [](QSqlQuery &query, const QVariantList &values) {
            for (const QVariant &v : values)
                query.addBindValue(v);
            return query.exec();
        };
        if (e.fillExisting || !e.fillOrigin.isEmpty()) {
            // Texto vazio aceita qualquer origem
            bind(existing, {e.format, e.ref, e.fillExisting ? u""_s : e.fillOrigin});
            const bool found = existing.next();
            existing.finish();
            if (found) {
                bind(fill, {e.origin + ""_L1, e.homepage + ""_L1, e.developer + ""_L1, e.license + ""_L1, e.summary + ""_L1, e.format, e.ref});
                return;
            }
        }
        qint64 app = 0;
        for (const QString &k : e.matchKeys)
            if (!k.isEmpty() && (app = idForKey(k)) != 0)
                break;
        if (app == 0) {
            app = e.id;
            const QString name = e.name.isEmpty() ? e.key : e.name;
            bind(newApp, {app, e.key, name, e.summary + ""_L1, e.icon + ""_L1, local});
            bind(newSearch, {app, name, e.key, e.summary + ""_L1});
        }
        const QString shots = QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(e.screenshots)).toJson(QJsonDocument::Compact));
        bind(newOffer, {app, e.format, e.ref, e.appstreamId + ""_L1, e.origin + ""_L1, e.version + ""_L1, e.license + ""_L1,
                        e.homepage + ""_L1, e.developer + ""_L1, e.summary + ""_L1, e.description + ""_L1, e.desktopId + ""_L1, shots, local});
        if (e.installed)
            bind(installed, {e.format, e.ref, e.version + ""_L1});
    };
    // Nativos antes: um AppImage do mesmo aplicativo entra na ficha dele
    for (const Extra &e : natives)
        add(e, 3);
    for (const Extra &e : appImages)
        add(e, 2);
    return m_db.commit();
}
