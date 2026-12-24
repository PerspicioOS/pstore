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
        qint64 rowid = 0;                // estável: usado como identificador na loja
        QString id, name, version, comment, categories, wmClass, path, icon;
        QByteArray sha256;               // conteúdo importado
        qint64 size = 0;
        bool trusted = false;            // o usuário confirmou a execução deste conteúdo
        QByteArray trustedSha256;        // conteúdo que o usuário confirmou
        QString trustedStat;             // assinatura do arquivo (stat) no momento da conferência
        QDateTime added;
        // AppStream embutido; metadata = versão da leitura (0: importado antes da 0.1.4)
        QString desktopId, appstreamId, summary, description, license, developer, homepage;
        QStringList screenshots;
        int metadata = 0;
        bool isValid() const { return !id.isEmpty(); }
        bool missing() const;
    };
    using Progress = std::function<bool(int percent)>;       // devolve false para cancelar
    static constexpr int kMetadataVersion = 1;

    // Situação de um AppImage na hora de abrir
    enum class Check { Trusted, NotTrusted, Changed, Missing, Unknown };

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
    // O usuário confirmou: a confiança vale para o conteúdo atual do arquivo (SHA-256)
    bool trust(const QString &id);
    // Antes de abrir: o arquivo ainda é o que foi confirmado? Lê o arquivo inteiro só quando a
    // assinatura do sistema de arquivos (tamanho, datas, inode) mudou. Conteúdo diferente
    // devolve Changed até o usuário confirmar de novo (trust).
    Check verify(const QString &id);
    // Metadados lidos de novo (AppImages importados por versões antigas da PStore)
    bool setMetadata(const QString &id, const AppImageFile::Info &info);

    // Abre o arquivo como um programa à parte (sem shell). Só chamar depois de verify().
    static bool launch(const QString &path);
    static QString fileSignature(const QString &path);
    static QByteArray hashFile(const QString &path);

    QString applicationsDir() const { return m_applications; }
    QString desktopFile(const QString &id) const;
    static QString safeFileName(const QString &name);

private:
    void migrate();
    bool writeDesktop(const Entry &e) const;
    bool save(const Entry &e);
    QString writeIcon(const QString &id, const AppImageFile::Info &info) const;
    QString placeFile(const QString &source, const QString &target, bool move, const QByteArray &sha256, const Progress &progress) const;
    QString m_data;
    QString m_applications;
    QString m_connection;
    QSqlDatabase m_db;
};
