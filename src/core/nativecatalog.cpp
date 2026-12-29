// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "nativecatalog.h"

#include <QDir>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

using namespace Qt::StringLiterals;

NativeCatalog::NativeCatalog(const QByteArray &json)
{
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    m_origin = root.value("origin"_L1).toString();
    m_originLabel = root.value("originLabel"_L1).toString();
    m_aptOrigin = root.value("aptOrigin"_L1).toString();
    const QJsonArray list = root.value("apps"_L1).toArray();
    for (const QJsonValue &v : list) {
        const QJsonObject o = v.toObject();
        App a;
        a.package = o.value("package"_L1).toString();
        a.name = o.value("name"_L1).toString();
        a.id = o.value("id"_L1).toString();
        a.executable = o.value("executable"_L1).toString();
        a.desktopId = o.value("desktopId"_L1).toString();
        a.description = o.value("description"_L1).toString();
        a.repository = o.value("repository"_L1).toString();
        const QJsonArray former = o.value("formerPackages"_L1).toArray();
        for (const QJsonValue &f : former)
            a.formerPackages << f.toString();
        m_apps.append(a);
    }
}

QStringList NativeCatalog::packageNames() const
{
    QStringList names;
    for (const App &a : m_apps)
        names << a.package << a.formerPackages;
    return names;
}

bool NativeCatalog::isOfficialOrigin(const QString &origin) const
{
    return !m_origin.isEmpty() && origin.contains(m_origin, Qt::CaseInsensitive);
}

QString NativeCatalog::originLabel(const QString &origin) const
{
    return isOfficialOrigin(origin) && !m_originLabel.isEmpty() ? m_originLabel : origin;
}

// Campos de um Release/InRelease (assinatura em volta, se houver, é ignorada: o APT já a conferiu)
static QHash<QByteArray, QByteArray> releaseFields(const QByteArray &data)
{
    QHash<QByteArray, QByteArray> fields;
    const QList<QByteArray> lines = data.split('\n');
    bool header = data.startsWith("-----BEGIN PGP SIGNED MESSAGE-----");
    for (const QByteArray &raw : lines) {
        const QByteArray line = raw.trimmed();
        if (header) {
            header = !line.isEmpty();                      // cabeçalho "Hash: …" até a linha vazia
            continue;
        }
        if (line.isEmpty() || line.startsWith("-----"))
            break;
        if (raw.startsWith(' '))
            continue;                                      // listas de somas de verificação
        const int colon = line.indexOf(':');
        if (colon > 0)
            fields.insert(line.left(colon).toLower(), line.mid(colon + 1).trimmed());
    }
    return fields;
}

// O apt-helper entende os formatos de compressão configurados pelo APT.
static QByteArray packagesData(const QString &path)
{
    constexpr int limit = 8 * 1024 * 1024;
    if (path.endsWith("_Packages"_L1)) {
        QFile file(path);
        if (file.open(QIODevice::ReadOnly) && file.size() <= limit)
            return file.readAll();
        return {};
    }
    QProcess reader;
    reader.start(u"/usr/lib/apt/apt-helper"_s, {u"cat-file"_s, path});
    if (!reader.waitForStarted(2000))
        return {};
    while (reader.state() != QProcess::NotRunning) {
        if (!reader.waitForReadyRead(3000) && reader.state() != QProcess::NotRunning)
            return {};
        if (reader.bytesAvailable() > limit)
            return {};
    }
    return reader.exitStatus() == QProcess::NormalExit && reader.exitCode() == 0
        ? reader.readAllStandardOutput() : QByteArray();
}

static void parsePackages(const QByteArray &data, NativeCatalog::AptIndex &index)
{
    static const QRegularExpression validPackage(u"^[a-z0-9][a-z0-9+.-]{1,127}$"_s);
    QString package, version, name, description;
    auto finish = [&] {
        if (!validPackage.match(package).hasMatch() || version.isEmpty())
            return;
        index.versions[package].append(version);
        if (name.isEmpty() || name.size() > 80 || description.isEmpty() || description.size() > 512
            || name.contains(u'<') || description.contains(u'<'))
            return;
        index.apps.append({package, name, u"org.perspicioos."_s + package, package,
                           package + u".desktop"_s, description,
                           u"https://github.com/PerspicioOS/"_s + package, {}});
    };
    for (const QByteArray &line : data.split('\n')) {
        auto value = [&] { return QString::fromUtf8(line.mid(line.indexOf(':') + 1).trimmed()); };
        if (line.isEmpty()) {
            finish();
            package.clear();
            version.clear();
            name.clear();
            description.clear();
        } else if (line.startsWith("Package:"))
            package = value();
        else if (line.startsWith("Version:"))
            version = value();
        else if (line.startsWith("X-PStore-Name:"))
            name = value();
        else if (line.startsWith("Description:"))
            description = value();
    }
    finish();
}

