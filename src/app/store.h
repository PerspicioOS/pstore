// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "core/catalog.h"
#include "core/nativecatalog.h"

#include <QFileSystemWatcher>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>
#include <functional>

class BackendProcess;
class PkTransaction;

// A loja: estado do catálogo, atualizações disponíveis e a fila de operações.
//
// Toda mudança no sistema segue o mesmo caminho: prepare…() calcula o efeito sem mudar nada,
// confirmationRequested() mostra ao usuário o que será feito, e só confirm() coloca na fila.
class Store : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool ready READ ready NOTIFY catalogChanged)                  // há catálogo local
    Q_PROPERTY(bool hasCatalog READ hasCatalog NOTIFY catalogChanged)        // há algo além do que já está instalado
    Q_PROPERTY(bool indexing READ indexing NOTIFY indexingChanged)
    Q_PROPERTY(bool refreshing READ refreshing NOTIFY refreshingChanged)
    Q_PROPERTY(int revision READ revision NOTIFY catalogChanged)
    Q_PROPERTY(bool preparing READ preparing NOTIFY preparingChanged)
    Q_PROPERTY(QVariantMap current READ current NOTIFY operationChanged)     // vazio = nada em andamento
    Q_PROPERTY(int queued READ queued NOTIFY operationChanged)
    Q_PROPERTY(QVariantList updates READ updates NOTIFY updatesChanged)
    Q_PROPERTY(int updateCount READ updateCount NOTIFY updatesChanged)
    Q_PROPERTY(bool checkingUpdates READ checkingUpdates NOTIFY updatesChanged)
    Q_PROPERTY(QString updatesError READ updatesError NOTIFY updatesChanged)
    Q_PROPERTY(bool updatesChecked READ updatesChecked NOTIFY updatesChanged)
    Q_PROPERTY(QVariantList sources READ sources NOTIFY sourcesChanged)
    Q_PROPERTY(bool hasFlathub READ hasFlathub NOTIFY sourcesChanged)
    Q_PROPERTY(bool flatpakAvailable READ flatpakAvailable CONSTANT)
    Q_PROPERTY(QVariantList categories READ categories CONSTANT)
    // Repositório do Perspicio OS: checking, ready, empty (configurado, sem lista), absent, error
    Q_PROPERTY(QString nativeRepo READ nativeRepo NOTIFY nativeChanged)
    Q_PROPERTY(QString nativeRepoError READ nativeRepoError NOTIFY nativeChanged)
    Q_PROPERTY(int nativeRevision READ nativeRevision NOTIFY nativeChanged)

public:
    explicit Store(const QString &cacheDir, QObject *parent);
    ~Store() override;
    static Store *instance();
    static Store *create(QQmlEngine *, QJSEngine *);

    const CatalogDb &db() const { return m_db; }
    void startUp();              // depois da primeira imagem da janela

    bool ready() const { return m_db.isOpen(); }
    bool hasCatalog() const { return m_db.hasCatalog(); }
    bool indexing() const { return m_indexing; }
    bool refreshing() const { return m_refreshing; }
    int revision() const { return m_revision; }
    bool preparing() const { return m_preparing; }
    QVariantMap current() const;
    int queued() const { return int(m_queue.size()); }
    QVariantList updates() const { return m_updates; }
    int updateCount() const { return m_updateCount; }       // só o que a PStore atualiza
    bool checkingUpdates() const { return m_checking > 0; }
    QString updatesError() const { return m_updatesError; }
    bool updatesChecked() const { return m_updatesChecked; }
    QVariantList sources() const { return m_sources; }
    bool hasFlathub() const;
    bool flatpakAvailable() const;
    QVariantList categories() const;
    QString nativeRepo() const { return m_nativeRepo; }
    QString nativeRepoError() const { return m_nativeRepoError; }
    int nativeRevision() const { return m_nativeRevision; }

    Q_INVOKABLE QVariantMap app(qint64 id) const { return m_db.details(id); }
    Q_INVOKABLE qint64 appIdForKey(const QString &key) const { return m_db.idForKey(key); }
    Q_INVOKABLE QStringList highlights() const;
    Q_INVOKABLE QVariantList nativeApps() const;
    // Estado de um aplicativo nativo pelo pacote (atual ou antigo); vazio se não for nativo
    Q_INVOKABLE QVariantMap nativeStateFor(const QString &package) const;
    // Ficha no catálogo: 0 se não houver
    Q_INVOKABLE qint64 appIdForNative(const QString &package) const;
    Q_INVOKABLE qint64 appIdForAppImage(const QString &id) const;
    // Nativos e AppImages no catálogo (pesquisa e fichas)
    void applyExtras();
    Q_INVOKABLE void prepareNativeUpdate(const QVariantMap &app);
    Q_INVOKABLE bool isBusyWith(const QString &format, const QString &ref) const;

    // Versão e tamanho de um pacote ou Flatpak, sob demanda. Resposta em offerInfo().
    Q_INVOKABLE void loadOfferInfo(const QVariantMap &offer);

    Q_INVOKABLE void prepareInstall(const QString &name, const QVariantMap &offer);
    Q_INVOKABLE void prepareRemove(const QString &name, const QVariantMap &offer);
    Q_INVOKABLE void prepareUpdate(const QVariantList &items);
    Q_INVOKABLE void prepareAddFlathub();
    Q_INVOKABLE void prepareEnableRemote(const QVariantMap &source, bool enabled);
    Q_INVOKABLE void confirm();
    Q_INVOKABLE void dismiss();
    Q_INVOKABLE void cancelCurrent();

    Q_INVOKABLE void launch(const QString &name, const QVariantMap &offer);
    Q_INVOKABLE void openSystemUpdates();                    // no PConfig
    Q_INVOKABLE void refresh(bool interactive = true);       // baixa os catálogos de novo
    Q_INVOKABLE void checkUpdates();
    Q_INVOKABLE void loadSources();

