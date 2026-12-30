// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "commands.h"
#include "grouping.h"
#include "json.h"

#include <sqlite3.h>
#include <unistd.h>

#include <memory>
#include <stdexcept>

namespace {

constexpr const char *kSchemaVersion = "2";
// Contrato público do catálogo, para quem só o consulta (docs/CATALOGO.md): a visão api1_apps e a tabela search. As outras
// tabelas são internas e podem mudar. Uma mudança incompatível cria a api2_apps e outro número aqui.
constexpr const char *kApiVersion = "1";

struct Statement
{
    Statement(sqlite3 *db, const char *sql)
    {
        if (sqlite3_prepare_v2(db, sql, -1, &handle, nullptr) != SQLITE_OK)
            throw std::runtime_error(sqlite3_errmsg(db));
    }
    ~Statement() { sqlite3_finalize(handle); }
    Statement(const Statement &) = delete;
    Statement &operator=(const Statement &) = delete;
    Statement &bind(const std::string &v)
    {
        sqlite3_bind_text(handle, ++index, v.c_str(), static_cast<int>(v.size()), SQLITE_TRANSIENT);
        return *this;
    }
    Statement &bind(sqlite3_int64 v)
    {
        sqlite3_bind_int64(handle, ++index, v);
        return *this;
    }
    void run()
    {
        if (sqlite3_step(handle) != SQLITE_DONE)
            throw std::runtime_error(sqlite3_errmsg(sqlite3_db_handle(handle)));
        sqlite3_reset(handle);
        index = 0;
    }
    sqlite3_stmt *handle = nullptr;
    int index = 0;
};

using Database = std::unique_ptr<sqlite3, int (*)(sqlite3 *)>;

Database open(const std::string &path, int flags)
{
    sqlite3 *raw = nullptr;
    const int rc = sqlite3_open_v2(path.c_str(), &raw, flags, nullptr);
    Database db(raw, sqlite3_close);
    if (rc != SQLITE_OK)
        throw std::runtime_error("sqlite: " + path);
    return db;
}

void exec(sqlite3 *db, const char *sql)
{
    if (sqlite3_exec(db, sql, nullptr, nullptr, nullptr) != SQLITE_OK)
        throw std::runtime_error(sqlite3_errmsg(db));
}

std::string storedFingerprint(const std::string &path)
{
    if (::access(path.c_str(), R_OK) != 0)
        return {};
    try {
        Database db = open(path, SQLITE_OPEN_READONLY);
        Statement st(db.get(), "SELECT value FROM meta WHERE key='fingerprint'");
        if (sqlite3_step(st.handle) == SQLITE_ROW)
            return reinterpret_cast<const char *>(sqlite3_column_text(st.handle, 0));
    } catch (const std::exception &) {
        // Banco de outra versão ou danificado: será refeito
    }
    return {};
}

constexpr const char *kSchema = R"(
PRAGMA journal_mode=OFF;
PRAGMA synchronous=OFF;
CREATE TABLE meta(key TEXT PRIMARY KEY, value TEXT NOT NULL);
CREATE TABLE apps(
    id INTEGER PRIMARY KEY, key TEXT NOT NULL UNIQUE, name TEXT NOT NULL, summary TEXT NOT NULL,
    icon TEXT NOT NULL, categories INTEGER NOT NULL, local INTEGER NOT NULL DEFAULT 0);
CREATE TABLE offers(
    id INTEGER PRIMARY KEY, app INTEGER NOT NULL REFERENCES apps(id), format TEXT NOT NULL,
    ref TEXT NOT NULL, appstream_id TEXT NOT NULL, origin TEXT NOT NULL, scope TEXT NOT NULL,
    version TEXT NOT NULL, license TEXT NOT NULL, homepage TEXT NOT NULL, developer TEXT NOT NULL,
    summary TEXT NOT NULL, description TEXT NOT NULL, desktop_id TEXT NOT NULL,
    screenshots TEXT NOT NULL, local INTEGER NOT NULL DEFAULT 0);
CREATE TABLE installed(
    format TEXT NOT NULL, ref TEXT NOT NULL, scope TEXT NOT NULL, version TEXT NOT NULL,
    origin TEXT NOT NULL DEFAULT '', PRIMARY KEY(format, ref, scope)) WITHOUT ROWID;
CREATE VIRTUAL TABLE search USING fts5(name, alt, keywords, summary, content='',
    tokenize='unicode61 remove_diacritics 2', prefix='2 3 4');
CREATE VIEW api1_apps(id, key, name, summary, icon, package, formats, installed) AS
    SELECT a.id, a.key, a.name, a.summary, a.icon,
        (SELECT ref FROM offers WHERE app=a.id AND format='deb' ORDER BY id LIMIT 1),
        (SELECT group_concat(DISTINCT format) FROM (SELECT format FROM offers WHERE app=a.id ORDER BY format)),
        EXISTS(SELECT 1 FROM offers o JOIN installed i ON i.format=o.format AND i.ref=o.ref AND i.scope=o.scope WHERE o.app=a.id)
    FROM apps a;
)";

