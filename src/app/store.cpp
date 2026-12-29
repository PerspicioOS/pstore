// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "store.h"

#include "appimages.h"
#include "core/backendprocess.h"
#include "core/packagekit.h"
#include "settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFutureWatcher>
#include <QtConcurrentRun>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QProcess>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace {

Store *g_instance = nullptr;

constexpr auto kFlathubFile = "https://dl.flathub.org/repo/flathub.flatpakrepo"_L1;

// Remover qualquer um destes derruba o sistema ou a área de trabalho: a PStore se recusa
const QStringList &protectedPackages()
{
    static const QStringList list{
        u"apt"_s, u"dpkg"_s, u"systemd"_s, u"sudo"_s, u"polkitd"_s, u"packagekit"_s, u"network-manager"_s, u"sddm"_s,
        u"plasma-desktop"_s, u"plasma-workspace"_s, u"kwin-wayland"_s, u"kwin-x11"_s, u"kde-plasma-desktop"_s,
        u"qml6-module-perspicio-ui"_s, u"pstore"_s};
    return list;
}

QString readableRef(const QString &ref)
{
    const QStringList p = ref.split(u'/');
    return p.size() == 4 ? p.at(1) + (p.at(0) == "runtime"_L1 ? u' ' + p.at(3) : QString()) : ref;
}

QString sizeText(qint64 bytes) { return QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat); }

QVariantMap group(const QString &title, const QStringList &names)
{
    return {{u"title"_s, title}, {u"names"_s, names}};
}

}   // namespace

Store::Store(const QString &cacheDir, QObject *parent)
    : QObject(parent)
    , m_cacheDir(cacheDir)
    , m_db(cacheDir + u"/catalog.db"_s)
{
    g_instance = this;
    QDir().mkpath(m_cacheDir);
    m_db.open();

    // Pacotes instalados ou removidos por fora (apt, Discover, flatpak): a loja acompanha
    m_installedTimer.setSingleShot(true);
    m_installedTimer.setInterval(1500);
    connect(&m_installedTimer, &QTimer::timeout, this, &Store::readInstalled);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &path) {
        if (!m_watcher.files().contains(path))
            QTimer::singleShot(1000, this, [this, path] { m_watcher.addPath(path); });     // arquivo trocado por outro
        m_installedTimer.start();
    });
}

Store::~Store()
{
    if (g_instance == this)
        g_instance = nullptr;
}

Store *Store::instance() { return g_instance; }

Store *Store::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    return g_instance;
}

void Store::startUp()
{
    for (const QString &path : {u"/var/lib/dpkg/status"_s, u"/var/lib/flatpak/.changed"_s,
                                QDir::homePath() + u"/.local/share/flatpak/.changed"_s})
        if (QFileInfo::exists(path))
            m_watcher.addPath(path);
    runIndex();
    // Uma vez por dia, em segundo plano, se o usuário não desligou
    const QDateTime last = Settings::instance()->lastRefresh();
    if (Settings::instance()->autoRefresh() && (!last.isValid() || last.secsTo(QDateTime::currentDateTime()) > 24 * 3600))
        QTimer::singleShot(5000, this, [this] { refresh(false); });
}

// ---------- Catálogo ----------

void Store::openCatalog()
{
    m_db.open();
    ++m_revision;
    emit catalogChanged();
}

void Store::runIndex()
{
    if (m_indexing) {
        m_indexAgain = true;
        return;
    }
    m_indexing = true;
    emit indexingChanged();
    BackendProcess::start({u"index"_s, m_db.path(), QLocale().name()}, this, [this](const QJsonObject &m) {
        m_indexing = false;
        emit indexingChanged();
        if (m.value("event"_L1) == "error"_L1)
            emit failed(tr("O catálogo não pôde ser lido"), BackendProcess::errorText(m), m.value("message"_L1).toString());
        if (m.value("changed"_L1).toBool() || !m_db.isOpen())
            openCatalog();
        if (m_indexAgain) {
            m_indexAgain = false;
            runIndex();
            return;
        }
        readInstalled();
    });
}

void Store::readInstalled()
{
    if (m_readingInstalled) {
        m_readInstalledAgain = true;
        return;
    }
    m_readingInstalled = true;
    BackendProcess::start({u"installed"_s}, this, [this](const QJsonObject &m) {
        m_readingInstalled = false;
        const bool updated = m.value("event"_L1) == "installed"_L1 && m_db.setInstalled(m);
        if (updated)
            m_db.setExtras(nativeExtras(), appImageExtras());
        loadNative();
        if (updated) {
            ++m_revision;
            emit catalogChanged();
        }
        if (m_readInstalledAgain) {
            m_readInstalledAgain = false;
            readInstalled();
            return;                         // a leitura nova confere as operações pendentes
        }
        // O serviço disse que terminou; o que vale é o estado real do sistema
        const QList<Operation> finished = std::exchange(m_unconfirmed, {});
        for (const Operation &op : finished) {
            const bool present = m_db.isInstalled(op.format, op.names.value(0), op.scope);
            if (updated && present != (op.kind == "install"_L1))
                emit failed(tr("Falha: %1").arg(op.title), tr("O serviço de pacotes informou que terminou, mas nada mudou no sistema. Tente de novo."), {});
            else
                emit notify(op.doneText);
        }
    });
}

void Store::refresh(bool interactive)
{
    if (m_refreshing || m_running)
        return;
    m_refreshing = true;
    emit refreshingChanged();
    PkTransaction::start(u"RefreshCache"_s, {interactive}, interactive, this, [this, interactive](const PkTransaction::Result &apt) {
        BackendProcess::start({u"refresh"_s}, this, [this, interactive, apt](const QJsonObject &flatpak) {
            m_refreshing = false;
            emit refreshingChanged();
            const bool flatpakFailed = flatpak.value("event"_L1) == "error"_L1;
            if (apt.ok || !flatpakFailed)
                Settings::instance()->setLastRefresh(QDateTime::currentDateTime());
            // Em segundo plano os problemas ficam só no aviso da página de atualizações
            if (interactive && !apt.ok && !apt.cancelled)
                emit failed(tr("Os catálogos do APT não foram atualizados"), apt.error, apt.details);
            else if (interactive && flatpakFailed)
                emit failed(tr("Os catálogos do Flatpak não foram atualizados"), BackendProcess::errorText(flatpak), flatpak.value("message"_L1).toString());
            else if (interactive)
                emit notify(tr("Catálogos atualizados."));
            runIndex();
            checkUpdates();
        });
    });
}

