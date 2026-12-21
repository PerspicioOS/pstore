// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// Lê os catálogos AppStream já baixados pelo sistema: DEP-11 do APT e appstream.xml.gz do
// Flatpak. Nada aqui usa a internet.
#include "categories.h"
#include "commands.h"

#include <appstream.h>
#include <flatpak.h>
#include <sys/stat.h>

#include <algorithm>
#include <cstring>

namespace {

void addFingerprint(std::string &fingerprint, const std::string &path)
{
    struct stat st = {};
    if (::stat(path.c_str(), &st) == 0)
        fingerprint += path + "|" + std::to_string(st.st_mtime) + "|" + std::to_string(st.st_size) + "\n";
}

// O texto do catálogo é conteúdo de terceiros: sobram só as marcas de texto simples, sem
// atributos. Imagens, links e qualquer outra marca saem.
std::string cleanMarkup(const char *markup)
{
    if (!markup)
        return {};
    std::string out;
    for (const char *p = markup; *p;) {
        if (*p != '<') {
            out += *p++;
            continue;
        }
        const char *end = std::strchr(p, '>');
        if (!end)
            break;
        std::string tag(p + 1, end);
        p = end + 1;
        const bool closing = !tag.empty() && tag[0] == '/';
        if (closing)
            tag.erase(0, 1);
        tag.resize(std::min(tag.size(), tag.find_first_of(" \t\n/")));
        if (tag == "em")
            tag = "i";
        if (tag == "code")
            tag = "b";
        if (tag == "p" || tag == "ul" || tag == "ol" || tag == "li" || tag == "b" || tag == "i")
            out += (closing ? "</" : "<") + tag + ">";
    }
    return out;
}

// Os catálogos reais misturam "pt-BR" e "pt_BR" no mesmo arquivo, e a AppStream só encontra uma
// das formas. Escolhe aqui: idioma exato (nas duas grafias), idioma geral e, por fim, o original.
std::string localized(AsComponent *c, const std::string &locale, const char *(*get)(AsComponent *))
{
    as_component_set_context_locale(c, "C");
    const std::string original = text(get(c));
    std::string dashed = locale, underscored = locale;
    std::replace(dashed.begin(), dashed.end(), '_', '-');
    std::replace(underscored.begin(), underscored.end(), '-', '_');
    for (const std::string &l : {dashed, underscored, locale.substr(0, locale.find_first_of("_-"))}) {
        as_component_set_context_locale(c, l.c_str());
        const std::string value = text(get(c));
        if (!value.empty() && value != original)
            return value;
    }
    return original;
}

std::string localized(GHashTable *table, const std::string &locale)
{
    std::string dashed = locale, underscored = locale;
    std::replace(dashed.begin(), dashed.end(), '_', '-');
    std::replace(underscored.begin(), underscored.end(), '-', '_');
    for (const std::string &l : {dashed, underscored, locale.substr(0, locale.find_first_of("_-")), std::string("C")})
        if (const auto *v = static_cast<const char *>(table ? g_hash_table_lookup(table, l.c_str()) : nullptr))
            return v;
    return {};
}

void readNames(AsComponent *c, const std::string &locale, Offer &o)
{
    o.name = localized(as_component_get_name_table(c), locale);
    // Todos os nomes traduzidos disponíveis servem para a pesquisa ("GIMP" e o nome por extenso)
    GHashTableIter it;
    gpointer value = nullptr;
    if (GHashTable *names = as_component_get_name_table(c)) {
        g_hash_table_iter_init(&it, names);
        while (g_hash_table_iter_next(&it, nullptr, &value))
            if (o.name != static_cast<char *>(value))
                o.altNames += text(static_cast<char *>(value)) + " ";
    }
}

void readScreenshots(AsComponent *c, Offer &o)
{
    GPtrArray *shots = as_component_get_screenshots_all(c);
    for (guint i = 0; shots && i < shots->len && o.screenshots.size() < 8; ++i) {
        auto *shot = AS_SCREENSHOT(g_ptr_array_index(shots, i));
        if (as_screenshot_get_media_kind(shot) != AS_SCREENSHOT_MEDIA_KIND_IMAGE)
            continue;
        // Tamanho médio: nítido na tela sem baixar o original
        AsImage *image = as_screenshot_get_image(shot, 752, 423, 1);
        if (!image) {
            GPtrArray *images = as_screenshot_get_images_all(shot);
            if (images && images->len > 0)
                image = AS_IMAGE(g_ptr_array_index(images, 0));
        }
        if (image && as_image_get_url(image))
            o.screenshots.push_back(as_image_get_url(image));
    }
}

void readCommon(AsComponent *c, const std::string &locale, Offer &o)
{
    o.appId = text(as_component_get_id(c));
    readNames(c, locale, o);
    o.summary = localized(as_component_get_summary_table(c), locale);
    o.description = cleanMarkup(localized(c, locale, as_component_get_description).c_str());
    o.license = text(as_component_get_project_license(c));
    if (o.license.rfind("LicenseRef-proprietary", 0) == 0)
        o.license = "Proprietária";
    o.homepage = text(as_component_get_url(c, AS_URL_KIND_HOMEPAGE));
    if (AsDeveloper *dev = as_component_get_developer(c))
        o.developer = text(as_developer_get_name(dev));

    GPtrArray *cats = as_component_get_categories(c);
    for (guint i = 0; cats && i < cats->len; ++i)
        o.categories |= categoryBit(static_cast<char *>(g_ptr_array_index(cats, i)));
    GPtrArray *keys = as_component_get_keywords(c);
    for (guint i = 0; keys && i < keys->len; ++i)
        o.keywords += text(static_cast<char *>(g_ptr_array_index(keys, i))) + " ";

    if (AsLaunchable *l = as_component_get_launchable(c, AS_LAUNCHABLE_KIND_DESKTOP_ID)) {
        GPtrArray *entries = as_launchable_get_entries(l);
        if (entries->len > 0)
            o.desktopId = static_cast<char *>(g_ptr_array_index(entries, 0));
    }
    if (o.desktopId.empty())
        o.desktopId = g_str_has_suffix(o.appId.c_str(), ".desktop") ? o.appId : o.appId + ".desktop";
    if (AsProvided *p = as_component_get_provided_for_kind(c, AS_PROVIDED_KIND_ID)) {
        GPtrArray *items = as_provided_get_items(p);
        for (guint i = 0; i < items->len; ++i)
            o.providedIds.push_back(static_cast<char *>(g_ptr_array_index(items, i)));
    }
    readScreenshots(c, o);
}

// Só programas com janela. Bibliotecas, complementos, codecs, fontes e temas ficam de fora.
bool isUserApp(AsComponent *c)
{
    const AsComponentKind kind = as_component_get_kind(c);
    return (kind == AS_COMPONENT_KIND_DESKTOP_APP || kind == AS_COMPONENT_KIND_WEB_APP)
        && as_component_get_name(c) != nullptr;
}

AsComponentBox *parseFile(const std::string &path, AsFormatKind format, const std::string &locale)
{
    g_autoptr(AsMetadata) metadata = as_metadata_new();
    g_autoptr(GFile) file = g_file_new_for_path(path.c_str());
    g_autoptr(GError) error = nullptr;
    as_metadata_set_format_style(metadata, AS_FORMAT_STYLE_CATALOG);
    // Só o idioma geral ("pt"): assim todas as variantes dele são lidas (veja localized())
    const std::string language = locale.substr(0, locale.find_first_of("_-"));
    as_metadata_set_locale(metadata, language.c_str());
    if (!as_metadata_parse_file(metadata, file, format, &error)) {
        g_printerr("pstore-backend: %s: %s\n", path.c_str(), error->message);
        return nullptr;
    }
    return AS_COMPONENT_BOX(g_object_ref(as_metadata_get_components(metadata)));
}

std::vector<std::string> listDir(const std::string &path)
{
    std::vector<std::string> names;
    g_autoptr(GDir) dir = g_dir_open(path.c_str(), 0, nullptr);
    while (const char *name = dir ? g_dir_read_name(dir) : nullptr)
        names.push_back(name);
    std::sort(names.begin(), names.end());
    return names;
}

}   // namespace

