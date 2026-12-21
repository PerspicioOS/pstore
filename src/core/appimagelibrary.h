// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "appimagefile.h"

#include <QDateTime>
#include <QList>
#include <QSqlDatabase>
#include <functional>

// Registro dos AppImages locais: arquivos em ~/Applications, ícones e entradas do menu em
// ~/.local/share. Tudo é local; nada aqui acessa a internet.
class AppImageLibrary
{
public:
    struct Entry
    {
        QString id, name, version, comment, categories, wmClass, path, icon;
        QByteArray sha256;
        qint64 size = 0;
        bool trusted = false;            // o usuário já confirmou a primeira execução
        QDateTime added;
        bool isValid() const { return !id.isEmpty(); }
        bool missing() const;
    };
    using Progress = std::function<bool(int percent)>;       // devolve false para cancelar

    // dataDir: ~/.local/share; applications: ~/Applications
    AppImageLibrary(const QString &dataDir, const QString &applications);
    ~AppImageLibrary();

    QList<Entry> entries() const;
    Entry entry(const QString &id) const;
    Entry findIdentical(const QByteArray &sha256) const;
    QList<Entry> findByName(const QString &name) const;

    // Copia (ou move, só com autorização) para ~/Applications e registra. Vazio = deu certo.
    QString import(const QString &source, const AppImageFile::Info &info, bool move, const Progress &progress, QString *newId = nullptr);
    // Troca o arquivo por outro; o antigo vai para a lixeira. A confirmação de execução é pedida de novo.
    QString replace(const QString &id, const QString &source, const AppImageFile::Info &info, bool move, const Progress &progress);
    // Tira do menu e manda o arquivo para a lixeira. Dados pessoais do aplicativo ficam onde estão.
    QString remove(const QString &id);
    // Libera a execução: permissão de executar e entrada do menu apontando para o arquivo
    bool trust(const QString &id);

    QString applicationsDir() const { return m_applications; }
    QString desktopFile(const QString &id) const;
    static QString safeFileName(const QString &name);

private:
    bool writeDesktop(const Entry &e) const;
    bool save(const Entry &e);
    QString writeIcon(const QString &id, const AppImageFile::Info &info) const;
    QString placeFile(const QString &source, const QString &target, bool move, const QByteArray &sha256, const Progress &progress) const;
    QString m_data;
    QString m_applications;
    QString m_connection;
    QSqlDatabase m_db;
};
