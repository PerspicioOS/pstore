// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "offer.h"

#include <gio/gio.h>
#include <string>
#include <vector>

// Texto do GLib, que pode ser nulo
inline std::string text(const char *s) { return s ? s : ""; }

// Mostra um erro para o aplicativo ({"event":"error",…}) e devolve o código de saída
int fail(const std::string &code, const std::string &message);

// catalogsource.cpp
std::vector<Offer> readAptCatalog(const std::string &locale, std::string &fingerprint, bool parse);
std::vector<Offer> readFlatpakCatalog(const std::string &locale, std::string &fingerprint, bool parse);

// index.cpp
int runIndex(const std::string &database, const std::string &locale, bool force);

// installed.cpp
int runInstalled();
int runLaunch(const std::string &desktopFile);

// flatpakops.cpp
int runRemotes();
int runRefresh(GCancellable *cancellable);
int runUpdates(GCancellable *cancellable);
int runSize(const std::string &scope, const std::string &remote, const std::string &ref, GCancellable *cancellable);
int runEnableRemote(const std::string &scope, const std::string &name, bool enabled);
// Transação: plan = só calcula e descreve o que seria feito
int runTransaction(bool plan, const std::string &action, const std::string &scope,
                   const std::string &remote, const std::vector<std::string> &refs, GCancellable *cancellable);
