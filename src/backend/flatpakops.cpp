// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// Operações com a libflatpak. Instalações do sistema passam pelo ajudante oficial do Flatpak,
// que pede a senha pelo Polkit; este programa roda sempre como o usuário comum.
#include "commands.h"
#include "json.h"

#include <flatpak.h>

#include <algorithm>

namespace {

using Installations = std::vector<std::pair<std::string, FlatpakInstallation *>>;

struct Holder
{
    Holder()
    {
        system = flatpak_get_system_installations(nullptr, nullptr);
        for (guint i = 0; system && i < system->len; ++i)
            all.emplace_back("system", FLATPAK_INSTALLATION(g_ptr_array_index(system, i)));
        user = flatpak_installation_new_user(nullptr, nullptr);
        if (user)
            all.emplace_back("user", user);
    }
    ~Holder()
    {
        if (system)
            g_ptr_array_unref(system);
        g_clear_object(&user);
    }
    FlatpakInstallation *find(const std::string &scope) const
    {
        const auto it = std::find_if(all.begin(), all.end(), [&](const auto &p) { return p.first == scope; });
        return it == all.end() ? nullptr : it->second;
    }
    GPtrArray *system = nullptr;
    FlatpakInstallation *user = nullptr;
    Installations all;
};

std::string errorCode(const GError *e)
{
    if (g_error_matches(e, G_IO_ERROR, G_IO_ERROR_CANCELLED) || g_error_matches(e, FLATPAK_ERROR, FLATPAK_ERROR_ABORTED))
        return "cancelled";
    if (g_error_matches(e, FLATPAK_ERROR, FLATPAK_ERROR_PERMISSION_DENIED) || g_error_matches(e, G_DBUS_ERROR, G_DBUS_ERROR_AUTH_FAILED)
        || g_error_matches(e, FLATPAK_ERROR, FLATPAK_ERROR_AUTHENTICATION_FAILED))
        return "not-authorized";
    if (g_error_matches(e, FLATPAK_ERROR, FLATPAK_ERROR_UNTRUSTED))
        return "untrusted";
    if (g_error_matches(e, FLATPAK_ERROR, FLATPAK_ERROR_OUT_OF_SPACE) || g_error_matches(e, G_IO_ERROR, G_IO_ERROR_NO_SPACE))
        return "no-space";
    if (g_error_matches(e, FLATPAK_ERROR, FLATPAK_ERROR_RUNTIME_NOT_FOUND))
        return "runtime";
    if (e->domain == G_RESOLVER_ERROR || g_error_matches(e, G_IO_ERROR, G_IO_ERROR_HOST_NOT_FOUND)
        || g_error_matches(e, G_IO_ERROR, G_IO_ERROR_NETWORK_UNREACHABLE) || g_error_matches(e, G_IO_ERROR, G_IO_ERROR_TIMED_OUT)
        || g_error_matches(e, G_IO_ERROR, G_IO_ERROR_CONNECTION_REFUSED))
        return "network";
    return "flatpak";
}

struct State
{
    bool plan = false;
    int total = 1;
    int done = 0;
    bool failed = false;
    std::string firstErrorCode, firstError;
};

const char *kindName(FlatpakTransactionOperationType t)
{
    switch (t) {
    case FLATPAK_TRANSACTION_OPERATION_INSTALL:
    case FLATPAK_TRANSACTION_OPERATION_INSTALL_BUNDLE: return "install";
    case FLATPAK_TRANSACTION_OPERATION_UPDATE: return "update";
    case FLATPAK_TRANSACTION_OPERATION_UNINSTALL: return "remove";
    default: return "other";
    }
}

gboolean onReady(FlatpakTransaction *transaction, gpointer data)
{
    auto *state = static_cast<State *>(data);
    g_autolist(FlatpakTransactionOperation) ops = flatpak_transaction_get_operations(transaction);
    state->total = std::max(1, static_cast<int>(g_list_length(ops)));
    if (!state->plan)
        return TRUE;
    JsonList list;
    int64_t download = 0, installed = 0;
    for (GList *l = ops; l; l = l->next) {
        auto *op = FLATPAK_TRANSACTION_OPERATION(l->data);
        const FlatpakTransactionOperationType type = flatpak_transaction_operation_get_operation_type(op);
        download += static_cast<int64_t>(flatpak_transaction_operation_get_download_size(op));
        installed += static_cast<int64_t>(flatpak_transaction_operation_get_installed_size(op));
        list.add(Json().str("action", kindName(type)).str("name", flatpak_transaction_operation_get_ref(op)).text());
    }
    Json().str("event", "plan").raw("items", list.text()).num("download", download).num("installed", installed).print();
    return FALSE;      // planejamento: descreve e para antes de mudar qualquer coisa
}

void onProgress(FlatpakTransactionProgress *progress, gpointer data)
{
    auto *state = static_cast<State *>(data);
    const int percent = (state->done * 100 + flatpak_transaction_progress_get_progress(progress)) / state->total;
    Json().str("event", "progress").num("percent", std::min(100, percent)).print();
}

void onNewOperation(FlatpakTransaction *, FlatpakTransactionOperation *op, FlatpakTransactionProgress *progress, gpointer data)
{
    Json().str("event", "status").str("action", kindName(flatpak_transaction_operation_get_operation_type(op)))
          .str("name", flatpak_transaction_operation_get_ref(op)).print();
    flatpak_transaction_progress_set_update_frequency(progress, 200);
    g_signal_connect(progress, "changed", G_CALLBACK(onProgress), data);
}

void onOperationDone(FlatpakTransaction *, FlatpakTransactionOperation *, const char *, FlatpakTransactionResult, gpointer data)
{
    ++static_cast<State *>(data)->done;
}

gboolean onOperationError(FlatpakTransaction *, FlatpakTransactionOperation *op, const GError *error,
                          FlatpakTransactionErrorDetails details, gpointer data)
{
    auto *state = static_cast<State *>(data);
    if (g_error_matches(error, FLATPAK_ERROR, FLATPAK_ERROR_SKIPPED))
        return TRUE;
    const bool optional = details & FLATPAK_TRANSACTION_ERROR_DETAILS_NON_FATAL;
    if (!optional) {
        state->failed = true;
        if (state->firstError.empty()) {
            state->firstErrorCode = errorCode(error);
            state->firstError = text(flatpak_transaction_operation_get_ref(op)) + ": " + error->message;
        }
    }
    return optional;
}

// Um aplicativo não pode acrescentar repositórios por conta própria
gboolean refuseNewRemote(FlatpakTransaction *, gint, const char *, const char *, const char *, gpointer) { return FALSE; }

int chooseRemote(FlatpakTransaction *, const char *, const char *, const char *const *, gpointer) { return 0; }

}   // namespace