QVariantList Store::categories() const
{
    // Mesma ordem dos bits em src/backend/categories.h
    const std::pair<QString, const char *> list[] = {
        {tr("Áudio e vídeo"), "play"}, {tr("Gráficos e fotos"), "image"}, {tr("Internet"), "globe"},
        {tr("Escritório"), "document"}, {tr("Jogos"), "game"}, {tr("Educação"), "education"},
        {tr("Ciência"), "science"}, {tr("Desenvolvimento"), "code"}, {tr("Utilitários"), "tools"}, {tr("Sistema"), "adjust"}};
    QVariantList out;
    int bit = 1;
    for (const auto &[name, icon] : list) {
        out.append(QVariantMap{{u"id"_s, bit}, {u"name"_s, name}, {u"icon"_s, QString::fromLatin1(icon)}});
        bit <<= 1;
    }
    return out;
}

// Seleção fixa de programas livres conhecidos. Só aparece o que existir no catálogo.
QStringList Store::highlights() const
{
    return {u"org.libreoffice.libreoffice"_s, u"libreoffice-writer"_s, u"org.gimp.gimp"_s, u"org.videolan.vlc"_s,
            u"org.mozilla.thunderbird"_s, u"org.inkscape.inkscape"_s, u"org.kde.krita"_s, u"org.audacityteam.audacity"_s,
            u"com.obsproject.studio"_s, u"org.kde.kdenlive"_s, u"org.keepassxc.keepassxc"_s, u"org.blender.blender"_s,
            u"com.calibre_ebook.calibre"_s};
}

const NativeCatalog &Store::bundledCatalog()
{
    static const NativeCatalog catalog = [] {
        QFile f(u":/pstore/native.json"_s);
        return NativeCatalog(f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray());
    }();
    return catalog;
}

QVariantList Store::nativeApps() const
{
    QVariantList out;
    for (const NativeCatalog::App &app : m_nativeCatalog.apps())
        out.append(m_nativeCatalog.state(app, m_db, m_nativeRepoPackages));
    return out;
}

QVariantMap Store::nativeStateFor(const QString &package) const
{
    if (package.isEmpty())
        return {};
    for (const NativeCatalog::App &app : m_nativeCatalog.apps()) {
        if (app.package != package && !app.formerPackages.contains(package))
            continue;
        const QVariantMap state = m_nativeCatalog.state(app, m_db, m_nativeRepoPackages);
        // Um pacote antigo só conta enquanto é ele que está instalado
        if (app.package == package || state.value(u"ref"_s) == package)
            return state;
    }
    return {};
}

qint64 Store::appIdForNative(const QString &package) const
{
    const QVariantMap state = nativeStateFor(package);
    return state.isEmpty() ? 0 : m_db.appForRef(u"deb"_s, state.value(u"ref"_s).toString()).value(u"id"_s).toLongLong();
}

qint64 Store::appIdForAppImage(const QString &id) const
{
    return m_db.appForRef(u"appimage"_s, id).value(u"id"_s).toLongLong();
}

// Só o que o sistema informa: disponibilidade e versão vêm do APT; o que não se sabe fica vazio
QList<CatalogDb::Extra> Store::nativeExtras() const
{
    QList<CatalogDb::Extra> list;
    const QList<NativeCatalog::App> &apps = m_nativeCatalog.apps();
    for (qsizetype i = 0; i < apps.size(); ++i) {
        const NativeCatalog::App &app = apps.at(i);
        const QVariantMap state = m_nativeCatalog.state(app, m_db, m_nativeRepoPackages);
        const bool installed = state.value(u"installed"_s).toBool();
        if (!installed && !state.value(u"available"_s).toBool())
            continue;
        CatalogDb::Extra e;
        e.id = m_nativeIds.value(app.package, CatalogDb::kNativeBase + i);
        e.key = CatalogDb::normalizeId(app.desktopId);
        e.matchKeys = {e.key};
        e.name = app.name;
        e.summary = app.description;
        e.icon = state.value(u"icon"_s).toString();
        e.format = u"deb"_s;
        e.ref = state.value(u"ref"_s).toString();
        e.origin = m_nativeCatalog.originLabel(m_nativeCatalog.origin());
        e.homepage = app.repository;
        e.desktopId = state.value(u"desktopId"_s).toString();
        e.version = state.value(u"availableVersion"_s).toString();
        e.fillOrigin = m_nativeCatalog.origin();         // já veio do catálogo AppStream do repositório
        if (installed) {
            e.fillExisting = true;
            // Mantenedor do pacote instalado, sem o endereço de e-mail
            e.developer = m_db.installedOrigin(u"deb"_s, e.ref).section(u'<', 0, 0).trimmed();
            e.license = NativeCatalog::installedLicense(e.ref);
        }
        list.append(e);
    }
    return list;
}

QList<CatalogDb::Extra> Store::appImageExtras() const
{
    QList<CatalogDb::Extra> list;
    if (!AppImages::instance())
        return list;
    for (const AppImageLibrary::Entry &a : AppImages::instance()->entries()) {
        CatalogDb::Extra e;
        e.id = CatalogDb::kAppImageBase + a.rowid;
        e.key = "appimage:"_L1 + a.id;
        // Correspondência só por identificador exato, nunca pelo nome
        for (const QString &k : {a.appstreamId, a.desktopId})
            if (const QString n = CatalogDb::normalizeId(k.trimmed()); !n.isEmpty() && !e.matchKeys.contains(n))
                e.matchKeys << n;
        e.name = a.name;
        e.summary = a.summary.isEmpty() ? a.comment : a.summary;
        e.icon = a.icon.isEmpty() ? u"theme:application-x-executable"_s : a.icon;
        e.format = u"appimage"_s;
        e.ref = a.id;
        e.appstreamId = a.appstreamId;
        e.version = a.version;
        e.license = a.license;
        e.homepage = a.homepage;
        e.developer = a.developer;
        e.description = a.description;
        e.desktopId = a.desktopId;
        e.screenshots = a.screenshots;
        e.installed = true;
        list.append(e);
    }
    return list;
}

