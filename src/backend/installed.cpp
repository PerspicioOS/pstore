// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "categories.h"
#include "commands.h"
#include "json.h"

#include <flatpak.h>
#include <gio/gdesktopappinfo.h>

#include <map>
#include <sstream>

namespace {

// Executa um programa do sistema sem passar por shell e devolve a saída
std::string output(std::vector<const char *> args)
{
    args.push_back(nullptr);
    g_autofree char *out = nullptr;
    g_auto(GStrv) env = g_environ_setenv(g_get_environ(), "LC_ALL", "C.UTF-8", TRUE);
    g_spawn_sync(nullptr, const_cast<char **>(args.data()), env,
                 static_cast<GSpawnFlags>(G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL),
                 nullptr, nullptr, &out, nullptr, nullptr, nullptr);
    return text(out);
}

std::string debPackages()
{
    JsonList list;
    std::istringstream lines(output({"dpkg-query", "-W", "-f", "${db:Status-Abbrev}\\t${binary:Package}\\t${Version}\\t${Maintainer}\\n"}));
    for (std::string line; std::getline(lines, line);) {
        g_auto(GStrv) f = g_strsplit(line.c_str(), "\t", 4);
        if (g_strv_length(f) != 4 || f[0][0] == '\0' || f[0][1] != 'i')
            continue;
        std::string name = f[1];
        name.resize(std::min(name.size(), name.find(':')));      // "libx:amd64" -> "libx"
        JsonList row;
        row.add(Json::quote(name));
        row.add(Json::quote(f[2]));
        row.add(Json::quote(f[3]));
        list.add(row.text());
    }
    return list.text();
}

std::string flatpaks()
{
    JsonList list;
    auto read = [&](FlatpakInstallation *installation, const char *scope) {
        g_autoptr(GPtrArray) refs = flatpak_installation_list_installed_refs_by_kind(installation, FLATPAK_REF_KIND_APP, nullptr, nullptr);
        for (guint i = 0; refs && i < refs->len; ++i) {
            auto *ref = FLATPAK_INSTALLED_REF(g_ptr_array_index(refs, i));
            g_autofree char *full = flatpak_ref_format_ref(FLATPAK_REF(ref));
            const std::string dir = text(flatpak_installed_ref_get_deploy_dir(ref));
            const std::string id = flatpak_ref_get_name(FLATPAK_REF(ref));
            const std::string icon = dir + "/files/share/app-info/icons/flatpak/128x128/" + id + ".png";
            list.add(Json().str("ref", full).str("scope", scope)
                         .str("version", flatpak_installed_ref_get_appdata_version(ref))
                         .str("origin", flatpak_installed_ref_get_origin(ref))
                         .str("name", flatpak_installed_ref_get_appdata_name(ref))
                         .str("summary", flatpak_installed_ref_get_appdata_summary(ref))
                         .str("license", flatpak_installed_ref_get_appdata_license(ref))
                         .str("icon", g_file_test(icon.c_str(), G_FILE_TEST_EXISTS) ? icon : "theme:" + id)
                         .num("size", static_cast<int64_t>(flatpak_installed_ref_get_installed_size(ref)))
                         .text());
        }
    };
    g_autoptr(GPtrArray) system = flatpak_get_system_installations(nullptr, nullptr);
    for (guint i = 0; system && i < system->len; ++i)
        read(FLATPAK_INSTALLATION(g_ptr_array_index(system, i)), "system");
    g_autoptr(FlatpakInstallation) user = flatpak_installation_new_user(nullptr, nullptr);
    if (user)
        read(user, "user");
    return list.text();
}

// Programas do menu e o pacote de cada um: mostra também o que foi instalado fora do catálogo
// (um .deb baixado, os aplicativos do Perspicio OS)
std::string desktopEntries()
{
    const std::string dir = "/usr/share/applications";
    std::map<std::string, std::string> owner;
    std::istringstream lines(output({"dpkg-query", "-S", "/usr/share/applications/*.desktop"}));
    for (std::string line; std::getline(lines, line);) {
        const size_t sep = line.find(": /");
        if (sep == std::string::npos || line.rfind("diversion", 0) == 0)
            continue;
        std::string package = line.substr(0, std::min(sep, line.find_first_of(",:")));
        owner[line.substr(sep + 2)] = package;
    }

    JsonList list;
    for (const auto &[path, package] : owner) {
        g_autoptr(GDesktopAppInfo) info = g_desktop_app_info_new_from_filename(path.c_str());
        if (!info || g_desktop_app_info_get_nodisplay(info) || g_desktop_app_info_get_is_hidden(info)
            || g_desktop_app_info_get_boolean(info, "Terminal"))
            continue;
        const std::string onlyShowIn = [&] {
            g_autofree char *v = g_desktop_app_info_get_string(info, "OnlyShowIn");
            return text(v);
        }();
        if (!onlyShowIn.empty() && onlyShowIn.find("KDE") == std::string::npos)
            continue;
        g_autofree char *icon = g_desktop_app_info_get_string(info, "Icon");
        unsigned categories = 0;
        g_auto(GStrv) cats = g_strsplit(text(g_desktop_app_info_get_categories(info)).c_str(), ";", -1);
        for (char **c = cats; c && *c; ++c)
            categories |= categoryBit(*c);
        g_autofree char *base = g_path_get_basename(path.c_str());
        const std::string iconName = text(icon);
        list.add(Json().str("package", package).str("desktop", base)
                     .str("name", g_app_info_get_name(G_APP_INFO(info)))
                     .str("summary", g_app_info_get_description(G_APP_INFO(info)))
                     .str("icon", iconName.empty() || iconName[0] == '/' ? iconName : "theme:" + iconName)
                     .num("categories", categories).text());
    }
    return list.text();
}

}   // namespace

int runInstalled()
{
    Json().str("event", "installed").raw("deb", debPackages()).raw("flatpak", flatpaks())
          .raw("desktop", desktopEntries()).print();
    return 0;
}

int runLaunch(const std::string &desktop)
{
    // "flatpak:ID" abre pelo próprio Flatpak, mesmo que a sessão não conheça as pastas dele
    if (desktop.rfind("flatpak:", 0) == 0) {
        const std::string id = desktop.substr(8);
        const char *args[] = {"flatpak", "run", id.c_str(), nullptr};
        g_autoptr(GError) error = nullptr;
        if (id.empty() || id[0] == '-')
            return fail("not-found", desktop);
        if (!g_spawn_async(nullptr, const_cast<char **>(args), nullptr,
                           static_cast<GSpawnFlags>(G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL),
                           nullptr, nullptr, nullptr, &error))
            return fail("launch", error->message);
        Json().str("event", "launched").print();
        return 0;
    }
    // Caminho completo ou só o nome ("vlc.desktop"), procurado nas pastas padrão do sistema
    g_autoptr(GDesktopAppInfo) info = desktop.rfind('/', 0) == 0
        ? g_desktop_app_info_new_from_filename(desktop.c_str())
        : g_desktop_app_info_new(desktop.c_str());
    if (!info)
        return fail("not-found", desktop);
    g_autoptr(GError) error = nullptr;
    if (!g_app_info_launch(G_APP_INFO(info), nullptr, nullptr, &error))
        return fail("launch", error->message);
    Json().str("event", "launched").print();
    return 0;
}