std::vector<Offer> readAptCatalog(const std::string &locale, std::string &fingerprint, bool parse)
{
    std::vector<Offer> offers;
    const char *env = g_getenv("PSTORE_SWCATALOG");      // testes
    const std::string root = env ? env : "/var/lib/swcatalog";

    for (const char *sub : {"/yaml", "/xml"}) {
        const std::string dir = root + sub;
        for (const std::string &name : listDir(dir)) {
            const std::string path = dir + "/" + name;
            const bool yaml = std::strcmp(sub, "/yaml") == 0;
            if (!g_str_has_suffix(name.c_str(), yaml ? ".yml.gz" : ".xml.gz") && !g_str_has_suffix(name.c_str(), yaml ? ".yml" : ".xml"))
                continue;
            addFingerprint(fingerprint, path);
            if (!parse)
                continue;
            g_autoptr(AsComponentBox) box = parseFile(path, yaml ? AS_FORMAT_KIND_YAML : AS_FORMAT_KIND_XML, locale);
            for (guint i = 0; box && i < as_component_box_len(box); ++i) {
                AsComponent *c = as_component_box_index(box, i);
                const char *package = as_component_get_pkgname(c);
                if (!isUserApp(c) || !package || !*package)
                    continue;
                Offer o;
                o.format = "deb";
                o.ref = package;
                o.origin = text(as_component_get_origin(c));
                readCommon(c, locale, o);

                int best = 0;
                GPtrArray *icons = as_component_get_icons(c);
                for (guint k = 0; k < icons->len; ++k) {
                    auto *icon = AS_ICON(g_ptr_array_index(icons, k));
                    if (as_icon_get_kind(icon) == AS_ICON_KIND_STOCK && best == 0)
                        o.icon = "theme:" + text(as_icon_get_name(icon));
                    if (as_icon_get_kind(icon) != AS_ICON_KIND_CACHED || as_icon_get_scale(icon) > 1)
                        continue;
                    const int size = static_cast<int>(as_icon_get_width(icon));
                    const std::string file = root + "/icons/" + o.origin + "/" + std::to_string(size) + "x"
                                           + std::to_string(size) + "/" + text(as_icon_get_name(icon));
                    if (size > best && size <= 128 && g_file_test(file.c_str(), G_FILE_TEST_EXISTS)) {
                        best = size;
                        o.icon = file;
                    }
                }
                offers.push_back(std::move(o));
            }
        }
    }
    return offers;
}