void Store::applyExtras()
{
    if (!m_db.isOpen() || !m_db.setExtras(nativeExtras(), appImageExtras()))
        return;
    ++m_revision;
    emit catalogChanged();
}

// O que o repositório do Perspicio OS oferece. Sem rede e sem versões fixas no código:
// - as listas que o APT baixou e conferiu dizem se o repositório está disponível (campo Origin);
// - o PackageKit diz o candidato de cada pacote. Quando a versão do repositório já está instalada,
//   ele devolve só o pacote instalado: isso não significa que o repositório esteja indisponível.
void Store::loadNative()
{
    if (m_loadingNative) {
        m_loadNativeAgain = true;
        return;
    }
    m_loadingNative = true;
    // A descompactação das listas locais não deve bloquear a interface.
    auto *watcher = new QFutureWatcher<NativeCatalog::AptIndex>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        watcher->deleteLater();
        resolveNative(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run([] {
        return bundledCatalog().readAptLists(u"/var/lib/apt/lists"_s);
    }));
}

void Store::resolveNative(const NativeCatalog::AptIndex &index)
{
    const NativeCatalog catalog = bundledCatalog().withIndex(index);
    PkTransaction::start(u"Resolve"_s, {QVariant::fromValue(Pk::FilterArch), catalog.packageNames()}, false, this,
                         [this, catalog, index](const PkTransaction::Result &r) {
        m_loadingNative = false;
        m_nativeCatalog = catalog;
        // Uma nova ordenação do APT não pode trocar a ficha que já está aberta.
        for (const auto &app : catalog.apps()) {
            if (!m_nativeIds.contains(app.package))
                m_nativeIds.insert(app.package, CatalogDb::kNativeBase + m_nativeIds.size());
        }
        NativeCatalog::RepoPackages found;
        for (const PkPackage &p : r.packages) {
            if (p.info == Pk::Installed)
                continue;
            // Origem informada pelo PackageKit ou, se ela vier em outro formato, a versão publicada
            // nas listas do repositório
            if (m_nativeCatalog.isOfficialOrigin(p.origin()) || index.lists(p.name(), p.version()))
                found.insert(p.name(), {p.id, p.version()});
        }
        m_nativeRepoPackages = found;
        m_nativeRepoError.clear();
        if (!r.ok) {
            m_nativeRepo = u"error"_s;
            m_nativeRepoError = r.error;
        } else if (index.found || !found.isEmpty()) {
            m_nativeRepo = u"ready"_s;
        } else {
            // Nada oferecido: ou o repositório não está nas fontes, ou a lista dele ainda não foi
            // baixada (sem conexão, servidor fora do ar, assinatura recusada pelo APT)
            bool configured = false;
            const QFileInfoList files = QDir(u"/etc/apt/sources.list.d"_s).entryInfoList({u"*.list"_s, u"*.sources"_s}, QDir::Files)
                                      + QFileInfoList{QFileInfo(u"/etc/apt/sources.list"_s)};
            for (const QFileInfo &info : files) {
                QFile f(info.filePath());
                if (f.open(QIODevice::ReadOnly) && aptSourceMentions(QString::fromUtf8(f.read(256 * 1024)))) {
                    configured = true;
                    break;
                }
            }
            m_nativeRepo = configured ? u"empty"_s : u"absent"_s;
        }
        ++m_nativeRevision;
        emit nativeChanged();
        applyExtras();
        if (std::exchange(m_loadNativeAgain, false))
            loadNative();
    });
}

// Linhas ativas que apontam para o repositório do Perspicio OS (formato antigo e deb822)
bool Store::aptSourceMentions(const QString &text)
{
    // Cada bloco deb822 vale inteiro: "Enabled: no" pode vir antes ou depois de "URIs:"
    bool enabled = true, mentions = false;
    const QStringList lines = (text + u"\n\n"_s).split(u'\n');
    for (QString line : lines) {
        line = line.trimmed();
        if (line.isEmpty()) {
            if (enabled && mentions)
                return true;
            enabled = true;
            mentions = false;
            continue;
        }
        if (line.startsWith(u'#'))
            continue;
        if (line.startsWith("Enabled:"_L1, Qt::CaseInsensitive))
            enabled = !line.mid(8).trimmed().startsWith("no"_L1, Qt::CaseInsensitive);
        else if ((line.startsWith("deb "_L1) || line.startsWith("deb\t"_L1)) && line.contains("perspicio"_L1, Qt::CaseInsensitive))
            return true;                                   // formato de uma linha
        else if (line.startsWith("URIs:"_L1, Qt::CaseInsensitive) && line.contains("perspicio"_L1, Qt::CaseInsensitive))
            mentions = true;
    }
    return false;
}

void Store::prepareNativeUpdate(const QVariantMap &app)
{
    // Pacote com o nome antigo (iris, textus, audire): o novo o substitui por meio da instalação
    if (app.value(u"replaces"_s).toBool()) {
        QVariantMap offer = app;
        offer[u"ref"_s] = app.value(u"package"_s);
        prepareInstall(app.value(u"name"_s).toString(), offer);
        return;
    }
    prepareUpdate({QVariantMap{{u"name"_s, app.value(u"name"_s)}, {u"format"_s, u"deb"_s},
                               {u"ids"_s, QStringList{app.value(u"updateId"_s).toString()}}}});
}

// ---------- Informações sob demanda ----------

