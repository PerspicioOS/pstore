// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "catalog.h"

#include <QList>
#include <QStringList>
#include <QVariantMap>

// Aplicativos nativos do Perspicio OS: os dados fixos (data/native.json) combinados com o estado
// real do computador. É o único lugar que conhece esses aplicativos; a interface só mostra.
//
// Futuro repositório APT assinado: basta ele existir entre as fontes do sistema, com metadados
// AppStream e uma origem que contenha "origin" do JSON. Nada aqui o configura ou o pressupõe.
class NativeCatalog
{
public:
    struct App
    {
        QString package, name, id, executable, desktopId, description, repository;
        QStringList formerPackages;
    };

    explicit NativeCatalog(const QByteArray &json);

    const QList<App> &apps() const { return m_apps; }
    // Para a interface: dados do aplicativo, installed, installedVersion, available e o necessário
    // para abrir ou instalar (format, ref, scope, desktopId, requiredOrigin)
    QVariantMap state(const App &app, const CatalogDb &db) const;
    bool isInstalled(const QString &package, const CatalogDb &db) const;

private:
    QString m_origin;
    QList<App> m_apps;
};
