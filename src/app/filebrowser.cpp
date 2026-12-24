// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "filebrowser.h"

#include "core/filelisting.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>

using namespace Qt::StringLiterals;

FileBrowser::FileBrowser(QObject *parent)
    : QObject(parent)
{
    reloadPlaces();
}

void FileBrowser::setFolder(const QString &folder)
{
    // Aceita caminho ou endereço file:
    const QString local = folder.startsWith("file:"_L1) ? QUrl(folder).toLocalFile() : folder;
    QString path = QDir::cleanPath(QFileInfo(local.isEmpty() ? QDir::homePath() : local).absoluteFilePath());
    if (!QFileInfo(path).isDir())
        path = QDir::homePath();
    if (path != m_folder) {
        m_folder = path;
        emit folderChanged();
    }
    reload();
}

QString FileBrowser::displayFolder() const
{
    const QString home = QDir::homePath();
    if (m_folder == home)
        return u"~"_s;
    return m_folder.startsWith(home + u'/') ? u'~' + m_folder.mid(home.size()) : m_folder;
}

void FileBrowser::setAppImagesOnly(bool v)
{
    if (v == m_appImagesOnly)
        return;
    m_appImagesOnly = v;
    emit appImagesOnlyChanged();
    reload();
}

void FileBrowser::up()
{
    if (canGoUp())
        setFolder(QFileInfo(m_folder).path());
}

void FileBrowser::reload()
{
    m_entries.clear();
    for (const FileListing::Item &i : FileListing::list(m_folder, m_appImagesOnly, &m_readable))
        m_entries.append(QVariantMap{{u"name"_s, i.name}, {u"path"_s, i.path}, {u"dir"_s, i.dir},
                                     {u"size"_s, i.size}, {u"modified"_s, i.modified}});
    emit entriesChanged();
}

void FileBrowser::reloadPlaces()
{
    m_places.clear();
    for (const FileListing::Place &p : FileListing::places(QDir::homePath(), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)))
        m_places.append(QVariantMap{{u"name"_s, p.name}, {u"path"_s, p.path}, {u"kind"_s, p.kind}});
    emit placesChanged();
}
