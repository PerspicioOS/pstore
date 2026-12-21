// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "grouping.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <numeric>
#include <set>
#include <unordered_map>

namespace {

// Pacote Debian -> identificador oficial no Flathub. Só entram pares conferidos: mesmo projeto,
// mesmo programa. Pacotes cujo identificador já coincide não precisam estar aqui.
const std::unordered_map<std::string, std::string> &equivalences()
{
    static const std::unordered_map<std::string, std::string> table = {
        {"blender", "org.blender.Blender"},
        {"calibre", "com.calibre_ebook.calibre"},
        {"chromium", "org.chromium.Chromium"},
        {"kdeconnect", "org.kde.kdeconnect"},
        {"scribus", "net.scribus.Scribus"},
        {"supertuxkart", "net.supertuxkart.SuperTuxKart"},
        {"thunderbird", "org.mozilla.Thunderbird"},
        {"transmission-gtk", "com.transmissionbt.Transmission"},
        {"virt-manager", "org.virt_manager.virt-manager"},
    };
    return table;
}

// Pacotes com mais de um programa: a equivalência vale só para o principal
const std::unordered_map<std::string, std::string> &mainComponent()
{
    static const std::unordered_map<std::string, std::string> table = {
        {"calibre", "calibre-gui"},
        {"kdeconnect", "org.kde.kdeconnect.app"},
    };
    return table;
}

std::string lower(std::string s)
{
    // Só ASCII: identificadores e endereços; acentos (UTF-8) passam intactos
    for (char &c : s)
        if (static_cast<unsigned char>(c) < 128)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

struct UnionFind
{
    explicit UnionFind(size_t n) : parent(n) { std::iota(parent.begin(), parent.end(), size_t(0)); }
    size_t find(size_t i)
    {
        while (parent[i] != i)
            i = parent[i] = parent[parent[i]];
        return i;
    }
    void join(size_t a, size_t b)
    {
        a = find(a);
        b = find(b);
        if (a != b)
            parent[std::max(a, b)] = std::min(a, b);
    }
    std::vector<size_t> parent;
};

}   // namespace

std::string normalizeId(std::string id)
{
    id = lower(std::move(id));
    const std::string suffix = ".desktop";
    if (id.size() > suffix.size() && id.compare(id.size() - suffix.size(), suffix.size(), suffix) == 0)
        id.resize(id.size() - suffix.size());
    return id;
}

std::string normalizeName(const std::string &name)
{
    std::string out;
    for (char c : lower(name)) {
        const auto u = static_cast<unsigned char>(c);
        if (u >= 128 || std::isalnum(u))
            out += c;
    }
    return out;
}

std::string normalizeHomepage(std::string url)
{
    url = lower(std::move(url));
    const size_t scheme = url.find("://");
    if (scheme != std::string::npos)
        url.erase(0, scheme + 3);
    if (url.compare(0, 4, "www.") == 0)
        url.erase(0, 4);
    const size_t extra = url.find_first_of("?#");
    if (extra != std::string::npos)
        url.resize(extra);
    while (!url.empty() && url.back() == '/')
        url.pop_back();
    return url;
}

std::vector<App> groupOffers(std::vector<Offer> offers)
{
    UnionFind sets(offers.size());

    // 1 e 2) Identificadores
    std::vector<std::string> ids(offers.size());
    std::unordered_map<std::string, size_t> byId;
    for (size_t i = 0; i < offers.size(); ++i) {
        const Offer &o = offers[i];
        ids[i] = normalizeId(o.appId);
        if (o.format == "deb") {
            const auto eq = equivalences().find(o.ref);
            if (eq != equivalences().end()) {
                const auto main = mainComponent().find(o.ref);
                if (main == mainComponent().end() || main->second == ids[i])
                    ids[i] = normalizeId(eq->second);
            }
        }
        const auto [it, inserted] = byId.emplace(ids[i], i);
        if (!inserted)
            sets.join(i, it->second);
    }
    for (size_t i = 0; i < offers.size(); ++i) {
        for (const std::string &p : offers[i].providedIds) {
            const auto it = byId.find(normalizeId(p));
            // Declarado por um formato e existente no outro: é o mesmo programa
            if (it != byId.end() && offers[it->second].format != offers[i].format)
                sets.join(i, it->second);
        }
    }

    // 3) Mesmo nome e mesma página oficial, só entre grupos que ainda têm um formato
    std::map<size_t, std::set<std::string>> formats;
    for (size_t i = 0; i < offers.size(); ++i)
        formats[sets.find(i)].insert(offers[i].format);
    std::map<std::string, std::map<std::string, std::set<size_t>>> evidence;   // chave -> formato -> grupos
    for (size_t i = 0; i < offers.size(); ++i) {
        const size_t root = sets.find(i);
        const std::string name = normalizeName(offers[i].name);
        const std::string home = normalizeHomepage(offers[i].homepage);
        if (formats[root].size() == 1 && !name.empty() && !home.empty())
            evidence[name + "\n" + home][offers[i].format].insert(root);
    }
    for (const auto &[key, perFormat] : evidence) {
        const auto deb = perFormat.find("deb");
        const auto flatpak = perFormat.find("flatpak");
        if (deb != perFormat.end() && flatpak != perFormat.end()
            && deb->second.size() == 1 && flatpak->second.size() == 1)
            sets.join(*deb->second.begin(), *flatpak->second.begin());
    }

    // Monta os grupos na ordem em que apareceram, sem repetir a mesma oferta
    std::vector<App> apps;
    std::unordered_map<size_t, size_t> position;
    std::set<std::string> usedKeys;
    for (size_t i = 0; i < offers.size(); ++i) {
        const size_t root = sets.find(i);
        auto it = position.find(root);
        if (it == position.end()) {
            it = position.emplace(root, apps.size()).first;
            apps.push_back({ids[i], {}});
        }
        App &app = apps[it->second];
        const Offer &o = offers[i];
        const bool repeated = std::any_of(app.offers.begin(), app.offers.end(), [&](const Offer &x) {
            return x.format == o.format && x.ref == o.ref
                && (o.format == "deb" || (x.origin == o.origin && x.scope == o.scope));
        });
        if (!repeated)
            app.offers.push_back(std::move(offers[i]));
    }
    // O mesmo identificador em mais de um pacote (um ambiente de trabalho inteiro que inclui o
    // programa, por exemplo): fica o pacote com o nome do próprio programa
    for (App &app : apps) {
        const size_t dot = app.key.rfind('.');
        const std::string last = dot == std::string::npos ? app.key : app.key.substr(dot + 1);
        const auto own = [&](const Offer &o) { return o.format == "deb" && o.ref == last; };
        if (std::any_of(app.offers.begin(), app.offers.end(), own))
            app.offers.erase(std::remove_if(app.offers.begin(), app.offers.end(), [&](const Offer &o) {
                return o.format == "deb" && !own(o);
            }), app.offers.end());
    }
    // DEB primeiro, depois Flatpak: a ordem das opções na interface é sempre a mesma
    for (App &app : apps)
        std::stable_sort(app.offers.begin(), app.offers.end(),
                         [](const Offer &a, const Offer &b) { return a.format < b.format; });
    return apps;
}