void Store::loadOfferInfo(const QVariantMap &offer)
{
    const qint64 id = offer.value(u"id"_s).toLongLong();
    const QString ref = offer.value(u"ref"_s).toString();
    if (offer.value(u"format"_s) == "appimage"_L1) {
        emit offerInfo(id, {{u"loaded"_s, true}});        // tudo é local e já está na ficha
        return;
    }
    if (offer.value(u"format"_s) == "flatpak"_L1) {
        BackendProcess::start({u"size"_s, offer.value(u"scope"_s).toString(), offer.value(u"origin"_s).toString(), ref}, this,
                              [this, id](const QJsonObject &m) {
            const bool ok = m.value("event"_L1) == "size"_L1;
            emit offerInfo(id, {{u"loaded"_s, true}, {u"download"_s, ok ? m.value("download"_L1).toVariant() : 0},
                                {u"installedSize"_s, ok ? m.value("installed"_L1).toVariant() : 0}});
        });
        return;
    }
    PkTransaction::start(u"Resolve"_s, {QVariant::fromValue(Pk::FilterArch | Pk::FilterNewest), QStringList{ref}}, false, this,
                         [this, id, ref](const PkTransaction::Result &r) {
        QVariantMap info{{u"loaded"_s, true}};
        PkPackage available, installed;
        for (const PkPackage &p : r.packages) {
            if (p.name() != ref)
                continue;
            (p.info == Pk::Installed ? installed : available) = p;
        }
        const PkPackage &shown = available.id.isEmpty() ? installed : available;
        info[u"found"_s] = !shown.id.isEmpty();
        if (!r.ok)
            info[u"error"_s] = r.error;
        if (shown.id.isEmpty()) {
            emit offerInfo(id, info);
            return;
        }
        info[u"version"_s] = shown.version();
        info[u"origin"_s] = originLabel(shown.origin());
        const bool isInstalled = available.id.isEmpty();
        PkTransaction::start(u"GetDetails"_s, {QStringList{shown.id}}, false, this,
                             [this, id, info, isInstalled](const PkTransaction::Result &d) mutable {
            if (!d.packageDetails.isEmpty()) {
                const QVariantMap m = d.packageDetails.first();
                const QVariant download = m.value(u"download-size"_s);
                info[isInstalled ? u"installedSize"_s : u"download"_s] =
                    !isInstalled && download.toULongLong() > 0 && download.toULongLong() != ~0ull ? download : m.value(u"size"_s);
            }
            emit offerInfo(id, info);
        });
    });
}

// ---------- Preparar e confirmar ----------

void Store::setPreparing(bool v)
{
    ++m_prepareSerial;
    if (m_preparing != v) {
        m_preparing = v;
        emit preparingChanged();
    }
}

void Store::ask(const QString &title, const QString &message, const QVariantList &items, const QString &confirmText,
                bool danger, const QList<Operation> &operations)
{
    setPreparing(false);
    m_pending = operations;
    emit confirmationRequested({{u"title"_s, title}, {u"message"_s, message}, {u"items"_s, items},
                                {u"confirmText"_s, confirmText}, {u"danger"_s, danger}});
}

void Store::confirm()
{
    const QList<Operation> ops = std::exchange(m_pending, {});
    for (const Operation &op : ops)
        enqueue(op);
}

void Store::dismiss()
{
    m_pending.clear();
    setPreparing(false);
}

// Simula a mudança no PackageKit e devolve o que mais seria instalado ou removido
void Store::prepareDebChange(const Operation &op, const QString &method, const QVariantList &args,
                             std::function<void(const QVariantList &, const QStringList &)> ready)
{
    const int serial = m_prepareSerial;
    PkTransaction::start(method, args, false, this, [this, op, ready, serial](const PkTransaction::Result &r) {
        if (serial != m_prepareSerial)
            return;               // o usuário já desistiu
        if (!r.ok) {
            setPreparing(false);
            emit failed(op.title, r.error, r.details);
            return;
        }
        QStringList installed, updated, removed;
        for (const PkPackage &p : r.packages) {
            if (op.names.contains(p.name()) && p.info != Pk::Removing)
                continue;
            if (p.info == Pk::Installing)
                installed << p.name();
            else if (p.info == Pk::Updating || p.info == Pk::Downgrading)
                updated << p.name();
            else if ((p.info == Pk::Removing || p.info == Pk::Obsoleting) && !(op.kind == "remove"_L1 && op.names.contains(p.name())))
                removed << p.name();
        }
        for (QStringList *l : {&installed, &updated, &removed}) {
            l->removeDuplicates();
            l->sort();
        }
        QVariantList items;
        if (!removed.isEmpty())
            items << group(tr("Também serão removidos (%1)").arg(removed.size()), removed);
        if (!installed.isEmpty())
            items << group(tr("Componentes necessários que serão instalados (%1)").arg(installed.size()), installed);
        if (!updated.isEmpty())
            items << group(tr("Também serão atualizados (%1)").arg(updated.size()), updated);
        ready(items, removed);
    });
}

namespace {
QString blockedBy(const QStringList &removed)
{
    for (const QString &p : removed)
        if (protectedPackages().contains(p))
            return p;
    return {};
}
}

