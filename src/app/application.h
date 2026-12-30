// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QUrl>

// Utilidades para a interface. Exposto ao QML como "App".
class App : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QUrl downloadsFolder READ downloadsFolder CONSTANT)

public:
    explicit App(QObject *parent);
    static App *instance();
    static App *create(QQmlEngine *, QJSEngine *);
    void setEngine(QQmlEngine *e) { m_engine = e; }
    void setMainWindow(QQuickWindow *w) { m_window = w; }

    QString version() const { return QStringLiteral(PSTORE_VERSION); }
    QUrl downloadsFolder() const;
    // Caminho de arquivo, "theme:nome" ou "data:" -> endereço para Image
    Q_INVOKABLE QString iconUrl(const QString &icon) const;
    Q_INVOKABLE QString formatSize(double bytes) const;
    Q_INVOKABLE QString displayPath(const QString &path) const;
    Q_INVOKABLE void openLink(const QString &url);            // só http(s)
    Q_INVOKABLE void openSettings(const QString &page = QString());
    Q_INVOKABLE bool settingsActive() const { return m_settings && m_settings->isActive(); }
    Q_INVOKABLE QString imageCacheSize() const;
    Q_INVOKABLE void clearImageCache();
    void raiseMainWindow();
    static QString imageCacheDir();

signals:
    void notify(const QString &message);
    void importRequested(const QString &path);
    void runAppImageRequested(const QString &id);
    void showAppRequested(const QString &key);       // a página deste aplicativo do catálogo

private:
    QQmlEngine *m_engine = nullptr;
    QPointer<QQuickWindow> m_window;
    QPointer<QQuickWindow> m_settings;
};
