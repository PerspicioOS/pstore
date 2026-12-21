// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "backendprocess.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>

using namespace Qt::StringLiterals;

QString BackendProcess::executable()
{
    // Instalado em /usr/libexec; durante o desenvolvimento fica ao lado do programa
    const QString local = QCoreApplication::applicationDirPath() + u"/pstore-backend"_s;
    if (qEnvironmentVariableIsSet("PSTORE_BACKEND"))
        return qEnvironmentVariable("PSTORE_BACKEND");
    return QFileInfo(local).isExecutable() ? local : QStringLiteral(PSTORE_LIBEXECDIR "/pstore-backend");
}

BackendProcess *BackendProcess::start(const QStringList &args, QObject *context, Callback callback)
{
    auto *self = new BackendProcess(context);
    auto *p = self->m_process = new QProcess(self);
    p->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(p, &QProcess::readyReadStandardOutput, self, [self, p] {
        while (p->canReadLine()) {
            const QJsonObject m = QJsonDocument::fromJson(p->readLine()).object();
            if (m.isEmpty())
                continue;
            self->m_last = m;
            emit self->message(m);
        }
    });
    auto done = [self, callback] {
        if (self->m_last.isEmpty())
            self->m_last = {{u"event"_s, u"error"_s}, {u"code"_s, u"backend"_s}};
        callback(self->m_last);
        self->deleteLater();
    };
    connect(p, &QProcess::finished, self, [self, done](int code, QProcess::ExitStatus status) {
        if (status != QProcess::NormalExit || (code != 0 && self->m_last.value("event"_L1) != "error"_L1))
            self->m_last = {{u"event"_s, u"error"_s}, {u"code"_s, u"backend"_s}};
        done();
    });
    connect(p, &QProcess::errorOccurred, self, [done](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            done();
    });
    p->start(executable(), args, QIODevice::ReadOnly);
    return self;
}

void BackendProcess::cancel()
{
    if (m_process)
        m_process->terminate();
}

QString BackendProcess::errorText(const QJsonObject &m)
{
    const QString code = m.value("code"_L1).toString();
    if (code == "not-authorized"_L1)
        return tr("A autorização não foi concedida. Nada foi alterado.");
    if (code == "untrusted"_L1)
        return tr("A assinatura do Flatpak não pôde ser verificada. Por segurança, nada foi instalado.");
    if (code == "no-space"_L1)
        return tr("Não há espaço livre suficiente no disco.");
    if (code == "network"_L1)
        return tr("Sem conexão com a fonte do Flatpak. Verifique a internet e tente de novo.");
    if (code == "runtime"_L1)
        return tr("Um componente necessário não existe nas fontes configuradas.");
    if (code == "not-found"_L1)
        return tr("O aplicativo não foi encontrado no menu do sistema.");
    if (code == "launch"_L1)
        return tr("O aplicativo não pôde ser aberto.");
    if (code == "backend"_L1)
        return tr("O programa auxiliar da PStore parou de forma inesperada.");
    return tr("O Flatpak não conseguiu concluir a operação.");
}