void Store::prepareInstall(const QString &name, const QVariantMap &offer)
{
    if (m_preparing)
        return;
    setPreparing(true);
    const int serial = m_prepareSerial;
    Operation op;
    op.kind = u"install"_s;
    op.format = offer.value(u"format"_s).toString();
    op.title = tr("Instalando %1").arg(name);
    op.doneText = tr("%1 foi instalado.").arg(name);
    const QString ref = offer.value(u"ref"_s).toString();
    op.names = {ref};
    const QString title = tr("Instalar %1?").arg(name);

    if (op.format == "flatpak"_L1) {
        op.scope = offer.value(u"scope"_s).toString();
        op.remote = offer.value(u"origin"_s).toString();
        op.refs = {ref};
        BackendProcess::start({u"plan"_s, u"install"_s, op.scope, op.remote, ref}, this, [=, this](const QJsonObject &m) {
            if (serial != m_prepareSerial)
                return;
            if (m.value("event"_L1) != "plan"_L1) {
                setPreparing(false);
                emit failed(tr("Não foi possível preparar a instalação"), BackendProcess::errorText(m), m.value("message"_L1).toString());
                return;
            }
            QStringList extra;
            const QJsonArray items = m.value("items"_L1).toArray();
            for (const QJsonValue &v : items)
                if (const QString r = v.toObject().value("name"_L1).toString(); r != ref)
                    extra << readableRef(r);
            QVariantList groups;
            if (!extra.isEmpty())
                groups << group(tr("Componentes necessários que serão instalados (%1)").arg(extra.size()), extra);
            const qint64 download = m.value("download"_L1).toInteger();
            ask(title, tr("Formato Flatpak, de %1. Download: %2. No disco: %3.")
                           .arg(op.remote, sizeText(download), sizeText(m.value("installed"_L1).toInteger())),
                groups, tr("Instalar"), false, {op});
        });
        return;
    }

    PkTransaction::start(u"Resolve"_s, {QVariant::fromValue(Pk::FilterNotInstalled | Pk::FilterNewest | Pk::FilterArch), QStringList{ref}}, false, this,
                         [=, this](const PkTransaction::Result &r) mutable {
        if (serial != m_prepareSerial)
            return;
        // App nativo: só serve o pacote do repositório do Perspicio OS, não um de mesmo nome do Debian
        const QString origin = offer.value(u"requiredOrigin"_s).toString();
        PkPackage package;
        for (const PkPackage &p : r.packages)
            if (p.name() == ref && (origin.isEmpty() || p.origin().contains(origin, Qt::CaseInsensitive)))
                package = p;
        if (package.id.isEmpty()) {
            setPreparing(false);
            emit failed(tr("Não foi possível preparar a instalação"), r.ok ? Pk::errorText(8, {}) : r.error, r.details);
            return;
        }
        op.refs = {package.id};
        prepareDebChange(op, u"InstallPackages"_s, {QVariant::fromValue(Pk::OnlyTrusted | Pk::Simulate), op.refs},
                         [=, this](const QVariantList &items, const QStringList &removed) {
            if (const QString p = blockedBy(removed); !p.isEmpty()) {
                setPreparing(false);
                emit failed(tr("A instalação foi bloqueada"), tr("Instalar %1 removeria «%2», que é essencial para o sistema.").arg(name, p), {});
                return;
            }
            ask(title, tr("Formato DEB, versão %1, de %2.").arg(package.version(), package.origin().isEmpty() ? tr("APT") : originLabel(package.origin())),
                items, tr("Instalar"), !removed.isEmpty(), {op});
        });
    });
}

void Store::prepareRemove(const QString &name, const QVariantMap &offer)
{
    if (m_preparing)
        return;
    setPreparing(true);
    const int serial = m_prepareSerial;
    Operation op;
    op.kind = u"remove"_s;
    op.format = offer.value(u"format"_s).toString();
    op.title = tr("Removendo %1").arg(name);
    op.doneText = tr("%1 foi removido.").arg(name);
    const QString ref = offer.value(u"ref"_s).toString();
    op.names = {ref};
    const QString title = tr("Remover %1?").arg(name);

    if (op.format == "flatpak"_L1) {
        op.scope = offer.value(u"scope"_s).toString();
        op.remote = offer.value(u"origin"_s).toString();
        op.refs = {ref};
        ask(title, tr("O aplicativo Flatpak será removido. Seus documentos e as configurações dele continuam no computador."), {}, tr("Remover"), true, {op});
        return;
    }
    PkTransaction::start(u"Resolve"_s, {QVariant::fromValue(Pk::FilterInstalled | Pk::FilterArch), QStringList{ref}}, false, this,
                         [=, this](const PkTransaction::Result &r) mutable {
        if (serial != m_prepareSerial)
            return;
        PkPackage package;
        for (const PkPackage &p : r.packages)
            if (p.name() == ref)
                package = p;
        if (package.id.isEmpty()) {
            setPreparing(false);
            emit failed(tr("Não foi possível preparar a remoção"), r.ok ? Pk::errorText(7, {}) : r.error, r.details);
            return;
        }
        op.refs = {package.id};
        prepareDebChange(op, u"RemovePackages"_s, {QVariant::fromValue(Pk::Simulate), op.refs, true, false},
                         [=, this](const QVariantList &items, const QStringList &removed) {
            if (const QString p = blockedBy(removed + QStringList{ref}); !p.isEmpty()) {
                setPreparing(false);
                emit failed(tr("A remoção foi bloqueada"), p == ref
                                ? tr("%1 é essencial para o sistema e não pode ser removido por aqui.").arg(name)
                                : tr("Remover %1 também removeria «%2», que é essencial para o sistema.").arg(name, p), {});
                return;
            }
            ask(title, tr("O pacote DEB será removido. Seus documentos e as configurações pessoais dele continuam no computador."),
                items, tr("Remover"), true, {op});
        });
    });
}

void Store::prepareUpdate(const QVariantList &items)
{
    if (m_preparing || items.isEmpty())
        return;
    Operation deb;
    deb.kind = u"update"_s;
    deb.format = u"deb"_s;
    QHash<QString, Operation> flatpak;
    QStringList names;
    for (const QVariant &v : items) {
        const QVariantMap m = v.toMap();
        if (m.value(u"external"_s).toBool())
            continue;                 // atualizações do sistema: ficam com o PConfig
        const QString name = m.value(u"name"_s).toString();
        names << name;
        const QStringList ids = m.value(u"ids"_s).toStringList();
        if (m.value(u"format"_s) == "deb"_L1) {
            deb.refs << ids;
            for (const QString &id : ids)
                deb.names << id.section(u';', 0, 0);
        } else {
            Operation &op = flatpak[m.value(u"scope"_s).toString()];
            op.kind = u"update"_s;
            op.format = u"flatpak"_s;
            op.scope = m.value(u"scope"_s).toString();
            op.refs << ids;
            op.names << ids;
        }
    }
    if (names.isEmpty())
        return;
    const bool one = names.size() == 1;
    const QString title = one ? tr("Atualizar %1?").arg(names.first()) : tr("Atualizar tudo?");
    QList<Operation> ops;
    if (!deb.refs.isEmpty())
        ops << deb;
    ops << flatpak.values();
    for (Operation &op : ops) {
        op.title = one ? tr("Atualizando %1").arg(names.first()) : op.format == "deb"_L1 ? tr("Atualizando pacotes DEB") : tr("Atualizando Flatpaks");
        op.doneText = one ? tr("%1 foi atualizado.").arg(names.first()) : op.format == "deb"_L1 ? tr("Pacotes DEB atualizados.") : tr("Flatpaks atualizados.");
    }
    const QString message = one ? tr("A versão nova substitui a atual. Feche o aplicativo antes de continuar.")
                                : tr("%1 itens receberão a versão nova.").arg(names.size());
    if (deb.refs.isEmpty()) {
        setPreparing(true);
        ask(title, message, {}, tr("Atualizar"), false, ops);
        return;
    }
    setPreparing(true);
    prepareDebChange(ops.first(), u"UpdatePackages"_s, {QVariant::fromValue(Pk::OnlyTrusted | Pk::Simulate), deb.refs},
                     [=, this](const QVariantList &groups, const QStringList &removed) {
        if (const QString p = blockedBy(removed); !p.isEmpty()) {
            setPreparing(false);
            emit failed(tr("A atualização foi bloqueada"), tr("Ela removeria «%1», que é essencial para o sistema.").arg(p), {});
            return;
        }
        ask(title, message, groups, tr("Atualizar"), !removed.isEmpty(), ops);
    });
}