void write(const std::string &path, const std::vector<App> &apps, const std::string &fingerprint)
{
    Database db = open(path, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE);
    exec(db.get(), kSchema);
    exec(db.get(), "BEGIN");
    {
        Statement app(db.get(), "INSERT INTO apps(id,key,name,summary,icon,categories) VALUES(?,?,?,?,?,?)");
        Statement offer(db.get(), "INSERT INTO offers(app,format,ref,appstream_id,origin,scope,version,license,"
                                  "homepage,developer,summary,description,desktop_id,screenshots) "
                                  "VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?)");
        Statement search(db.get(), "INSERT INTO search(rowid,name,alt,keywords,summary) VALUES(?,?,?,?,?)");
        sqlite3_int64 id = 0;
        for (const App &a : apps) {
            ++id;
            // O texto principal vem do Flatpak quando existe (escrito pelo próprio projeto)
            const Offer &main = a.offers.back();
            unsigned categories = 0;
            std::string icon = main.icon;
            std::string alt, keywords, summaries;
            for (const Offer &o : a.offers) {
                categories |= o.categories;
                if (icon.empty() || (icon.rfind("theme:", 0) == 0 && !o.icon.empty()))
                    icon = o.icon;
                alt += o.name + " " + o.altNames + (o.format == "deb" ? o.ref : o.appId) + " ";
                keywords += o.keywords;
                summaries += o.summary + " ";
            }
            app.bind(id).bind(a.key).bind(main.name).bind(main.summary).bind(icon).bind(sqlite3_int64(categories)).run();
            search.bind(id).bind(main.name).bind(alt).bind(keywords).bind(summaries).run();
            for (const Offer &o : a.offers) {
                JsonList shots;
                for (const std::string &s : o.screenshots)
                    shots.add(Json::quote(s));
                offer.bind(id).bind(o.format).bind(o.ref).bind(o.appId).bind(o.origin).bind(o.scope).bind(o.version)
                     .bind(o.license).bind(o.homepage).bind(o.developer).bind(o.summary).bind(o.description)
                     .bind(o.desktopId).bind(shots.text()).run();
            }
        }
        Statement meta(db.get(), "INSERT INTO meta VALUES(?,?)");
        meta.bind("fingerprint").bind(fingerprint).run();
        meta.bind("api").bind(kApiVersion).run();
    }
    exec(db.get(), "CREATE INDEX offers_app ON offers(app);"
                   "CREATE INDEX offers_ref ON offers(format, ref);"
                   "CREATE INDEX apps_name ON apps(name COLLATE NOCASE);"
                   "COMMIT;");
}

}   // namespace

int runIndex(const std::string &database, const std::string &locale, bool force)
{
    // Primeiro só confere se algum catálogo mudou: no dia a dia isso termina em milissegundos
    std::string fingerprint = std::string("schema ") + kSchemaVersion + " " PSTORE_VERSION " " + locale + "\n";
    const std::string base = fingerprint;
    readAptCatalog(locale, fingerprint, false);
    readFlatpakCatalog(locale, fingerprint, false);
    if (!force && storedFingerprint(database) == fingerprint) {
        Json().str("event", "index").flag("changed", false).print();
        return 0;
    }

    fingerprint = base;
    std::vector<Offer> offers = readAptCatalog(locale, fingerprint, true);
    std::vector<Offer> flatpak = readFlatpakCatalog(locale, fingerprint, true);
    offers.insert(offers.end(), std::make_move_iterator(flatpak.begin()), std::make_move_iterator(flatpak.end()));
    const std::vector<App> apps = groupOffers(std::move(offers));

    // Arquivo novo + troca atômica: a interface nunca vê um catálogo pela metade
    const std::string temporary = database + ".new";
    ::unlink(temporary.c_str());
    try {
        write(temporary, apps, fingerprint);
    } catch (const std::exception &e) {
        ::unlink(temporary.c_str());
        return fail("database", e.what());
    }
    if (::rename(temporary.c_str(), database.c_str()) != 0)
        return fail("database", "rename");
    Json().str("event", "index").flag("changed", true).num("apps", static_cast<int64_t>(apps.size())).print();
    return 0;
}
