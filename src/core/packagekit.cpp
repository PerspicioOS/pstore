// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "packagekit.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QLocale>

using namespace Qt::StringLiterals;

namespace {
constexpr auto kService = "org.freedesktop.PackageKit"_L1;
constexpr auto kTransaction = "org.freedesktop.PackageKit.Transaction"_L1;
QString tr_(const char *s) { return QCoreApplication::translate("PackageKit", s); }
}

QString PkPackage::origin() const
{
    // O backend do APT escreve, por exemplo, "installed:x", "manual:x", "+manual:x" ou "auto:x+y"
    const QStringList parts = id.section(u';', 3, 3).split(u'+', Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        const QString o = part.contains(u':') ? part.section(u':', 1) : part;
        if (!o.isEmpty() && o != "installed"_L1 && o != "local"_L1 && o != "now"_L1)
            return o;
    }
    return {};
}

QString Pk::errorText(uint code, const QString &details)
{
    switch (code) {
    case 2: return tr_("Sem conexão com a internet. Verifique a rede e tente de novo.");
    case 5: case 30: case 31: case 50: case 51:
        return tr_("A assinatura do repositório ou do pacote não pôde ser verificada. Por segurança, nada foi instalado.");
    case 8: return tr_("O pacote não foi encontrado nos repositórios configurados. Atualize os catálogos e tente de novo.");
    case 7: return tr_("O aplicativo já não está instalado.");
    case 9: case 41: return tr_("O aplicativo já está instalado.");
    case 10: case 43: case 64: return tr_("Não foi possível baixar os arquivos necessários. Verifique a internet e tente de novo.");
    case 13: case 36: return tr_("Há um conflito entre pacotes e a operação não pôde ser feita.");
    case 20: return tr_("Este pacote é essencial para o sistema e não pode ser removido.");
    case 26: case 67: return tr_("Outro programa está instalando ou atualizando pacotes. Espere terminar e tente de novo.");
    case 46: return tr_("Não há espaço livre suficiente no disco.");
    case 48: return tr_("A autorização não foi concedida. Nada foi alterado.");
    case 56: case 58: case 59:
        return tr_("O pacote apresentou um erro durante a operação. O sistema pode precisar de reparo (sudo apt -f install).");
    case 66: return tr_("Uma instalação anterior ficou incompleta. É preciso repará-la antes (sudo dpkg --configure -a).");
    default: return details.isEmpty() ? tr_("O serviço de pacotes não conseguiu concluir a operação.") : tr_("O serviço de pacotes informou um erro.");
    }
}

QString Pk::statusText(uint status)
{
    switch (status) {
    case 1: case 30: return tr_("Aguardando outra operação…");
    case 31: return tr_("Aguardando autorização…");
    case 6: return tr_("Removendo…");
    case 7: case 20: case 21: case 22: case 24: case 27: return tr_("Lendo os catálogos…");
    case 8: return tr_("Baixando…");
    case 9: return tr_("Instalando…");
    case 10: return tr_("Atualizando…");
    case 13: return tr_("Verificando dependências…");
    case 14: return tr_("Verificando assinaturas…");
    case 19: return tr_("Cancelando…");
    default: return tr_("Preparando…");
    }
}

PkTransaction *PkTransaction::start(const QString &method, const QVariantList &args, bool interactive,
                                    QObject *context, Callback callback)
{
    auto *t = new PkTransaction(context);
    t->m_callback = std::move(callback);
    const QDBusMessage msg = QDBusMessage::createMethodCall(kService, u"/org/freedesktop/PackageKit"_s, kService, u"CreateTransaction"_s);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), t);
    connect(watcher, &QDBusPendingCallWatcher::finished, t, [=](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QDBusObjectPath> reply = *w;
        if (reply.isError()) {
            t->m_result.error = tr("O serviço de pacotes (PackageKit) não está disponível.");
            t->m_result.details = reply.error().message();
            t->finish();
            return;
        }
        t->run(reply.value().path(), method, args, interactive);
    });
    return t;
}