// ---------- Fila de operações ----------

void Store::enqueue(const Operation &op)
{
    m_queue.append(op);
    emit operationChanged();
    if (!m_running)
        next();
}

QVariantMap Store::current() const
{
    if (!m_running)
        return {};
    return {{u"title"_s, m_current.title}, {u"percent"_s, m_current.percent}, {u"status"_s, m_current.status},
            {u"kind"_s, m_current.kind}, {u"cancelling"_s, m_current.cancelling}};
}

bool Store::isBusyWith(const QString &format, const QString &ref) const
{
    auto matches = [&](const Operation &op) { return op.format == format && op.names.contains(ref); };
    return (m_running && matches(m_current)) || std::any_of(m_queue.begin(), m_queue.end(), matches);
}

void Store::next()
{
    if (m_running || m_queue.isEmpty())
        return;
    m_current = m_queue.takeFirst();
    m_current.status = tr("Preparando…");
    m_running = true;
    emit operationChanged();

    if (m_current.format == "deb"_L1) {
        QString method = u"InstallPackages"_s;
        QVariantList args{QVariant::fromValue(Pk::OnlyTrusted), m_current.refs};
        if (m_current.kind == "update"_L1) {
            method = u"UpdatePackages"_s;
        } else if (m_current.kind == "remove"_L1) {
            method = u"RemovePackages"_s;
            // allow_deps: a lista completa já foi mostrada e aceita; autoremove: nunca
            args = {QVariant::fromValue(0ull), m_current.refs, true, false};
        }
        m_pk = PkTransaction::start(method, args, true, this, [this](const PkTransaction::Result &r) {
            finishCurrent(r.ok, r.cancelled, r.error, r.details, r.restartNeeded);
        });
        connect(m_pk, &PkTransaction::progress, this, [this](int percent, const QString &status) {
            m_current.percent = percent;
            if (!m_current.cancelling)
                m_current.status = status;
            emit operationChanged();
        });
        return;
    }

    if (!m_current.command.isEmpty() && m_current.command.first() == "flatpak"_L1) {
        auto *p = new QProcess(this);
        p->setProcessChannelMode(QProcess::MergedChannels);
        auto done = [this, p](bool ok) {
            const QString output = QString::fromUtf8(p->readAll()).trimmed();
            p->deleteLater();
            finishCurrent(ok, false, tr("O Flatpak não conseguiu alterar as fontes. Verifique a internet e a autorização."), output, false);
        };
        connect(p, &QProcess::finished, this, [done](int code, QProcess::ExitStatus s) { done(code == 0 && s == QProcess::NormalExit); });
        connect(p, &QProcess::errorOccurred, this, [done](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) done(false); });
        p->start(m_current.command.first(), m_current.command.mid(1), QIODevice::ReadOnly);
        return;
    }

    const QStringList args = m_current.command.isEmpty()
        ? QStringList{u"run"_s, m_current.kind, m_current.scope, m_current.remote.isEmpty() ? u"-"_s : m_current.remote} + m_current.refs
        : m_current.command;
    m_process = BackendProcess::start(args, this, [this](const QJsonObject &m) {
        const bool ok = m.value("event"_L1) == "done"_L1;
        finishCurrent(ok, m.value("code"_L1) == "cancelled"_L1, BackendProcess::errorText(m), m.value("message"_L1).toString(), false);
    });
    connect(m_process, &BackendProcess::message, this, [this](const QJsonObject &m) {
        const QString event = m.value("event"_L1).toString();
        if (event == "progress"_L1)
            m_current.percent = m.value("percent"_L1).toInt();
        else if (event == "status"_L1 && !m_current.cancelling)
            m_current.status = (m.value("action"_L1) == "remove"_L1 ? tr("Removendo %1…") : tr("Baixando e instalando %1…"))
                                   .arg(readableRef(m.value("name"_L1).toString()));
        emit operationChanged();
    });
}

void Store::cancelCurrent()
{
    if (!m_running || m_current.cancelling || m_current.kind == "source"_L1)
        return;
    m_current.cancelling = true;
    m_current.status = tr("Cancelando…");
    if (m_pk)
        m_pk->cancel();
    if (m_process)
        m_process->cancel();
    emit operationChanged();
}

void Store::finishCurrent(bool ok, bool cancelled, const QString &error, const QString &details, bool restart)
{
    Operation op = m_current;
    if (restart)
        op.doneText = tr("%1 Reinicie o computador para concluir.").arg(op.doneText);
    m_running = false;
    m_current = {};
    if (ok && (op.kind == "install"_L1 || op.kind == "remove"_L1))
        m_unconfirmed.append(op);           // só anuncia depois de conferir (veja readInstalled)
    else if (ok)
        emit notify(op.doneText);
    else if (cancelled)
        emit notify(tr("Operação cancelada."));
    else
        emit failed(tr("Falha: %1").arg(op.title), error, details);
    emit operationChanged();

    readInstalled();
    if (op.kind == "source"_L1) {
        loadSources();
        if (ok)
            refresh(true);
    } else if (ok && m_updatesChecked && m_queue.isEmpty()) {
        checkUpdates();
    }
    // A versão nova pode ser mais recente que o catálogo guardado: atualiza a lista do Flatpak
    if (ok && op.kind == "update"_L1 && op.format == "flatpak"_L1)
        BackendProcess::start({u"refresh"_s}, this, [this](const QJsonObject &) { runIndex(); });
    next();
}

