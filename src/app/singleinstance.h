// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QObject>
#include <QString>

class QLocalServer;
class QLocalSocket;

// Uma só janela da PStore por usuário: abrir de novo traz a janela existente para a frente e
// entrega o pedido a ela (mesmo padrão do PText e do PMedia).
//
// A conversa é por um soquete local em $XDG_RUNTIME_DIR, só do próprio usuário. Passam por ele
// apenas o caminho de um AppImage a analisar, o identificador de um já importado ou o de um aplicativo a mostrar.
class SingleInstance : public QObject
{
    Q_OBJECT

public:
    explicit SingleInstance(QObject *parent = nullptr);
    ~SingleInstance() override;

    static QString socketPath();
    // Entrega o pedido a uma PStore aberta. Devolve false se não houver nenhuma.
    static bool sendToRunning(const QString &importPath, const QString &runId, const QString &appKey = {});
    bool listen();

signals:
    void requested(const QString &importPath, const QString &runId, const QString &appKey);

private:
    void onConnection();
    QLocalServer *m_server = nullptr;
};
