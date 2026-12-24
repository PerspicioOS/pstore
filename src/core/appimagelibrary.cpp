// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "appimagelibrary.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSqlError>
#include <QSqlQuery>
#include <QStorageInfo>
#include <QUuid>

#include <sys/stat.h>

using namespace Qt::StringLiterals;

namespace {

constexpr auto kColumns = "id,name,version,comment,categories,wmclass,path,icon,sha256,size,trusted,added,"
    "rowid,trusted_sha256,trusted_stat,desktop_id,appstream_id,summary,description,license,developer,homepage,screenshots,metadata"_L1;
constexpr auto kInsertColumns = "id,name,version,comment,categories,wmclass,path,icon,sha256,size,trusted,added,"
    "trusted_sha256,trusted_stat,desktop_id,appstream_id,summary,description,license,developer,homepage,screenshots,metadata"_L1;

QString tr_(const char *s) { return QCoreApplication::translate("AppImageLibrary", s); }

AppImageLibrary::Entry readEntry(const QSqlQuery &q)
{
    AppImageLibrary::Entry e;
    e.id = q.value(0).toString();
    e.name = q.value(1).toString();
    e.version = q.value(2).toString();
    e.comment = q.value(3).toString();
    e.categories = q.value(4).toString();
    e.wmClass = q.value(5).toString();
    e.path = q.value(6).toString();
    e.icon = q.value(7).toString();
    e.sha256 = q.value(8).toByteArray();
    e.size = q.value(9).toLongLong();
    e.trusted = q.value(10).toBool();
    e.added = QDateTime::fromSecsSinceEpoch(q.value(11).toLongLong());
    e.rowid = q.value(12).toLongLong();
    e.trustedSha256 = q.value(13).toByteArray();
    e.trustedStat = q.value(14).toString();
    e.desktopId = q.value(15).toString();
    e.appstreamId = q.value(16).toString();
    e.summary = q.value(17).toString();
    e.description = q.value(18).toString();
    e.license = q.value(19).toString();
    e.developer = q.value(20).toString();
    e.homepage = q.value(21).toString();
    for (const QJsonValue &v : QJsonDocument::fromJson(q.value(22).toByteArray()).array())
        e.screenshots << v.toString();
    e.metadata = q.value(23).toInt();
    // Sem o registro do conteúdo confirmado, não há confiança
    e.trusted = e.trusted && !e.trustedSha256.isEmpty();
    return e;
}

// Um valor de .desktop ocupa uma linha só
QString desktopValue(QString v)
{
    static const QRegularExpression control(u"[\\x00-\\x1f]"_s);
    v.replace(control, u" "_s);
    return v.replace(u'\\', u"\\\\"_s);
}

}   // namespace

bool AppImageLibrary::Entry::missing() const { return !QFileInfo(path).isFile(); }

AppImageLibrary::AppImageLibrary(const QString &dataDir, const QString &applications)
    : m_data(dataDir)
    , m_applications(applications)
    , m_connection(u"appimages-"_s + QUuid::createUuid().toString(QUuid::Id128))
{
    QDir().mkpath(m_data + u"/pstore/icons"_s);
    m_db = QSqlDatabase::addDatabase(u"QSQLITE"_s, m_connection);
    m_db.setDatabaseName(m_data + u"/pstore/appimages.db"_s);
    m_db.setConnectOptions(u"QSQLITE_BUSY_TIMEOUT=2000"_s);
    m_db.open();
    QSqlQuery q(m_db);
    q.exec(u"CREATE TABLE IF NOT EXISTS appimages(id TEXT PRIMARY KEY, name TEXT NOT NULL, version TEXT, comment TEXT,"
           " categories TEXT, wmclass TEXT, path TEXT NOT NULL, icon TEXT, sha256 TEXT NOT NULL, size INTEGER,"
           " trusted INTEGER NOT NULL DEFAULT 0, added INTEGER NOT NULL)"_s);
    migrate();
}

