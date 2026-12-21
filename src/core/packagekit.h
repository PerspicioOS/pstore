// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QDBusObjectPath>
#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <functional>

// APT por meio do PackageKit (D-Bus do sistema), sem biblioteca extra. O serviço faz o trabalho
// como administrador e pede autorização ao Polkit; a PStore continua um programa comum.
// Todas as chamadas são assíncronas.
struct PkPackage
{
    uint info = 0;
    QString id;             // nome;versão;arquitetura;origem
    QString summary;

    QString name() const { return id.section(QLatin1Char(';'), 0, 0); }
    QString version() const { return id.section(QLatin1Char(';'), 1, 1); }
    // "installed:repositório", "manual:repositório", "auto:…" -> só o repositório
    QString origin() const;
};

namespace Pk {
// Valores de packagekit-glib2 (pk-enum.h). Filtros e opções são máscaras: 1 << valor.
enum Info : uint { Installed = 1, Available = 2, Security = 8, Blocked = 9, Updating = 11, Installing = 12, Removing = 13,
                   Obsoleting = 15, Reinstalling = 19, Downgrading = 20 };
constexpr qulonglong FilterNone = 1ull << 1;
constexpr qulonglong FilterInstalled = 1ull << 2;
constexpr qulonglong FilterNotInstalled = 1ull << 3;
constexpr qulonglong FilterNewest = 1ull << 16;
constexpr qulonglong FilterArch = 1ull << 18;
constexpr qulonglong OnlyTrusted = 1ull << 1;       // recusa pacotes sem assinatura válida
constexpr qulonglong Simulate = 1ull << 2;
QString errorText(uint code, const QString &details);
QString statusText(uint status);
}

class PkTransaction : public QObject
{
    Q_OBJECT

public:
    struct Result
    {
        bool ok = false;
        bool cancelled = false;
        QString error;                  // frase para o usuário
        QString details;                // mensagem original do serviço
        QList<PkPackage> packages;
        QList<QVariantMap> packageDetails;
        QList<QVariantMap> repos;       // id, description, enabled
        bool restartNeeded = false;
    };
    using Callback = std::function<void(const Result &)>;

    // Cria a transação, chama "method" com "args" e entrega o resultado. O objeto se apaga sozinho.
    // interactive: o Polkit pode abrir a janela de senha.
    static PkTransaction *start(const QString &method, const QVariantList &args, bool interactive,
                                QObject *context, Callback callback);
    void cancel();

signals:
    void progress(int percent, const QString &status);       // percent < 0: indeterminado

private slots:
    void onPackage(uint info, const QString &id, const QString &summary);
    void onDetails(const QVariantMap &data);
    void onRepoDetail(const QString &id, const QString &description, bool enabled);
    void onErrorCode(uint code, const QString &details);
    void onFinished(uint exit, uint runtime);
    void onRequireRestart(uint type, const QString &package);
    void onPropertiesChanged(const QString &iface, const QVariantMap &changed, const QStringList &);
    void onServiceLost(const QString &);

private:
    explicit PkTransaction(QObject *parent) : QObject(parent) {}
    void run(const QString &path, const QString &method, const QVariantList &args, bool interactive);
    void finish();
    QString m_path;
    Callback m_callback;
    Result m_result;
    int m_percent = -1;
    QString m_status;
    bool m_cancelRequested = false;
    bool m_finished = false;
};