int runRemotes()
{
    Holder h;
    JsonList list;
    for (const auto &[scope, installation] : h.all) {
        g_autoptr(GPtrArray) remotes = flatpak_installation_list_remotes(installation, nullptr, nullptr);
        for (guint i = 0; remotes && i < remotes->len; ++i) {
            auto *r = FLATPAK_REMOTE(g_ptr_array_index(remotes, i));
            g_autofree char *title = flatpak_remote_get_title(r);
            g_autofree char *url = flatpak_remote_get_url(r);
            list.add(Json().str("scope", scope).str("name", flatpak_remote_get_name(r)).str("title", title).str("url", url)
                         .flag("enabled", !flatpak_remote_get_disabled(r)).flag("verified", flatpak_remote_get_gpg_verify(r)).text());
        }
    }
    Json().str("event", "remotes").raw("remotes", list.text()).print();
    return 0;
}

int runSize(const std::string &scope, const std::string &remote, const std::string &ref, GCancellable *cancellable)
{
    Holder h;
    FlatpakInstallation *installation = h.find(scope);
    g_autoptr(GError) error = nullptr;
    g_autoptr(FlatpakRef) parsed = flatpak_ref_parse(ref.c_str(), &error);
    if (!installation || !parsed)
        return fail("flatpak", ref);
    guint64 download = 0, installed = 0;
    if (!flatpak_installation_fetch_remote_size_sync(installation, remote.c_str(), parsed, &download, &installed, cancellable, &error))
        return fail(errorCode(error), error->message);
    Json().str("event", "size").num("download", static_cast<int64_t>(download)).num("installed", static_cast<int64_t>(installed)).print();
    return 0;
}

int runEnableRemote(const std::string &scope, const std::string &name, bool enabled)
{
    Holder h;
    FlatpakInstallation *installation = h.find(scope);
    if (!installation)
        return fail("flatpak", scope);
    g_autoptr(GError) error = nullptr;
    g_autoptr(FlatpakRemote) remote = flatpak_installation_get_remote_by_name(installation, name.c_str(), nullptr, &error);
    if (remote) {
        flatpak_remote_set_disabled(remote, !enabled);
        if (flatpak_installation_modify_remote(installation, remote, nullptr, &error)) {
            Json().str("event", "done").print();
            return 0;
        }
    }
    return fail(errorCode(error), error->message);
}