std::vector<Offer> readFlatpakCatalog(const std::string &locale, std::string &fingerprint, bool parse)
{
    std::vector<Offer> offers;
    const std::string arch = flatpak_get_default_arch();

    std::vector<std::pair<std::string, FlatpakInstallation *>> installations;
    g_autoptr(GPtrArray) system = flatpak_get_system_installations(nullptr, nullptr);
    for (guint i = 0; system && i < system->len; ++i)
        installations.emplace_back("system", FLATPAK_INSTALLATION(g_ptr_array_index(system, i)));
    g_autoptr(FlatpakInstallation) user = flatpak_installation_new_user(nullptr, nullptr);
    if (user)
        installations.emplace_back("user", user);

    for (const auto &[scope, installation] : installations) {
        g_autoptr(GPtrArray) remotes = flatpak_installation_list_remotes(installation, nullptr, nullptr);
        for (guint r = 0; remotes && r < remotes->len; ++r) {
            auto *remote = FLATPAK_REMOTE(g_ptr_array_index(remotes, r));
            if (flatpak_remote_get_disabled(remote) || flatpak_remote_get_noenumerate(remote))
                continue;
            const std::string remoteName = flatpak_remote_get_name(remote);
            g_autoptr(GFile) dirFile = flatpak_remote_get_appstream_dir(remote, arch.c_str());
            if (!dirFile)
                continue;
            g_autofree char *dir = g_file_get_path(dirFile);
            std::string path = std::string(dir) + "/appstream.xml.gz";
            if (!g_file_test(path.c_str(), G_FILE_TEST_EXISTS))
                path = std::string(dir) + "/appstream.xml";
            // "active" é um link que muda a cada atualização: o destino entra na impressão digital
            g_autofree char *real = realpath(dir, nullptr);
            fingerprint += scope + "|" + remoteName + "|" + text(real) + "\n";
            addFingerprint(fingerprint, path);
            if (!parse || !g_file_test(path.c_str(), G_FILE_TEST_EXISTS))
                continue;

            g_autoptr(AsComponentBox) box = parseFile(path, AS_FORMAT_KIND_XML, locale);
            for (guint i = 0; box && i < as_component_box_len(box); ++i) {
                AsComponent *c = as_component_box_index(box, i);
                AsBundle *bundle = as_component_get_bundle(c, AS_BUNDLE_KIND_FLATPAK);
                const std::string ref = bundle ? text(as_bundle_get_id(bundle)) : "";
                if (!isUserApp(c) || ref.rfind("app/", 0) != 0)
                    continue;
                Offer o;
                o.format = "flatpak";
                o.ref = ref;
                o.origin = remoteName;
                o.scope = scope;
                readCommon(c, locale, o);
                if (AsReleaseList *releases = as_component_get_releases_plain(c))
                    if (as_release_list_len(releases) > 0)
                        o.version = text(as_release_get_version(as_release_list_index(releases, 0)));
                const std::string id = ref.substr(4, ref.find('/', 4) - 4);
                for (const char *size : {"128x128", "64x64"}) {
                    const std::string file = std::string(dir) + "/icons/" + size + "/" + id + ".png";
                    if (g_file_test(file.c_str(), G_FILE_TEST_EXISTS)) {
                        o.icon = file;
                        break;
                    }
                }
                offers.push_back(std::move(o));
            }
        }
    }
    return offers;
}