void PkTransaction::run(const QString &path, const QString &method, const QVariantList &args, bool interactive)
{
    m_path = path;
    if (m_cancelRequested) {
        m_result.cancelled = true;
        finish();
        return;
    }
    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(kService, path, kTransaction, u"Package"_s, this, SLOT(onPackage(uint,QString,QString)));
    bus.connect(kService, path, kTransaction, u"Details"_s, this, SLOT(onDetails(QVariantMap)));
    bus.connect(kService, path, kTransaction, u"RepoDetail"_s, this, SLOT(onRepoDetail(QString,QString,bool)));
    bus.connect(kService, path, kTransaction, u"ErrorCode"_s, this, SLOT(onErrorCode(uint,QString)));
    bus.connect(kService, path, kTransaction, u"Finished"_s, this, SLOT(onFinished(uint,uint)));
    bus.connect(kService, path, kTransaction, u"RequireRestart"_s, this, SLOT(onRequireRestart(uint,QString)));
    bus.connect(kService, path, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s, this,
                SLOT(onPropertiesChanged(QString,QVariantMap,QStringList)));
    // Se o serviço cair no meio, a interface não fica esperando para sempre
    auto *lost = new QDBusServiceWatcher(kService, bus, QDBusServiceWatcher::WatchForUnregistration, this);
    connect(lost, &QDBusServiceWatcher::serviceUnregistered, this, &PkTransaction::onServiceLost);

    QDBusMessage hints = QDBusMessage::createMethodCall(kService, path, kTransaction, u"SetHints"_s);
    hints << QStringList{u"locale="_s + QLocale().name() + u".UTF-8"_s,
                         u"interactive="_s + (interactive ? u"true"_s : u"false"_s),
                         u"background="_s + (interactive ? u"false"_s : u"true"_s)};
    bus.asyncCall(hints);

    QDBusMessage call = QDBusMessage::createMethodCall(kService, path, kTransaction, method);
    call.setArguments(args);
    call.setInteractiveAuthorizationAllowed(interactive);
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (w->isError() && !m_finished) {
            const bool auth = w->error().name().contains("auth"_L1, Qt::CaseInsensitive)
                              || w->error().message().contains("auth"_L1, Qt::CaseInsensitive);
            m_result.error = Pk::errorText(auth ? 48 : 0, w->error().message());
            m_result.details = w->error().message();
            finish();
        }
    });
}

void PkTransaction::cancel()
{
    m_cancelRequested = true;
    if (m_path.isEmpty() || m_finished)
        return;
    QDBusConnection::systemBus().asyncCall(QDBusMessage::createMethodCall(kService, m_path, kTransaction, u"Cancel"_s));
}

void PkTransaction::onPackage(uint info, const QString &id, const QString &summary)
{
    m_result.packages.append({info, id, summary});
}

void PkTransaction::onDetails(const QVariantMap &data) { m_result.packageDetails.append(data); }

void PkTransaction::onRepoDetail(const QString &id, const QString &description, bool enabled)
{
    m_result.repos.append({{u"id"_s, id}, {u"description"_s, description}, {u"enabled"_s, enabled}});
}

void PkTransaction::onErrorCode(uint code, const QString &details)
{
    if (code == 17) {
        m_result.cancelled = true;
        return;
    }
    if (m_result.error.isEmpty()) {
        m_result.error = Pk::errorText(code, details);
        m_result.details = details.trimmed();
    }
}

void PkTransaction::onRequireRestart(uint type, const QString &)
{
    if (type == 4 || type == 6)
        m_result.restartNeeded = true;
}

void PkTransaction::onPropertiesChanged(const QString &iface, const QVariantMap &changed, const QStringList &)
{
    if (iface != kTransaction)
        return;
    if (changed.contains(u"Percentage"_s)) {
        const uint p = changed.value(u"Percentage"_s).toUInt();
        m_percent = p > 100 ? -1 : int(p);          // 101 = desconhecido
    }
    if (changed.contains(u"Status"_s))
        m_status = Pk::statusText(changed.value(u"Status"_s).toUInt());
    emit progress(m_percent, m_status);
}

void PkTransaction::onFinished(uint exit, uint)
{
    m_result.ok = exit == 1;
    if (exit == 3 || exit == 9)
        m_result.cancelled = true;
    if (exit == 8 && m_result.error.isEmpty())
        m_result.error = Pk::errorText(31, {});
    if (!m_result.ok && !m_result.cancelled && m_result.error.isEmpty())
        m_result.error = Pk::errorText(0, {});
    finish();
}

void PkTransaction::onServiceLost(const QString &)
{
    m_result.error = tr("O serviço de pacotes parou de responder durante a operação.");
    finish();
}

void PkTransaction::finish()
{
    if (m_finished)
        return;
    m_finished = true;
    if (m_callback)
        m_callback(m_result);
    deleteLater();
}
