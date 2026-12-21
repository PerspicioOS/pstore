// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "nativecatalog.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

using namespace Qt::StringLiterals;

NativeCatalog::NativeCatalog(const QByteArray &json)
{
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    m_origin = root.value("origin"_L1).toString();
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

// Um pacote do Debian com o mesmo nome não é o aplicativo do Perspicio OS: confere o mantenedor
bool NativeCatalog::isInstalled(const QString &package, const CatalogDb &db) const
{
    return db.isOpen() && !db.installedVersion(u"deb"_s, package).isEmpty()
        && db.installedOrigin(u"deb"_s, package).contains("Perspicio"_L1);
}

QVariantMap NativeCatalog::state(const App &app, const CatalogDb &db) const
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

    // Ícone oficial embutido; sem ele, o do próprio aplicativo instalado
    const QString bundled = u":/pstore/icons/native/"_s + app.package + u".svg"_s;
    const QString icon = QFile::exists(bundled) ? u"qrc"_s + bundled
                       : u"theme:"_s + (installed ? ref : u"image-x-generic"_s);

    return {{u"package"_s, app.package}, {u"name"_s, app.name}, {u"id"_s, app.id}, {u"description"_s, app.description},
            {u"icon"_s, icon}, {u"format"_s, u"deb"_s}, {u"scope"_s, QString()}, {u"ref"_s, ref}, {u"desktopId"_s, desktopId},
            {u"installed"_s, installed}, {u"installedVersion"_s, installed ? db.installedVersion(u"deb"_s, ref) : QString()},
            {u"available"_s, db.isOpen() && !m_origin.isEmpty() && db.hasOffer(app.package, m_origin)},
            {u"requiredOrigin"_s, m_origin}};
}
