// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "appimages.h"


#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace {
AppImages *g_instance = nullptr;
}

AppImages::AppImages(const QString &dataDir, const QString &applications, QObject *parent)
    : QObject(parent)
    , m_library(dataDir, applications)
    , m_dataDir(dataDir)
{
    g_instance = this;
    m_pool.setMaxThreadCount(1);
}

AppImages::~AppImages()
{
    m_cancel = true;
    m_pool.waitForDone();
    if (g_instance == this)
        g_instance = nullptr;
}

AppImages *AppImages::instance() { return g_instance; }

AppImages *AppImages::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    return g_instance;
}

bool AppImages::toolsAvailable() const { return !QStandardPaths::findExecutable(u"unsquashfs"_s).isEmpty(); }

QVariantMap AppImages::toMap(const AppImageLibrary::Entry &e) const
{
    if (!e.isValid())
        return {};
    return {{u"id"_s, e.id}, {u"name"_s, e.name}, {u"version"_s, e.version}, {u"comment"_s, e.comment},
            {u"icon"_s, e.icon.isEmpty() ? u"theme:application-x-executable"_s : e.icon}, {u"path"_s, e.path},
            {u"size"_s, e.size}, {u"trusted"_s, e.trusted}, {u"missing"_s, e.missing()}};
}

QVariantList AppImages::items() const
{
    QVariantList list;
    for (const AppImageLibrary::Entry &e : m_library.entries())
        list.append(toMap(e));
    return list;
}

void AppImages::setBusy(bool busy, const QString &text, int percent)
{
    m_busy = busy;
    m_busyText = text;
    m_percent = percent;
    emit busyChanged();
}

bool AppImages::looksLikeAppImage(const QUrl &file) { return AppImageFile::detectType(file.toLocalFile()) != 0; }

void AppImages::inspect(const QUrl &file, const QString &replaceId) { inspectPath(file.toLocalFile(), replaceId); }

void AppImages::inspectPath(const QString &path, const QString &replaceId)
{
    if (m_busy)
        return;
    setBusy(true, tr("Analisando %1…").arg(QFileInfo(path).fileName()));
    m_pool.start([this, path, replaceId] {
        const AppImageFile::Info info = AppImageFile::read(path);
        QMetaObject::invokeMethod(this, [this, path, replaceId, info] {
            setBusy(false);
            if (!info.valid) {
                emit failed(tr("Não foi possível importar"), info.error);
                return;
            }
            m_info = info;
            m_infoPath = path;
            const AppImageLibrary::Entry identical = m_library.findIdentical(info.sha256);
            QVariantList same;
            for (const AppImageLibrary::Entry &e : m_library.findByName(info.name))
                same.append(toMap(e));
            emit inspected({
                {u"name"_s, info.name}, {u"version"_s, info.version}, {u"versionGuessed"_s, info.versionSource == "filename"_L1},
                {u"comment"_s, info.comment}, {u"size"_s, info.size}, {u"compatible"_s, info.compatible},
                {u"needsFuse2"_s, info.needsFuse2}, {u"type"_s, info.type}, {u"path"_s, path},
                {u"icon"_s, info.icon.isEmpty() ? QString()
                     : "data:image/"_L1 + (info.iconSuffix == "svg"_L1 ? "svg+xml"_L1 : "png"_L1) + ";base64,"_L1 + QString::fromLatin1(info.icon.toBase64())},
                {u"inFolder"_s, QFileInfo(path).canonicalPath() == QFileInfo(folder()).canonicalFilePath()},
                {u"identical"_s, identical.isValid() && !identical.missing() ? identical.name : QString()},
                {u"sameName"_s, same}, {u"replaceId"_s, replaceId}});
        });
    });
}