// ---------- Atualizações ----------

void Store::checkUpdates()
{
    if (m_checking > 0)
        return;
    m_checking = 2;
    m_updatesError.clear();
    m_debUpdates.clear();
    m_flatpakUpdates.clear();
    emit updatesChanged();

    PkTransaction::start(u"GetUpdates"_s, {QVariant::fromValue(Pk::FilterNone)}, false, this, [this](const PkTransaction::Result &r) {
        if (!r.ok)
            m_updatesError = r.error;
        QHash<QString, qsizetype> byApp;
        QVariantMap system{{u"name"_s, tr("Sistema e componentes")}, {u"format"_s, u"deb"_s}, {u"icon"_s, u"theme:system-software-update"_s}, {u"system"_s, true}};
        QStringList ids, names;
        bool security = false;
        for (const PkPackage &p : r.packages) {
            if (p.info == Pk::Blocked)
                continue;
            QVariantMap app = m_db.appForRef(u"deb"_s, p.name());
            for (const NativeCatalog::App &native : m_nativeCatalog.apps()) {
                if (native.package == p.name() || native.formerPackages.contains(p.name())) {
                    app[u"name"_s] = native.name;
                    app[u"icon"_s] = m_nativeCatalog.state(native, m_db, {}).value(u"icon"_s);
                }
            }
            if (app.isEmpty()) {
                ids << p.id;
                names << p.name();
                security = security || p.info == Pk::Security;
                continue;
            }
            m_debUpdates.append(QVariantMap{
                {u"name"_s, app.value(u"name"_s)}, {u"icon"_s, app.value(u"icon"_s)}, {u"appId"_s, app.value(u"id"_s)}, {u"format"_s, u"deb"_s},
                {u"from"_s, m_db.installedVersion(u"deb"_s, p.name())}, {u"to"_s, p.version()}, {u"ids"_s, QStringList{p.id}},
                {u"security"_s, p.info == Pk::Security}});
        }
        if (!ids.isEmpty()) {
            names.sort();
            system[u"ids"_s] = ids;
            system[u"components"_s] = names;
            system[u"security"_s] = security;
            // A PStore cuida dos aplicativos; o sistema é do PConfig. Sem ele instalado, a PStore
            // continua atualizando tudo, para ninguém ficar sem correções de segurança
            system[u"external"_s] = m_nativeCatalog.isInstalled(u"pconfig"_s, m_db);
            m_debUpdates.append(system);
        }
        updatesFinished();
    });

    BackendProcess::start({u"updates"_s}, this, [this](const QJsonObject &m) {
        if (m.value("event"_L1) != "updates"_L1 || !m.value("error"_L1).toString().isEmpty())
            m_updatesError = BackendProcess::errorText(m);
        QHash<QString, QStringList> runtimes;         // por escopo
        const QJsonArray list = m.value("updates"_L1).toArray();
        for (const QJsonValue &v : list) {
            const QJsonObject o = v.toObject();
            const QString ref = o.value("ref"_L1).toString(), scope = o.value("scope"_L1).toString();
            if (!o.value("app"_L1).toBool()) {
                runtimes[scope] << ref;
                continue;
            }
            const QVariantMap app = m_db.appForRef(u"flatpak"_s, ref);
            const QString to = app.value(u"version"_s).toString(), from = o.value("version"_L1).toString();
            m_flatpakUpdates.append(QVariantMap{
                {u"name"_s, app.isEmpty() ? o.value("name"_L1).toString() : app.value(u"name"_s)}, {u"icon"_s, app.value(u"icon"_s)},
                {u"appId"_s, app.value(u"id"_s)}, {u"format"_s, u"flatpak"_s}, {u"scope"_s, scope}, {u"from"_s, from},
                {u"to"_s, to != from ? to : QString()}, {u"ids"_s, QStringList{ref}}});
        }
        for (auto it = runtimes.cbegin(); it != runtimes.cend(); ++it) {
            QStringList names;
            for (const QString &r : it.value())
                names << readableRef(r);
            m_flatpakUpdates.append(QVariantMap{{u"name"_s, tr("Componentes do Flatpak")}, {u"format"_s, u"flatpak"_s}, {u"scope"_s, it.key()},
                {u"icon"_s, u"theme:package-x-generic"_s}, {u"system"_s, true}, {u"ids"_s, it.value()}, {u"components"_s, names}});
        }
        updatesFinished();
    });
}

void Store::updatesFinished()
{
    if (--m_checking > 0)
        return;
    m_checking = 0;
    m_updatesChecked = true;
    m_updates = m_debUpdates + m_flatpakUpdates;
    m_updateCount = int(std::count_if(m_updates.cbegin(), m_updates.cend(), [](const QVariant &v) { return !v.toMap().value(u"external"_s).toBool(); }));
    // Aplicativos em ordem alfabética, componentes por último
    std::stable_sort(m_updates.begin(), m_updates.end(), [](const QVariant &a, const QVariant &b) {
        const QVariantMap x = a.toMap(), y = b.toMap();
        const bool sx = x.value(u"system"_s).toBool(), sy = y.value(u"system"_s).toBool();
        return sx != sy ? sy : x.value(u"name"_s).toString().localeAwareCompare(y.value(u"name"_s).toString()) < 0;
    });
    emit updatesChanged();
}

// ---------- Fontes ----------

bool Store::flatpakAvailable() const
{
    static const bool available = !QStandardPaths::findExecutable(u"flatpak"_s).isEmpty();
    return available;
}