// Versão 1 (PStore 0.1.4): metadados AppStream e confiança ligada ao conteúdo. Quem já tinha
// confirmado continua confiando no conteúdo importado; se o arquivo mudou desde então, a
// próxima abertura pede confirmação de novo.
void AppImageLibrary::migrate()
{
    {
        QSqlQuery version(m_db);
        if (!version.exec(u"PRAGMA user_version"_s) || !version.next() || version.value(0).toInt() >= 1)
            return;
    }
    if (!m_db.transaction())
        return;
    QSqlQuery q(m_db);
    for (const char *column : {"trusted_sha256 TEXT NOT NULL DEFAULT ''", "trusted_stat TEXT NOT NULL DEFAULT ''",
                               "desktop_id TEXT NOT NULL DEFAULT ''", "appstream_id TEXT NOT NULL DEFAULT ''",
                               "summary TEXT NOT NULL DEFAULT ''", "description TEXT NOT NULL DEFAULT ''",
                               "license TEXT NOT NULL DEFAULT ''", "developer TEXT NOT NULL DEFAULT ''",
                               "homepage TEXT NOT NULL DEFAULT ''", "screenshots TEXT NOT NULL DEFAULT '[]'",
                               "metadata INTEGER NOT NULL DEFAULT 0"})
        q.exec("ALTER TABLE appimages ADD COLUMN "_L1 + QLatin1StringView(column));     // já existentes: ignorado
    q.exec(u"UPDATE appimages SET trusted_sha256=sha256 WHERE trusted=1 AND trusted_sha256=''"_s);
    q.exec(u"PRAGMA user_version=1"_s);
    if (!m_db.commit())
        return;
    // O menu passa a sempre conferir o arquivo antes de abrir
    for (const Entry &e : entries())
        writeDesktop(e);
}

AppImageLibrary::~AppImageLibrary()
{
    m_db.close();
    m_db = {};
    QSqlDatabase::removeDatabase(m_connection);
}

QList<AppImageLibrary::Entry> AppImageLibrary::entries() const
{
    QList<Entry> list;
    QSqlQuery q(m_db);
    q.exec("SELECT "_L1 + kColumns + " FROM appimages ORDER BY name COLLATE NOCASE, added"_L1);
    while (q.next())
        list.append(readEntry(q));
    return list;
}

AppImageLibrary::Entry AppImageLibrary::entry(const QString &id) const
{
    QSqlQuery q(m_db);
    q.prepare("SELECT "_L1 + kColumns + " FROM appimages WHERE id=?"_L1);
    q.addBindValue(id);
    return q.exec() && q.next() ? readEntry(q) : Entry();
}

AppImageLibrary::Entry AppImageLibrary::findIdentical(const QByteArray &sha256) const
{
    for (const Entry &e : entries())
        if (e.sha256 == sha256)
            return e;
    return {};
}

QList<AppImageLibrary::Entry> AppImageLibrary::findByName(const QString &name) const
{
    QList<Entry> list;
    for (const Entry &e : entries())
        if (e.name.compare(name, Qt::CaseInsensitive) == 0)
            list.append(e);
    return list;
}

bool AppImageLibrary::save(const Entry &e)
{
    QSqlQuery q(m_db);
    // UPSERT mantém o rowid, que é o identificador do aplicativo na loja
    q.prepare("INSERT INTO appimages("_L1 + kInsertColumns + ") VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)"
              " ON CONFLICT(id) DO UPDATE SET name=excluded.name, version=excluded.version, comment=excluded.comment,"
              " categories=excluded.categories, wmclass=excluded.wmclass, path=excluded.path, icon=excluded.icon,"
              " sha256=excluded.sha256, size=excluded.size, trusted=excluded.trusted, added=excluded.added,"
              " trusted_sha256=excluded.trusted_sha256, trusted_stat=excluded.trusted_stat, desktop_id=excluded.desktop_id,"
              " appstream_id=excluded.appstream_id, summary=excluded.summary, description=excluded.description,"
              " license=excluded.license, developer=excluded.developer, homepage=excluded.homepage,"
              " screenshots=excluded.screenshots, metadata=excluded.metadata"_L1);
    const bool trusted = e.trusted && !e.trustedSha256.isEmpty();
    const QVariantList values{e.id, e.name, e.version, e.comment, e.categories, e.wmClass, e.path, e.icon,
                              QString::fromLatin1(e.sha256), e.size, trusted ? 1 : 0, e.added.toSecsSinceEpoch(),
                              QString::fromLatin1(trusted ? e.trustedSha256 : QByteArray()) + ""_L1, (trusted ? e.trustedStat : QString()) + ""_L1,
                              // Colunas NOT NULL: texto vazio, nunca nulo
                              e.desktopId + ""_L1, e.appstreamId + ""_L1, e.summary + ""_L1, e.description + ""_L1,
                              e.license + ""_L1, e.developer + ""_L1, e.homepage + ""_L1,
                              QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(e.screenshots)).toJson(QJsonDocument::Compact)),
                              e.metadata};
    for (const QVariant &v : values)
        q.addBindValue(v);
    if (q.exec())
        return true;
    qWarning("PStore: %s", qPrintable(q.lastError().text()));
    return false;
}