NativeCatalog NativeCatalog::withIndex(const AptIndex &index) const
{
    NativeCatalog result = *this;
    const QStringList names = packageNames();
    QSet<QString> known(names.begin(), names.end());
    for (const App &app : index.apps) {
        if (!known.contains(app.package)) {
            result.m_apps.append(app);
            known.insert(app.package);
        }
    }
    return result;
}

NativeCatalog::AptIndex NativeCatalog::readAptLists(const QString &dir) const
{
    AptIndex index;
    if (m_aptOrigin.isEmpty())
        return index;
    const QDir lists(dir);
    const QStringList names = lists.entryList(QDir::Files);
    for (const QString &name : names) {
        QString prefix;
        if (name.endsWith("_InRelease"_L1))
            prefix = name.chopped(9);
        else if (name.endsWith("_Release"_L1))
            prefix = name.chopped(7);
        else
            continue;
        QFile f(lists.filePath(name));
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const auto fields = releaseFields(f.read(64 * 1024));
        if (QString::fromUtf8(fields.value("origin")).compare(m_aptOrigin, Qt::CaseInsensitive) != 0)
            continue;
        index.found = true;
        // Packages do mesmo repositório (qualquer componente e arquitetura)
        for (const QString &other : names) {
            static const QRegularExpression packages(u"_Packages(?:[.](?:lz4|gz|xz|bz2|zst))?$"_s);
            if (other.startsWith(prefix) && packages.match(other).hasMatch())
                parsePackages(packagesData(lists.filePath(other)), index);
        }
    }
    return index;
}

// Um pacote do Debian com o mesmo nome não é o aplicativo do Perspicio OS: confere o mantenedor
bool NativeCatalog::isInstalled(const QString &package, const CatalogDb &db) const
{
    return db.isOpen() && !db.installedVersion(u"deb"_s, package).isEmpty()
        && db.installedOrigin(u"deb"_s, package).contains("Perspicio"_L1);
}

QVariantMap NativeCatalog::state(const App &app, const CatalogDb &db, const RepoPackages &repo) const
{
    // O pacote atual; se ele não estiver, o de nome antigo que ainda estiver instalado
    QString ref = app.package, desktopId = app.desktopId;
    if (!isInstalled(ref, db)) {
        for (const QString &former : app.formerPackages) {
            if (isInstalled(former, db)) {
                ref = former;
                desktopId = former + u".desktop"_s;
                break;
            }
        }
    }
    const bool installed = isInstalled(ref, db);

    // Ícone oficial embutido; sem ele, o do catálogo do repositório (aparece antes de instalar) e
    // depois o do próprio aplicativo instalado
    const QString bundled = u":/pstore/icons/native/"_s + app.package + u".svg"_s;
    QString icon = QFile::exists(bundled) ? u"qrc"_s + bundled : db.catalogIcon(app.package, m_origin);
    if (icon.isEmpty())
        icon = u"theme:"_s + (installed ? ref : u"application-x-executable"_s);

    const RepoPackage offered = repo.value(app.package);
    const QString installedVersion = installed ? db.installedVersion(u"deb"_s, ref) : QString();
    const bool replaces = installed && ref != app.package && !offered.id.isEmpty();
    // O candidato do APT só difere da versão instalada quando há outra a instalar
    const bool update = installed && !replaces && !offered.id.isEmpty() && offered.version != installedVersion;

    return {{u"package"_s, app.package}, {u"name"_s, app.name}, {u"id"_s, app.id}, {u"description"_s, app.description},
            {u"icon"_s, icon}, {u"format"_s, u"deb"_s}, {u"scope"_s, QString()}, {u"ref"_s, ref}, {u"desktopId"_s, desktopId},
            {u"installed"_s, installed}, {u"installedVersion"_s, installedVersion},
            {u"available"_s, !offered.id.isEmpty()}, {u"availableVersion"_s, offered.version},
            {u"updateId"_s, update ? offered.id : QString()}, {u"replaces"_s, replaces},
            {u"originLabel"_s, m_originLabel}, {u"requiredOrigin"_s, m_origin}};
}

QString NativeCatalog::installedLicense(const QString &package, const QString &docDir)
{
    QFile f(docDir + u'/' + package + u"/copyright"_s);
    if (package.isEmpty() || package.contains(u'/') || !f.open(QIODevice::ReadOnly))
        return {};
    // A licença do bloco "Files: *" (a do programa); sem ele, a primeira declarada
    QString first, stanzaFiles;
    while (!f.atEnd()) {
        const QByteArray raw = f.readLine(4096);
        const QByteArray line = raw.trimmed();
        if (line.isEmpty()) {
            stanzaFiles.clear();
        } else if (line.startsWith("Files:")) {
            stanzaFiles = QString::fromUtf8(line.mid(6).trimmed());
        } else if (line.startsWith("License:") && !raw.startsWith(' ')) {
            const QString license = QString::fromUtf8(line.mid(line.indexOf(':') + 1).trimmed()).left(120);
            if (license.isEmpty())
                continue;
            if (stanzaFiles == "*"_L1)
                return license;
            if (first.isEmpty() && !stanzaFiles.isEmpty())
                first = license;
        }
    }
    return first;
}