signals:
    void catalogChanged();
    void indexingChanged();
    void refreshingChanged();
    void preparingChanged();
    void operationChanged();
    void updatesChanged();
    void sourcesChanged();
    void nativeChanged();
    void offerInfo(qint64 offerId, const QVariantMap &info);
    void confirmationRequested(const QVariantMap &request);  // title, message, items, confirmText, danger
    void failed(const QString &title, const QString &message, const QString &details);
    void notify(const QString &message);

private:
    static const NativeCatalog &bundledCatalog();
    NativeCatalog m_nativeCatalog = bundledCatalog();
    QHash<QString, qint64> m_nativeIds;
    void resolveNative(const NativeCatalog::AptIndex &index);
    struct Operation
    {
        QString title;                       // "Instalando VLC"
        QString doneText;
        QString kind;                        // install, remove, update, source
        QString format;
        QStringList refs;                    // identificadores PackageKit ou referências Flatpak
        QStringList names;                   // pacotes ou referências, para o estado dos botões
        QString scope, remote;
        QStringList command;                 // só para fontes: programa e argumentos
        int percent = -1;
        QString status;
        bool cancelling = false;
    };

    void setPreparing(bool v);
    void ask(const QString &title, const QString &message, const QVariantList &items, const QString &confirmText,
             bool danger, const QList<Operation> &operations);
    void enqueue(const Operation &op);
    void next();
    void finishCurrent(bool ok, bool cancelled, const QString &error, const QString &details, bool restart);
    void runIndex();
    void readInstalled();
    void openCatalog();
    void prepareDebChange(const Operation &op, const QString &method, const QVariantList &simulateArgs,
                          std::function<void(const QVariantList &items, const QStringList &removed)> ready);
    void updatesFinished();
    void loadNative();
    QList<CatalogDb::Extra> nativeExtras() const;
    QList<CatalogDb::Extra> appImageExtras() const;
    static bool aptSourceMentions(const QString &text);
    QString originLabel(const QString &origin) const { return m_nativeCatalog.originLabel(origin); }

    QString m_cacheDir;
    CatalogDb m_db;
    bool m_indexing = false;
    bool m_indexAgain = false;
    bool m_readingInstalled = false;
    bool m_readInstalledAgain = false;
    bool m_refreshing = false;
    bool m_preparing = false;
    int m_prepareSerial = 0;
    int m_revision = 0;
    QList<Operation> m_unconfirmed;         // terminadas segundo o serviço, a conferir no sistema
    QList<Operation> m_pending;             // aguardando a confirmação do usuário
    QList<Operation> m_queue;
    Operation m_current;
    bool m_running = false;
    QPointer<PkTransaction> m_pk;
    QPointer<BackendProcess> m_process;
    QVariantList m_updates, m_debUpdates, m_flatpakUpdates;
    int m_updateCount = 0;
    int m_checking = 0;
    bool m_updatesChecked = false;
    QString m_updatesError;
    QVariantList m_sources, m_aptSources, m_flatpakSources;
    NativeCatalog::RepoPackages m_nativeRepoPackages;
    QString m_nativeRepo = QStringLiteral("checking");
    QString m_nativeRepoError;
    int m_nativeRevision = 0;
    bool m_loadingNative = false;
    bool m_loadNativeAgain = false;
    QFileSystemWatcher m_watcher;
    QTimer m_installedTimer;
};
