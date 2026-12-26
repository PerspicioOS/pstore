// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "catalog.h"

#include <QHash>
#include <QList>
#include <QStringList>
#include <QVariantMap>

// Aplicativos nativos do Perspicio OS: a base embutida e o índice APT combinados com o estado
// real do computador. É o único lugar que conhece esses aplicativos; a interface só mostra.
//
// Repositório APT do Perspicio OS: o que ele oferece é consultado no PackageKit (que respeita as
// fontes e as assinaturas do APT) e chega aqui em RepoPackages. A PStore nunca o configura.
// A origem é reconhecida pelo campo Origin do repositório ("Perspicio OS" -> perspicio_os-…).
class NativeCatalog
{
public:
    struct App
    {
        QString package, name, id, executable, desktopId, description, repository;
        QStringList formerPackages;
    };

    struct RepoPackage
    {
        QString id;             // identificador do PackageKit
        QString version;
    };
    using RepoPackages = QHash<QString, RepoPackage>;      // nome do pacote -> versão no repositório

    // Listas que o próprio APT baixou e conferiu (Dir::State::lists). O repositório é reconhecido
    // pelo campo Origin do Release, sem depender de URL, Suite ou Codename.
    struct AptIndex
    {
        bool found = false;                                // há lista baixada do repositório
        QList<App> apps;
        QHash<QString, QStringList> versions;              // pacote -> versões publicadas
        bool lists(const QString &package, const QString &version) const
        { return versions.value(package).contains(version); }
    };
    AptIndex readAptLists(const QString &dir) const;
    NativeCatalog withIndex(const AptIndex &index) const;

    explicit NativeCatalog(const QByteArray &json);

    QString origin() const { return m_origin; }
    QString aptOrigin() const { return m_aptOrigin; }
    QStringList packageNames() const;                      // atuais e antigos
    bool isOfficialOrigin(const QString &origin) const;
    // "perspicio_os-alpha-main" -> "Perspicio OS"; outras origens ficam como estão
    QString originLabel(const QString &origin) const;

    const QList<App> &apps() const { return m_apps; }
    // Para a interface: dados do aplicativo, installed, installedVersion, available e o necessário
    // para abrir ou instalar (format, ref, scope, desktopId, requiredOrigin)
    // updateId: preenchido quando o repositório tem outra versão do pacote instalado;
    // replaces: o pacote instalado tem o nome antigo e o novo já está no repositório
    QVariantMap state(const App &app, const CatalogDb &db, const RepoPackages &repo) const;
    bool isInstalled(const QString &package, const CatalogDb &db) const;
    // Licença declarada pelo pacote instalado (/usr/share/doc/PACOTE/copyright, formato DEP-5)
    static QString installedLicense(const QString &package, const QString &docDir = QStringLiteral("/usr/share/doc"));

private:
    QString m_origin;
    QString m_originLabel;
    QString m_aptOrigin;
    QList<App> m_apps;
};