QString AppImageLibrary::safeFileName(const QString &name)
{
    QString out;
    for (const QChar c : name)
        out += c.isLetterOrNumber() || c == u'-' || c == u'.' || c == u'+' ? c : u'_';
    static const QRegularExpression dots(u"^[._]+|[._]+$"_s);
    out.remove(dots);
    out.truncate(80);
    return out.isEmpty() ? u"AppImage"_s : out;
}

QString AppImageLibrary::desktopFile(const QString &id) const
{
    return m_data + u"/applications/pstore-appimage-"_s + id + u".desktop"_s;
}

QString AppImageLibrary::writeIcon(const QString &id, const AppImageFile::Info &info) const
{
    if (info.icon.isEmpty())
        return {};
    const QString path = m_data + u"/pstore/icons/"_s + id + u'.' + info.iconSuffix;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(info.icon) != info.icon.size() || !f.commit())
        return {};
    return path;
}

bool AppImageLibrary::writeDesktop(const Entry &e) const
{
    QDir().mkpath(m_data + u"/applications"_s);
    // O menu sempre passa pela PStore: ela confere se o arquivo ainda é o que o usuário confirmou
    // e abre direto, sem mostrar a janela; só pergunta na primeira vez ou se o arquivo mudou.
    const QString exec = "pstore --run-appimage "_L1 + e.id;
    QString text = u"[Desktop Entry]\nType=Application\nVersion=1.5\n"_s;
    text += "Name="_L1 + desktopValue(e.name) + u'\n';
    if (!e.comment.isEmpty())
        text += "Comment="_L1 + desktopValue(e.comment) + u'\n';
    text += "Exec="_L1 + exec + u'\n';
    text += "Icon="_L1 + (e.icon.isEmpty() ? u"application-x-executable"_s : desktopValue(e.icon)) + u'\n';
    QString categories = desktopValue(e.categories);
    if (categories.isEmpty())
        categories = u"Utility;"_s;
    if (!categories.endsWith(u';'))
        categories += u';';
    text += "Categories="_L1 + categories + u'\n';
    if (!e.wmClass.isEmpty())
        text += "StartupWMClass="_L1 + desktopValue(e.wmClass) + u'\n';
    text += "Terminal=false\nX-PStore-AppImage="_L1 + e.id + u'\n';
    QSaveFile f(desktopFile(e.id));
    return f.open(QIODevice::WriteOnly) && f.write(text.toUtf8()) > 0 && f.commit();
}

