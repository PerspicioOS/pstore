// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "core/appimagelibrary.h"

#include <QObject>
#include <QQmlEngine>
#include <QThreadPool>
#include <QUrl>
#include <QVariantList>
#include <atomic>

// Seção AppImages: importação em segundo plano, duplicidades, primeira execução. Só arquivos
// locais; não há busca, download nem atualização pela internet.
class AppImages : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(int percent READ percent NOTIFY busyChanged)           // -1: analisando
    Q_PROPERTY(QString busyText READ busyText NOTIFY busyChanged)
    Q_PROPERTY(QString folder READ folder CONSTANT)
    Q_PROPERTY(bool toolsAvailable READ toolsAvailable CONSTANT)      // unsquashfs instalado

public:
    AppImages(const QString &dataDir, const QString &applications, QObject *parent);
    ~AppImages() override;
    static AppImages *instance();
    static AppImages *create(QQmlEngine *, QJSEngine *);

    QVariantList items() const;
    bool busy() const { return m_busy; }
    int percent() const { return m_percent; }
    QString busyText() const { return m_busyText; }
    QString folder() const { return m_library.applicationsDir(); }
    bool toolsAvailable() const;

    // Analisa um arquivo sem executá-lo; a resposta vem em inspected()
    Q_INVOKABLE void inspect(const QUrl &file, const QString &replaceId = {});
    Q_INVOKABLE void inspectPath(const QString &path, const QString &replaceId = {});
    // Conclui a importação do último arquivo analisado
    Q_INVOKABLE void importInspected(bool moveOriginal);
    Q_INVOKABLE void replaceWithInspected(const QString &id, bool moveOriginal);
    Q_INVOKABLE void cancel() { m_cancel = true; }
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE QVariantMap item(const QString &id) const { return toMap(m_library.entry(id)); }
    QList<AppImageLibrary::Entry> entries() const { return m_library.entries(); }
    // Lê de novo, sem executar, os AppImages importados antes da 0.1.4 (nome, descrição, licença…)
    void completeMetadata();
    // Abre; se for a primeira vez, só emite trustRequested()
    Q_INVOKABLE void run(const QString &id);
    Q_INVOKABLE void trustAndRun(const QString &id);
    Q_INVOKABLE void showFolder();
    Q_INVOKABLE static bool looksLikeAppImage(const QUrl &file);

signals:
    void changed();
    void busyChanged();
    // name, version, comment, icon (data:), size, compatible, needsFuse2, path, inFolder,
    // identical (nome, se já importado), sameName [{id, name, version}], replaceId
    void inspected(const QVariantMap &info);
    void trustRequested(const QVariantMap &item);        // item.changed: o arquivo mudou desde a confirmação
    void finished(const QString &message);
    void failed(const QString &title, const QString &message);

private:
    void setBusy(bool busy, const QString &text = {}, int percent = -1);
    void place(const QString &replaceId, bool move);
    QVariantMap toMap(const AppImageLibrary::Entry &e) const;
    void launchVerified(const QString &id, AppImageLibrary::Check check);
    AppImageLibrary m_library;
    QString m_dataDir;
    AppImageFile::Info m_info;
    QString m_infoPath;
    QThreadPool m_pool;
    std::atomic_bool m_cancel{false};
    bool m_busy = false;
    int m_percent = -1;
    QString m_busyText;
};
