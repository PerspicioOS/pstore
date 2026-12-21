// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QQmlNetworkAccessManagerFactory>

// Rede usada pela interface: só as capturas de tela indicadas pelo catálogo, por HTTPS, sem
// cookies e com cache em disco limitado. Com as capturas desligadas, nada é baixado.
class ImageNetworkFactory : public QQmlNetworkAccessManagerFactory
{
public:
    static constexpr qint64 kCacheLimit = 64 * 1024 * 1024;

    explicit ImageNetworkFactory(const QString &cacheDir) : m_dir(cacheDir) {}
    QNetworkAccessManager *create(QObject *parent) override
    {
        auto *manager = new HttpsOnly(parent);
        auto *cache = new QNetworkDiskCache(manager);
        cache->setCacheDirectory(m_dir);
        cache->setMaximumCacheSize(kCacheLimit);
        manager->setCache(cache);
        manager->setTransferTimeout(20000);
        return manager;
    }

private:
    class HttpsOnly : public QNetworkAccessManager
    {
    public:
        using QNetworkAccessManager::QNetworkAccessManager;

    protected:
        QNetworkReply *createRequest(Operation op, const QNetworkRequest &original, QIODevice *data) override
        {
            QNetworkRequest request(original);
            if (request.url().scheme() != QLatin1String("https") && request.url().scheme() != QLatin1String("data"))
                request.setUrl(QUrl());                     // vira um erro local, sem conexão ("data:" é imagem embutida)
            request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
            request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
            request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
            request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
            request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("PStore"));
            return QNetworkAccessManager::createRequest(op, request, data);
        }
    };
    QString m_dir;
};