bool Store::hasFlathub() const
{
    return std::any_of(m_flatpakSources.begin(), m_flatpakSources.end(), [](const QVariant &v) {
        return v.toMap().value(u"url"_s).toString().contains("dl.flathub.org"_L1);
    });
}

// O PackageKit do Debian pode não listar as fontes no formato novo (deb822, "*.sources").
// Só leitura, para a lista mostrada ao usuário ficar completa.
static QVariantList deb822Sources()
{
    QVariantList out;
    const QFileInfoList files = QDir(u"/etc/apt/sources.list.d"_s).entryInfoList({u"*.sources"_s}, QDir::Files);
    for (const QFileInfo &info : files) {
        QFile f(info.filePath());
        if (!f.open(QIODevice::ReadOnly))
            continue;
        QHash<QString, QString> entry;
        auto flush = [&] {
            const QString uri = entry.value(u"uris"_s).section(u' ', 0, 0);
            if (!uri.isEmpty())
                out.append(QVariantMap{{u"kind"_s, u"apt"_s}, {u"name"_s, QString(uri.section(u"://"_s, 1) + " · "_L1 + entry.value(u"suites"_s))},
                    {u"detail"_s, QString(info.fileName() + " · "_L1 + entry.value(u"components"_s))},
                    {u"enabled"_s, entry.value(u"enabled"_s).compare("no"_L1, Qt::CaseInsensitive) != 0}});
            entry.clear();
        };
        const QStringList lines = QString::fromUtf8(f.read(256 * 1024)).split(u'\n');
        for (const QString &line : lines) {
            if (line.trimmed().isEmpty())
                flush();
            else if (!line.startsWith(u'#') && !line.startsWith(u' '))
                entry[line.section(u':', 0, 0).toLower()] = line.section(u':', 1).simplified();
        }
        flush();
    }
    return out;
}

void Store::loadSources()
{
    PkTransaction::start(u"GetRepoList"_s, {QVariant::fromValue(Pk::FilterNone)}, false, this, [this](const PkTransaction::Result &r) {
        const bool complete = std::any_of(r.repos.begin(), r.repos.end(), [](const QVariantMap &m) { return m.value(u"id"_s).toString().contains(".sources"_L1); });
        m_aptSources = complete ? QVariantList() : deb822Sources();
        for (const QVariantMap &repo : r.repos)
            m_aptSources.append(QVariantMap{{u"kind"_s, u"apt"_s}, {u"name"_s, repo.value(u"description"_s)}, {u"detail"_s, repo.value(u"id"_s)},
                                            {u"enabled"_s, repo.value(u"enabled"_s)}});
        m_sources = m_aptSources + m_flatpakSources;
        emit sourcesChanged();
    });
    BackendProcess::start({u"remotes"_s}, this, [this](const QJsonObject &m) {
        m_flatpakSources.clear();
        const QJsonArray list = m.value("remotes"_L1).toArray();
        for (const QJsonValue &v : list) {
            QVariantMap o = v.toObject().toVariantMap();
            o[u"kind"_s] = u"flatpak"_s;
            o[u"remote"_s] = o.value(u"name"_s);
            if (!o.value(u"title"_s).toString().isEmpty())
                o[u"name"_s] = o.value(u"title"_s);
            o[u"detail"_s] = QString(o.value(u"url"_s).toString() + (o.value(u"scope"_s) == "user"_L1 ? tr(" · só deste usuário") : tr(" · todo o sistema")));
            m_flatpakSources.append(o);
        }
        m_sources = m_aptSources + m_flatpakSources;
        emit sourcesChanged();
    });
}

void Store::prepareAddFlathub()
{
    Operation op;
    op.kind = u"source"_s;
    op.format = u"source"_s;
    op.title = tr("Adicionando o Flathub");
    op.doneText = tr("Flathub adicionado.");
    op.command = {u"flatpak"_s, u"remote-add"_s, u"--system"_s, u"--if-not-exists"_s, u"flathub"_s, kFlathubFile};
    ask(tr("Adicionar o Flathub?"), tr("O Flathub é o principal repositório de aplicativos Flatpak. Ele será adicionado às fontes do sistema a partir do endereço oficial (dl.flathub.org) e poderá ser desligado depois."),
        {}, tr("Adicionar"), false, {op});
}

void Store::prepareEnableRemote(const QVariantMap &source, bool enabled)
{
    const QString name = source.value(u"name"_s).toString();
    Operation op;
    op.kind = u"source"_s;
    op.format = u"source"_s;
    op.title = enabled ? tr("Ligando %1").arg(name) : tr("Desligando %1").arg(name);
    op.doneText = enabled ? tr("%1 foi ligado.").arg(name) : tr("%1 foi desligado.").arg(name);
    op.command = {u"enable-remote"_s, source.value(u"scope"_s).toString(), source.value(u"remote"_s).toString(), enabled ? u"1"_s : u"0"_s};
    ask(enabled ? tr("Ligar %1?").arg(name) : tr("Desligar %1?").arg(name),
        enabled ? tr("Os aplicativos desta fonte voltam a aparecer na loja.")
                : tr("Os aplicativos desta fonte deixam de aparecer e de receber atualizações. O que já está instalado continua funcionando."),
        {}, enabled ? tr("Ligar") : tr("Desligar"), false, {op});
}

// ---------- Abrir ----------

void Store::openSystemUpdates()
{
    if (!QProcess::startDetached(u"pconfig"_s, {u"updates"_s}))
        emit failed(tr("Não foi possível abrir o PConfig"), tr("Abra as Configurações do sistema pelo menu de aplicativos."), {});
}

void Store::launch(const QString &name, const QVariantMap &offer)
{
    const bool flatpak = offer.value(u"format"_s) == "flatpak"_L1;
    const QString target = flatpak ? "flatpak:"_L1 + offer.value(u"ref"_s).toString().section(u'/', 1, 1) : offer.value(u"desktopId"_s).toString();
    BackendProcess::start({u"launch"_s, target}, this, [this, name](const QJsonObject &m) {
        if (m.value("event"_L1) == "error"_L1)
            emit failed(tr("Não foi possível abrir %1").arg(name), BackendProcess::errorText(m), m.value("message"_L1).toString());
    });
}