void AppImages::place(const QString &replaceId, bool move)
{
    if (m_busy || !m_info.valid)
        return;
    const AppImageFile::Info info = m_info;
    const QString source = m_infoPath;
    m_cancel = false;
    setBusy(true, tr("Copiando %1…").arg(info.name), 0);
    m_pool.start([this, info, source, replaceId, move, data = m_dataDir, apps = folder()] {
        // Conexão própria com o banco: o SQLite do Qt não é compartilhado entre threads
        AppImageLibrary library(data, apps);
        int last = -1;
        auto progress = [&](int percent) {
            if (percent != last) {
                last = percent;
                QMetaObject::invokeMethod(this, [this, percent] { setBusy(true, m_busyText, percent); });
            }
            return !m_cancel.load();
        };
        const QString error = replaceId.isEmpty() ? library.import(source, info, move, progress)
                                                  : library.replace(replaceId, source, info, move, progress);
        QMetaObject::invokeMethod(this, [this, error, info, replaceId] {
            setBusy(false);
            m_info = {};
            emit changed();
            if (error == "cancelled"_L1)
                emit finished(tr("Importação cancelada."));
            else if (!error.isEmpty())
                emit failed(replaceId.isEmpty() ? tr("Não foi possível importar") : tr("Não foi possível substituir"), error);
            else
                emit finished(replaceId.isEmpty() ? tr("%1 foi adicionado ao menu de aplicativos.").arg(info.name)
                                                  : tr("%1 foi substituído. A versão antiga está na lixeira.").arg(info.name));
        });
    });
}

void AppImages::importInspected(bool moveOriginal) { place({}, moveOriginal); }

void AppImages::replaceWithInspected(const QString &id, bool moveOriginal) { place(id, moveOriginal); }

void AppImages::remove(const QString &id)
{
    const QString name = m_library.entry(id).name;
    const QString error = m_library.remove(id);
    emit changed();
    if (error.isEmpty())
        emit finished(tr("%1 foi para a lixeira.").arg(name));
    else
        emit failed(tr("Não foi possível remover"), error);
}

// A conferência pode ler o arquivo inteiro: fica fora da interface
void AppImages::run(const QString &id)
{
    m_pool.start([this, id, data = m_dataDir, apps = folder()] {
        AppImageLibrary library(data, apps);
        const AppImageLibrary::Check check = library.verify(id);
        QMetaObject::invokeMethod(this, [this, id, check] { launchVerified(id, check); });
    });
}

void AppImages::launchVerified(const QString &id, AppImageLibrary::Check check)
{
    const AppImageLibrary::Entry e = m_library.entry(id);
    switch (check) {
    case AppImageLibrary::Check::Trusted:
        if (!AppImageLibrary::launch(e.path))
            emit failed(tr("Não foi possível abrir %1").arg(e.name), tr("O sistema não conseguiu iniciar o arquivo."));
        return;
    case AppImageLibrary::Check::NotTrusted:
    case AppImageLibrary::Check::Changed: {
        QVariantMap item = toMap(e);
        item[u"changed"_s] = check == AppImageLibrary::Check::Changed;
        if (check == AppImageLibrary::Check::Changed)
            emit changed();
        emit trustRequested(item);
        return;
    }
    case AppImageLibrary::Check::Missing:
    case AppImageLibrary::Check::Unknown:
        emit changed();
        emit failed(tr("Não foi possível abrir"), e.isValid() ? tr("O arquivo %1 não existe mais.").arg(e.path) : tr("O AppImage não está mais na lista."));
        return;
    }
}

// A confirmação vale para o conteúdo lido agora; a soma do arquivo também fica fora da interface
void AppImages::trustAndRun(const QString &id)
{
    m_pool.start([this, id, data = m_dataDir, apps = folder()] {
        AppImageLibrary library(data, apps);
        const bool ok = library.trust(id);
        QMetaObject::invokeMethod(this, [this, id, ok] {
            emit changed();
            if (!ok) {
                emit failed(tr("Não foi possível abrir"), tr("A permissão de execução não pôde ser dada ao arquivo."));
                return;
            }
            launchVerified(id, AppImageLibrary::Check::Trusted);
        });
    });
}

void AppImages::completeMetadata()
{
    QList<AppImageLibrary::Entry> pending;
    for (const AppImageLibrary::Entry &e : m_library.entries())
        if (e.metadata < AppImageLibrary::kMetadataVersion && !e.missing())
            pending.append(e);
    if (pending.isEmpty() || !toolsAvailable())
        return;
    m_pool.start([this, pending, data = m_dataDir, apps = folder()] {
        AppImageLibrary library(data, apps);
        bool any = false;
        for (const AppImageLibrary::Entry &e : pending) {
            if (m_cancel.load())
                break;
            // Só vale se o arquivo ainda é o que foi importado
            const AppImageFile::Info info = AppImageFile::read(e.path);
            if (info.valid && info.sha256 == e.sha256)
                any = library.setMetadata(e.id, info) || any;
        }
        if (any)
            QMetaObject::invokeMethod(this, [this] { emit changed(); });
    });
}

void AppImages::showFolder()
{
    QDir().mkpath(folder());
    QDesktopServices::openUrl(QUrl::fromLocalFile(folder()));
}
