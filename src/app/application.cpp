// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "application.h"

#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QLocale>
#include <QQmlComponent>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace {
App *g_instance = nullptr;
}

App::App(QObject *parent) : QObject(parent) { g_instance = this; }
App *App::instance() { return g_instance; }

App *App::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    return g_instance;
}

QUrl App::downloadsFolder() const
{
    return QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
}

QString App::iconUrl(const QString &icon) const
{
    if (icon.startsWith(u'/'))
        return QUrl::fromLocalFile(icon).toString(QUrl::FullyEncoded);
    if (icon.startsWith("theme:"_L1))
        return "image://icon/"_L1 + icon.mid(6);
    if (icon.startsWith("data:"_L1) || icon.startsWith("qrc:"_L1))
        return icon;
    return u"image://icon/application-x-executable"_s;
}

QString App::formatSize(double bytes) const { return QLocale().formattedDataSize(qint64(bytes), 1, QLocale::DataSizeTraditionalFormat); }

QString App::displayPath(const QString &path) const
{
    return path.startsWith(QDir::homePath() + u'/') ? u'~' + path.mid(QDir::homePath().size()) : path;
}

void App::openLink(const QString &url)
{
    const QUrl u(url);
    if (u.scheme() == "https"_L1 || u.scheme() == "http"_L1)
        QDesktopServices::openUrl(u);
}

void App::openSettings(const QString &page)
{
    if (!m_settings) {
        QQmlComponent component(m_engine, u"PStore"_s, u"SettingsWindow"_s);
        m_settings = qobject_cast<QQuickWindow *>(component.create());
        if (!m_settings) {
            qWarning().noquote() << component.errorString();
            return;
        }
        QJSEngine::setObjectOwnership(m_settings, QJSEngine::CppOwnership);
        m_settings->setTransientParent(m_window);
    }
    if (!page.isEmpty())
        m_settings->setProperty("page", page);
    m_settings->show();
    m_settings->raise();
    m_settings->requestActivate();
}

void App::raiseMainWindow()
{
    if (!m_window)
        return;
    if (m_window->visibility() == QWindow::Minimized)
        m_window->showNormal();
    m_window->raise();
    m_window->requestActivate();
}

QString App::imageCacheDir() { return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + u"/images"_s; }

QString App::imageCacheSize() const
{
    qint64 total = 0;
    for (QDirIterator it(imageCacheDir(), QDir::Files, QDirIterator::Subdirectories); it.hasNext();)
        total += it.nextFileInfo().size();
    return formatSize(double(total));
}

void App::clearImageCache()
{
    QDir(imageCacheDir()).removeRecursively();
    emit notify(tr("Imagens apagadas."));
}
