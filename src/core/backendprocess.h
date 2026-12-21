// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <functional>

class QProcess;

// Uma execução do pstore-backend (veja src/backend/main.cpp). Entrega cada mensagem JSON e, no
// fim, a última delas. O objeto se apaga sozinho.
class BackendProcess : public QObject
{
    Q_OBJECT

public:
    using Callback = std::function<void(const QJsonObject &last)>;
    static BackendProcess *start(const QStringList &args, QObject *context, Callback callback);
    static QString executable();
    // Frase para o usuário a partir de {"event":"error","code":…}
    static QString errorText(const QJsonObject &message);
    void cancel();

signals:
    void message(const QJsonObject &message);

private:
    explicit BackendProcess(QObject *parent) : QObject(parent) {}
    QProcess *m_process = nullptr;
    QJsonObject m_last;
};