int runRefresh(GCancellable *cancellable)
{
    Holder h;
    const char *arch = flatpak_get_default_arch();
    std::string problem, code;
    for (const auto &[scope, installation] : h.all) {
        g_autoptr(GPtrArray) remotes = flatpak_installation_list_remotes(installation, nullptr, nullptr);
        for (guint i = 0; remotes && i < remotes->len; ++i) {
            auto *r = FLATPAK_REMOTE(g_ptr_array_index(remotes, i));
            if (flatpak_remote_get_disabled(r) || flatpak_remote_get_noenumerate(r))
                continue;
            g_autoptr(GError) error = nullptr;
            if (!flatpak_installation_update_appstream_full_sync(installation, flatpak_remote_get_name(r), arch, nullptr, nullptr, nullptr, cancellable, &error)) {
                code = errorCode(error);
                problem = text(flatpak_remote_get_name(r)) + ": " + error->message;
            }
        }
    }
    if (!problem.empty())
        return fail(code, problem);
    Json().str("event", "done").print();
    return 0;
}

int runUpdates(GCancellable *cancellable)
{
    Holder h;
    JsonList list;
    std::string problem, code;
    for (const auto &[scope, installation] : h.all) {
        g_autoptr(GError) error = nullptr;
        g_autoptr(GPtrArray) refs = flatpak_installation_list_installed_refs_for_update(installation, cancellable, &error);
        if (!refs) {
            code = errorCode(error);
            problem = error->message;
            continue;
        }
        for (guint i = 0; i < refs->len; ++i) {
            auto *ref = FLATPAK_INSTALLED_REF(g_ptr_array_index(refs, i));
            g_autofree char *full = flatpak_ref_format_ref(FLATPAK_REF(ref));
            list.add(Json().str("ref", full).str("scope", scope).str("origin", flatpak_installed_ref_get_origin(ref))
                         .str("name", flatpak_installed_ref_get_appdata_name(ref))
                         .str("version", flatpak_installed_ref_get_appdata_version(ref))
                         .flag("app", flatpak_ref_get_kind(FLATPAK_REF(ref)) == FLATPAK_REF_KIND_APP).text());
        }
    }
    Json().str("event", "updates").raw("updates", list.text()).str("error", problem).str("code", code).print();
    return 0;
}

int runTransaction(bool plan, const std::string &action, const std::string &scope,
                   const std::string &remote, const std::vector<std::string> &refs, GCancellable *cancellable)
{
    Holder h;
    FlatpakInstallation *installation = h.find(scope);
    if (!installation)
        return fail("flatpak", scope);
    g_autoptr(GError) error = nullptr;
    g_autoptr(FlatpakTransaction) t = flatpak_transaction_new_for_installation(installation, cancellable, &error);
    if (!t)
        return fail(errorCode(error), error->message);
    if (scope == "user")
        flatpak_transaction_add_default_dependency_sources(t);     // reaproveita bases já instaladas no sistema

    for (const std::string &ref : refs) {
        gboolean ok = FALSE;
        if (action == "install")
            ok = flatpak_transaction_add_install(t, remote.c_str(), ref.c_str(), nullptr, &error);
        else if (action == "remove")
            ok = flatpak_transaction_add_uninstall(t, ref.c_str(), &error);
        else if (action == "update")
            ok = flatpak_transaction_add_update(t, ref.c_str(), nullptr, nullptr, &error);
        else
            return fail("usage", action);
        if (!ok)
            return fail(errorCode(error), error->message);
    }

    State state;
    state.plan = plan;
    g_signal_connect(t, "ready", G_CALLBACK(onReady), &state);
    g_signal_connect(t, "new-operation", G_CALLBACK(onNewOperation), &state);
    g_signal_connect(t, "operation-done", G_CALLBACK(onOperationDone), &state);
    g_signal_connect(t, "operation-error", G_CALLBACK(onOperationError), &state);
    g_signal_connect(t, "add-new-remote", G_CALLBACK(refuseNewRemote), &state);
    g_signal_connect(t, "choose-remote-for-ref", G_CALLBACK(chooseRemote), &state);

    const gboolean ok = flatpak_transaction_run(t, cancellable, &error);
    if (plan && error && g_error_matches(error, FLATPAK_ERROR, FLATPAK_ERROR_ABORTED))
        return 0;
    if (state.failed)
        return fail(state.firstErrorCode, state.firstError);
    if (!ok)
        return fail(errorCode(error), error->message);
    if (plan)       // nada a fazer (já está atualizado)
        Json().str("event", "plan").raw("items", "[]").num("download", 0).num("installed", 0).print();
    else
        Json().str("event", "done").print();
    return 0;
}
