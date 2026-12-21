// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "applistmodel.h"

#include "store.h"

namespace {
constexpr int kPage = 60;
}

AppListModel::AppListModel(QObject *parent)
    : QAbstractListModel(parent)
{
    connect(Store::instance(), &Store::catalogChanged, this, &AppListModel::refresh);
    changed();
}

void AppListModel::changed()
{
    emit queryChanged();
    // Várias propriedades mudam juntas ao montar a tela: uma consulta só, no fim
    if (!m_pending) {
        m_pending = true;
        QMetaObject::invokeMethod(this, &AppListModel::reload, Qt::QueuedConnection);
    }
}

void AppListModel::reload()
{
    m_pending = false;
    beginResetModel();
    m_rows.clear();
    m_total = 0;
    if (m_enabled) {
        m_total = Store::instance()->db().count(m_query);
        m_rows = Store::instance()->db().find(m_query, 0, kPage);
    }
    endResetModel();
    emit totalChanged();
}

// Depois de instalar ou remover: se a lista é a mesma, só atualiza os dados (sem perder a rolagem)
void AppListModel::refresh()
{
    if (!m_enabled)
        return;
    const int total = Store::instance()->db().count(m_query);
    const QList<CatalogDb::Row> rows = Store::instance()->db().find(m_query, 0, int(qMax<qsizetype>(kPage, m_rows.size())));
    bool same = total == m_total && rows.size() == m_rows.size();
    for (qsizetype i = 0; same && i < rows.size(); ++i)
        same = rows[i].key == m_rows[i].key;
    if (!same) {
        reload();
        return;
    }
    m_rows = rows;
    if (!m_rows.isEmpty())
        emit dataChanged(index(0), index(int(m_rows.size()) - 1));
}

void AppListModel::fetchMore(const QModelIndex &)
{
    const QList<CatalogDb::Row> more = Store::instance()->db().find(m_query, int(m_rows.size()), kPage);
    if (more.isEmpty()) {
        m_total = int(m_rows.size());
        return;
    }
    beginInsertRows({}, int(m_rows.size()), int(m_rows.size() + more.size()) - 1);
    m_rows += more;
    endInsertRows();
}

QVariant AppListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const CatalogDb::Row &r = m_rows.at(index.row());
    switch (role) {
    case IdRole: return r.id;
    case NameRole: case Qt::DisplayRole: return r.name;
    case SummaryRole: return r.summary;
    case IconRole: return r.icon;
    case FormatsRole: return r.formats;
    case InstalledRole: return r.installed;
    default: return {};
    }
}

QHash<int, QByteArray> AppListModel::roleNames() const
{
    return {{IdRole, "appId"}, {NameRole, "name"}, {SummaryRole, "summary"}, {IconRole, "icon"},
            {FormatsRole, "formats"}, {InstalledRole, "installed"}};
}
