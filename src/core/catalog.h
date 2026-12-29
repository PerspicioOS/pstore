// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QJsonObject>
#include <QSqlDatabase>
#include <QString>
#include <QVariantMap>

// Consultas ao catálogo local (SQLite, gerado pelo pstore-backend). Sem interface.
class CatalogDb
{
public:
    struct Row
    {
        qint64 id = 0;
        QString key, name, summary, icon;
        QStringList formats, installed;
    };
    struct Query
    {
        QString text;            // pesquisa; vazio = todos
        uint category = 0;       // máscara de um bit; 0 = todas
        QString format;          // "", "deb", "flatpak"
        bool installedOnly = false;
        QStringList keys;        // só estes aplicativos, nesta ordem
    };

    // Aplicativos que não vêm dos catálogos: nativos do Perspicio OS ainda não instalados e
    // AppImages importados. Entram na pesquisa e na ficha como qualquer outro.
    struct Extra
    {
        qint64 id = 0;                   // do aplicativo, se for preciso criar um
        QString key;                     // chave do aplicativo criado
        QStringList matchKeys;           // identificadores exatos (AppStream, .desktop) de um aplicativo existente
        QString name, summary, icon;
        QString format, ref, appstreamId, origin, version, license, homepage, developer, description, desktopId;
        QStringList screenshots;
        bool installed = false;          // AppImages: registrado como instalado
        bool fillExisting = false;       // a oferta já existe (nativo instalado): só completa campos vazios
        QString fillOrigin;              // idem, só se a oferta do catálogo vier desta origem (nativo não instalado)
    };
    static constexpr qint64 kNativeBase = 20'000'000;
    static constexpr qint64 kAppImageBase = 30'000'000;

    explicit CatalogDb(const QString &path);
    ~CatalogDb();

    bool open();
    void close();
    bool isOpen() const { return m_db.isOpen(); }
    QString path() const { return m_path; }

    bool hasCatalog() const;
    int count(const Query &q) const;
    QList<Row> find(const Query &q, int offset, int limit) const;
    QVariantMap details(qint64 id) const;
    qint64 idForKey(const QString &key) const;
    // Aplicativo dono de um pacote DEB ou de uma referência Flatpak; vazio se for um componente
    QVariantMap appForRef(const QString &format, const QString &ref) const;
    bool isInstalled(const QString &format, const QString &ref, const QString &scope = {}) const;
    QString installedVersion(const QString &format, const QString &ref, const QString &scope = {}) const;

    QString installedOrigin(const QString &format, const QString &ref) const;     // DEB: mantenedor
    // Ícone (arquivo local) do pacote DEB no catálogo AppStream dessa origem; vazio se não houver
    QString catalogIcon(const QString &ref, const QString &origin) const;

    // Grava o que está instalado (saída de "pstore-backend installed") e acrescenta os
    // aplicativos instalados que não estão em nenhum catálogo
    bool setInstalled(const QJsonObject &message);
    // Troca todos os extras de uma vez. Nunca associa por semelhança de nome: só por identificador.
    bool setExtras(const QList<Extra> &natives, const QList<Extra> &appImages);

    static QString ftsExpression(const QString &text);
    static QString normalizeId(QString id);

private:
    QString where(const Query &q, QVariantList &binds, bool &fts) const;
    QString m_path;
    QString m_connection;
    QSqlDatabase m_db;
};
