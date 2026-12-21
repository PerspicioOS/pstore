// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <string>
#include <vector>

// Uma forma concreta de instalar um aplicativo: um pacote DEB ou uma referência Flatpak.
struct Offer
{
    std::string format;        // "deb" ou "flatpak"
    std::string ref;           // nome do pacote ou "app/ID/arquitetura/ramo"
    std::string appId;         // identificador AppStream
    std::string origin;        // repositório ou remoto
    std::string scope;         // "system" ou "user" (Flatpak)
    std::string name;
    std::string altNames;      // outros nomes, só para a pesquisa
    std::string summary;
    std::string description;   // só <p>, <ul>, <ol>, <li>, <b>, <i>
    std::string version;       // vazio quando a fonte não informa
    std::string license;
    std::string homepage;
    std::string developer;
    std::string desktopId;
    std::string icon;          // caminho de arquivo ou "theme:nome"
    std::string keywords;
    std::vector<std::string> screenshots;
    std::vector<std::string> providedIds;
    unsigned categories = 0;   // máscara; veja categories.h
};

struct App
{
    std::string key;
    std::vector<Offer> offers;
};