QString AppImageLibrary::placeFile(const QString &source, const QString &target, bool move, const QByteArray &sha256, const Progress &progress) const
{
    const qint64 size = QFileInfo(source).size();
    if (move && QFile::rename(source, target)) {          // mesmo disco: instantâneo
        QFile::setPermissions(target, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
        return {};
    }
    const QStorageInfo disk(m_applications);
    if (disk.isValid() && disk.bytesAvailable() < size)
        return tr_("Não há espaço livre suficiente no disco.");
    QFile in(source);
    QSaveFile out(target);
    if (!in.open(QIODevice::ReadOnly))
        return tr_("Não foi possível ler o arquivo.");
    if (!out.open(QIODevice::WriteOnly))
        return tr_("Não foi possível gravar em %1.").arg(m_applications);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray buffer(1024 * 1024, Qt::Uninitialized);
    qint64 done = 0;
    while (!in.atEnd()) {
        const qint64 n = in.read(buffer.data(), buffer.size());
        if (n < 0 || out.write(buffer.constData(), n) != n)
            return tr_("A cópia falhou. O arquivo original não foi alterado.");
        hash.addData(QByteArrayView(buffer.constData(), n));
        done += n;
        if (progress && !progress(size > 0 ? int(done * 100 / size) : 100))
            return u"cancelled"_s;
    }
    // O que foi analisado e mostrado ao usuário tem que ser exatamente o que foi copiado
    if (hash.result().toHex() != sha256)
        return tr_("O arquivo mudou durante a importação. Tente de novo.");
    out.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
    if (!out.commit())
        return tr_("Não foi possível gravar em %1.").arg(m_applications);
    if (move)
        QFile::remove(source);
    return {};
}

QString AppImageLibrary::import(const QString &source, const AppImageFile::Info &info, bool move, const Progress &progress, QString *newId)
{
    if (!info.valid)
        return info.error;
    if (!QDir().mkpath(m_applications))
        return tr_("Não foi possível criar a pasta %1.").arg(m_applications);

    Entry e;
    e.id = QUuid::createUuid().toString(QUuid::Id128).left(12);
    const QString base = m_applications + u'/' + safeFileName(info.name)
                       + (info.version.isEmpty() ? QString() : u'-' + safeFileName(info.version));
    if (QFileInfo(source).canonicalPath() == QFileInfo(m_applications).canonicalFilePath()) {
        e.path = QFileInfo(source).absoluteFilePath();     // já está na pasta: só registra
        for (const Entry &x : entries())
            if (x.path == e.path)
                return tr_("Este arquivo já está na lista.");
    } else {
        e.path = base + u".AppImage"_s;
        for (int i = 2; QFileInfo::exists(e.path); ++i)
            e.path = base + u"-%1.AppImage"_s.arg(i);
        if (const QString error = placeFile(source, e.path, move, info.sha256, progress); !error.isEmpty())
            return error;
    }
    e.name = info.name;
    e.version = info.version;
    e.comment = info.comment;
    e.categories = info.categories;
    e.wmClass = info.wmClass;
    e.sha256 = info.sha256;
    e.size = info.size;
    e.added = QDateTime::currentDateTime();
    e.desktopId = info.desktopId;
    e.appstreamId = info.appstreamId;
    e.summary = info.summary;
    e.description = info.description;
    e.license = info.license;
    e.developer = info.developer;
    e.homepage = info.homepage;
    e.screenshots = info.screenshots;
    e.metadata = kMetadataVersion;
    e.icon = writeIcon(e.id, info);
    if (!save(e) || !writeDesktop(e))
        return tr_("O arquivo foi copiado, mas não pôde ser registrado no menu.");
    if (newId)
        *newId = e.id;
    return {};
}

QString AppImageLibrary::replace(const QString &id, const QString &source, const AppImageFile::Info &info, bool move, const Progress &progress)
{
    Entry e = entry(id);
    if (!e.isValid())
        return tr_("O AppImage não está mais na lista.");
    if (!info.valid)
        return info.error;
    if (QFileInfo(source).canonicalFilePath() == QFileInfo(e.path).canonicalFilePath())
        return tr_("Este arquivo já está na lista.");
    const QString base = m_applications + u'/' + safeFileName(e.name) + (info.version.isEmpty() ? QString() : u'-' + safeFileName(info.version));
    QString target = base + u".AppImage"_s;
    for (int i = 2; QFileInfo::exists(target); ++i)
        target = base + u"-%1.AppImage"_s.arg(i);
    // Primeiro a versão nova fica pronta; só então a antiga vai para a lixeira
    if (const QString error = placeFile(source, target, move, info.sha256, progress); !error.isEmpty())
        return error;
    const QString old = e.path;
    e.path = target;
    e.version = info.version;
    e.sha256 = info.sha256;
    e.size = info.size;
    e.trusted = false;                   // conteúdo novo: nova confirmação
    e.trustedSha256.clear();
    e.trustedStat.clear();
    e.comment = info.comment.isEmpty() ? e.comment : info.comment;
    e.desktopId = info.desktopId;
    e.appstreamId = info.appstreamId;
    e.summary = info.summary;
    e.description = info.description;
    e.license = info.license;
    e.developer = info.developer;
    e.homepage = info.homepage;
    e.screenshots = info.screenshots;
    e.metadata = kMetadataVersion;
    if (const QString icon = writeIcon(id, info); !icon.isEmpty()) {
        if (!e.icon.isEmpty() && e.icon != icon)
            QFile::remove(e.icon);
        e.icon = icon;
    }
    if (!save(e) || !writeDesktop(e))
        return tr_("O arquivo foi copiado, mas não pôde ser registrado no menu.");
    if (QFileInfo::exists(old) && !QFile::moveToTrash(old))
        return tr_("A nova versão está pronta. A antiga não pôde ir para a lixeira e continua em %1.").arg(old);
    return {};
}

QString AppImageLibrary::remove(const QString &id)
{
    const Entry e = entry(id);
    if (!e.isValid())
        return tr_("O AppImage não está mais na lista.");
    if (!e.missing() && !QFile::moveToTrash(e.path))
        return tr_("O arquivo não pôde ir para a lixeira e nada foi removido.");
    QFile::remove(desktopFile(id));
    if (!e.icon.isEmpty())
        QFile::remove(e.icon);
    QSqlQuery q(m_db);
    q.prepare(u"DELETE FROM appimages WHERE id=?"_s);
    q.addBindValue(id);
    q.exec();
    return {};
}

QString AppImageLibrary::fileSignature(const QString &path)
{
    struct stat st = {};
    if (::stat(QFile::encodeName(path).constData(), &st) != 0)
        return {};
    return u"%1:%2:%3:%4.%5:%6.%7"_s.arg(st.st_dev).arg(st.st_ino).arg(st.st_size)
        .arg(st.st_mtim.tv_sec).arg(st.st_mtim.tv_nsec).arg(st.st_ctim.tv_sec).arg(st.st_ctim.tv_nsec);
}

bool AppImageLibrary::launch(const QString &path)
{
    QProcess p;
    p.setProgram(path);
    p.setWorkingDirectory(QDir::homePath());
    p.setStandardInputFile(QProcess::nullDevice());
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    return p.startDetached();
}

QByteArray AppImageLibrary::hashFile(const QString &path)
{
    QFile f(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!f.open(QIODevice::ReadOnly) || !hash.addData(&f))
        return {};
    return hash.result().toHex();
}

bool AppImageLibrary::trust(const QString &id)
{
    Entry e = entry(id);
    if (!e.isValid() || e.missing())
        return false;
    // Permissão primeiro (ela muda a assinatura do arquivo). A assinatura vem antes da leitura:
    // se o arquivo mudar durante a soma, a próxima abertura confere o conteúdo de novo.
    if (!QFile::setPermissions(e.path, QFile::permissions(e.path) | QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther))
        return false;
    const QString signature = fileSignature(e.path);
    const QByteArray sha = hashFile(e.path);
    if (sha.isEmpty() || signature.isEmpty())
        return false;
    e.trusted = true;
    e.trustedSha256 = sha;
    e.trustedStat = fileSignature(e.path) == signature ? signature : QString();
    return save(e) && writeDesktop(e);
}

AppImageLibrary::Check AppImageLibrary::verify(const QString &id)
{
    Entry e = entry(id);
    if (!e.isValid())
        return Check::Unknown;
    if (e.missing())
        return Check::Missing;
    if (!e.trusted)
        return Check::NotTrusted;
    const QString signature = fileSignature(e.path);
    if (!signature.isEmpty() && signature == e.trustedStat)
        return Check::Trusted;
    // Algo mudou no sistema de arquivos (ou é a primeira conferência): vale o conteúdo
    const QByteArray sha = hashFile(e.path);
    if (!sha.isEmpty() && sha == e.trustedSha256) {
        e.trustedStat = fileSignature(e.path) == signature ? signature : QString();
        save(e);
        return Check::Trusted;
    }
    // Não abre. O registro da confirmação antiga fica: até o usuário confirmar o conteúdo novo,
    // toda tentativa (pelo menu ou pela loja) mostra que o arquivo foi alterado.
    return Check::Changed;
}

bool AppImageLibrary::setMetadata(const QString &id, const AppImageFile::Info &info)
{
    Entry e = entry(id);
    if (!e.isValid() || !info.valid)
        return false;
    e.desktopId = info.desktopId;
    e.appstreamId = info.appstreamId;
    e.summary = info.summary;
    e.description = info.description;
    e.license = info.license;
    e.developer = info.developer;
    e.homepage = info.homepage;
    e.screenshots = info.screenshots;
    e.metadata = kMetadataVersion;
    return save(e);
}
