// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QDateTime>
#include <QObject>
#include <QQmlEngine>
#include <QSettings>

// Preferências da PStore, em ~/.config/Perspicio/PStore.conf ($XDG_CONFIG_HOME respeitado)
class Settings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY changed)            // system, light, dark
    Q_PROPERTY(int opacity READ opacity WRITE setOpacity NOTIFY changed)         // 74..100 (%)
    Q_PROPERTY(bool blur READ blur WRITE setBlur NOTIFY changed)
    Q_PROPERTY(bool screenshots READ screenshots WRITE setScreenshots NOTIFY changed)
    Q_PROPERTY(bool autoRefresh READ autoRefresh WRITE setAutoRefresh NOTIFY changed)
    Q_PROPERTY(QDateTime lastRefresh READ lastRefresh NOTIFY changed)

public:
    // Sem argumento padrão de propósito: assim o QML usa create() e a mesma instância do C++
    explicit Settings(QObject *parent);
    ~Settings() override;
    static Settings *instance();
    static Settings *create(QQmlEngine *, QJSEngine *);

    QString theme() const;
    void setTheme(const QString &v);
    int opacity() const { return qBound(74, m_s.value("window/opacity", 74).toInt(), 100); }
    void setOpacity(int v) { set("window/opacity", qBound(74, v, 100)); }
    bool blur() const { return m_s.value("window/blur", true).toBool(); }
    void setBlur(bool v) { set("window/blur", v); }
    bool screenshots() const { return m_s.value("store/screenshots", true).toBool(); }
    void setScreenshots(bool v) { set("store/screenshots", v); }
    bool autoRefresh() const { return m_s.value("store/autoRefresh", true).toBool(); }
    void setAutoRefresh(bool v) { set("store/autoRefresh", v); }
    QDateTime lastRefresh() const { return m_s.value("store/lastRefresh").toDateTime(); }
    void setLastRefresh(const QDateTime &v) { set("store/lastRefresh", v); }

signals:
    void changed();

private:
    void set(const char *key, const QVariant &value);
    QSettings m_s;
};
