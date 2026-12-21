// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "appimagelibrary.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSqlQuery>
#include <QStorageInfo>
#include <QUuid>

using namespace Qt::StringLiterals;

namespace {

constexpr auto kColumns = "id,name,version,comment,categories,wmclass,path,icon,sha256,size,trusted,added"_L1;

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
    return e;
}

// Um valor de .desktop ocupa uma linha só
QString desktopValue(QString v)
{
    static const QRegularExpression control(u"[\\x00-\\x1f]"_s);
    v.replace(control, u" "_s);
    return v.replace(u'\\', u"\\\\"_s);
}

// Argumento de Exec= entre aspas, conforme a especificação (e "%" dobrado)
QString execArgument(const QString &a)
{
    QString out;
    for (const QChar c : a) {
        if (c == u'"' || c == u'`' || c == u'$' || c == u'\\')
            out += u"\\\\"_s;                 // a barra é interpretada duas vezes: valor e argumento
        if (c == u'\\')
            out += u"\\"_s;
        out += c == u'%' ? u"%%"_s : QString(c);
    }
    return u'"' + out + u'"';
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
    q.prepare("INSERT OR REPLACE INTO appimages("_L1 + kColumns + ") VALUES(?,?,?,?,?,?,?,?,?,?,?,?)"_L1);
    const QVariantList values{e.id, e.name, e.version, e.comment, e.categories, e.wmClass, e.path, e.icon,
                              QString::fromLatin1(e.sha256), e.size, e.trusted ? 1 : 0, e.added.toSecsSinceEpoch()};
    for (const QVariant &v : values)
        q.addBindValue(v);
    return q.exec();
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
    // Antes da primeira confirmação o menu passa pela PStore, que pergunta. Depois aponta direto
    // para o arquivo e continua funcionando mesmo sem a PStore.
    const QString exec = e.trusted ? execArgument(e.path) : "pstore --run-appimage "_L1 + e.id;
    QString text = u"[Desktop Entry]\nType=Application\nVersion=1.5\n"_s;
    text += "Name="_L1 + desktopValue(e.name) + u'\n';
    if (!e.comment.isEmpty())
        text += "Comment="_L1 + desktopValue(e.comment) + u'\n';
    text += "Exec="_L1 + exec + u'\n';
    if (e.trusted)
        text += "TryExec="_L1 + desktopValue(e.path) + u'\n';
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
    e.trusted = false;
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

bool AppImageLibrary::trust(const QString &id)
{
    Entry e = entry(id);
    if (!e.isValid() || e.missing())
        return false;
    if (!QFile::setPermissions(e.path, QFile::permissions(e.path) | QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther))
        return false;
    e.trusted = true;
    return save(e) && writeDesktop(e);
}
