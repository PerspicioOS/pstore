// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "core/catalog.h"

#include <QAbstractListModel>
#include <QQmlEngine>

// Lista de aplicativos do catálogo local, lida aos poucos conforme a rolagem
class AppListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY queryChanged)
    Q_PROPERTY(int category READ category WRITE setCategory NOTIFY queryChanged)
    Q_PROPERTY(QString format READ format WRITE setFormat NOTIFY queryChanged)
    Q_PROPERTY(bool installedOnly READ installedOnly WRITE setInstalledOnly NOTIFY queryChanged)
    Q_PROPERTY(QStringList keys READ keys WRITE setKeys NOTIFY queryChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY queryChanged)
    Q_PROPERTY(int total READ total NOTIFY totalChanged)

public:
    enum Role { IdRole = Qt::UserRole + 1, NameRole, SummaryRole, IconRole, FormatsRole, InstalledRole };

    explicit AppListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    bool canFetchMore(const QModelIndex &parent) const override { return !parent.isValid() && m_rows.size() < m_total; }
    void fetchMore(const QModelIndex &parent) override;

    QString search() const { return m_query.text; }
    void setSearch(const QString &v) { if (v != m_query.text) { m_query.text = v; changed(); } }
    int category() const { return int(m_query.category); }
    void setCategory(int v) { if (uint(v) != m_query.category) { m_query.category = uint(v); changed(); } }
    QString format() const { return m_query.format; }
    void setFormat(const QString &v) { if (v != m_query.format) { m_query.format = v; changed(); } }
    bool installedOnly() const { return m_query.installedOnly; }
    void setInstalledOnly(bool v) { if (v != m_query.installedOnly) { m_query.installedOnly = v; changed(); } }
    QStringList keys() const { return m_query.keys; }
    void setKeys(const QStringList &v) { if (v != m_query.keys) { m_query.keys = v; changed(); } }
    bool enabled() const { return m_enabled; }
    void setEnabled(bool v) { if (v != m_enabled) { m_enabled = v; changed(); } }
    int total() const { return m_total; }

signals:
    void queryChanged();
    void totalChanged();

private:
    void changed();
    void reload();
    void refresh();
    CatalogDb::Query m_query;
    QList<CatalogDb::Row> m_rows;
    int m_total = 0;
    bool m_enabled = true;
    bool m_pending = false;
};
