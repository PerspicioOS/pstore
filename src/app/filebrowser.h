// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

// Estado do seletor de arquivos da PStore (qml/dialogs/FilePicker.qml)
class FileBrowser : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(QString displayFolder READ displayFolder NOTIFY folderChanged)
    Q_PROPERTY(bool canGoUp READ canGoUp NOTIFY folderChanged)
    Q_PROPERTY(bool readable READ readable NOTIFY entriesChanged)
    Q_PROPERTY(bool appImagesOnly READ appImagesOnly WRITE setAppImagesOnly NOTIFY appImagesOnlyChanged)
    Q_PROPERTY(QVariantList entries READ entries NOTIFY entriesChanged)     // name, path, dir, size, modified
    Q_PROPERTY(QVariantList places READ places NOTIFY placesChanged)        // name, path, kind

public:
    explicit FileBrowser(QObject *parent = nullptr);

    QString folder() const { return m_folder; }
    void setFolder(const QString &folder);
    QString displayFolder() const;
    bool canGoUp() const { return m_folder != u'/'; }
    bool readable() const { return m_readable; }
    bool appImagesOnly() const { return m_appImagesOnly; }
    void setAppImagesOnly(bool v);
    QVariantList entries() const { return m_entries; }
    QVariantList places() const { return m_places; }

    Q_INVOKABLE void up();
    Q_INVOKABLE void reload();
    Q_INVOKABLE void reloadPlaces();     // dispositivos conectados ou retirados

signals:
    void folderChanged();
    void entriesChanged();
    void appImagesOnlyChanged();
    void placesChanged();

private:
    QString m_folder;
    bool m_readable = true;
    bool m_appImagesOnly = true;
    QVariantList m_entries;
    QVariantList m_places;
};
