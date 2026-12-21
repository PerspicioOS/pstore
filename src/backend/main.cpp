// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// pstore-backend: programa auxiliar da PStore, sem interface e sem privilégios. Faz o trabalho
// pesado (AppStream, libflatpak) fora da janela: ela não trava e a memória volta ao sistema
// quando ele termina. Cada linha da saída é uma mensagem JSON.
#include "commands.h"
#include "json.h"

#include <glib-unix.h>
#include <unistd.h>

#include <clocale>
#include <csignal>
#include <cstring>
#include <thread>

int fail(const std::string &code, const std::string &message)
{
    Json().str("event", "error").str("code", code).str("message", message).print();
    return 1;
}

int main(int argc, char *argv[])
{
    std::setlocale(LC_ALL, "");
    if (::geteuid() == 0 && !g_getenv("PSTORE_ALLOW_ROOT"))
        return fail("root", "pstore-backend não deve rodar como administrador (root).");

    // SIGTERM (botão Cancelar) interrompe a operação de forma limpa. Uma thread própria espera o
    // sinal, porque a libflatpak trabalha de forma síncrona na principal.
    g_autoptr(GCancellable) cancellable = g_cancellable_new();
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &set, nullptr);
    std::thread([set, cancellable] {
        int sig = 0;
        sigwait(&set, &sig);
        g_cancellable_cancel(cancellable);
    }).detach();

    const std::vector<std::string> args(argv + 1, argv + argc);
    const std::string command = args.empty() ? "" : args[0];
    const size_t n = args.size();

    int code = 2;
    if (command == "index" && n >= 3)
        code = runIndex(args[1], args[2], n > 3 && args[3] == "--force");
    else if (command == "installed")
        code = runInstalled();
    else if (command == "launch" && n == 2)
        code = runLaunch(args[1]);
    else if (command == "remotes")
        code = runRemotes();
    else if (command == "refresh")
        code = runRefresh(cancellable);
    else if (command == "updates")
        code = runUpdates(cancellable);
    else if (command == "size" && n == 4)
        code = runSize(args[1], args[2], args[3], cancellable);
    else if (command == "enable-remote" && n == 4)
        code = runEnableRemote(args[1], args[2], args[3] == "1");
    else if ((command == "plan" || command == "run") && n >= 5)
        code = runTransaction(command == "plan", args[1], args[2], args[3], {args.begin() + 4, args.end()}, cancellable);
    else
        g_printerr("Programa auxiliar da PStore. Abra a loja com: pstore\n");
    std::fflush(stdout);
    ::_exit(code);      // não espera a thread do sinal
}
