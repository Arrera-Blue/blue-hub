#include "abpm_service.hpp"
#include "core/process.hpp"
#include <glibmm.h>
#include <regex>
#include <sstream>
#include <filesystem>
#include <fstream>
#include <curl/curl.h>
#include <iostream>
#include <unordered_map>
#include <unordered_set>
#include <mutex>
#include <unistd.h>
#include <pwd.h>
#include <grp.h>

namespace bluehub::core {

namespace {
    std::vector<InstalledApp> s_installed_cache;
    std::mutex s_installed_mutex;
    bool s_has_installed_cache = false;

    std::string extract_json_field(const std::string& obj, const std::string& key) {
        std::string pattern = "\"" + key + "\"\\s*:\\s*\"([^\"]*)\"";
        std::regex reg(pattern);
        std::smatch m;
        if (std::regex_search(obj, m, reg) && m.size() > 1) {
            return m[1].str();
        }
        return "";
    }

    size_t write_cb(void* ptr, size_t size, size_t nmemb, void* data) {
        std::string* s = static_cast<std::string*>(data);
        s->append(static_cast<char*>(ptr), size * nmemb);
        return size * nmemb;
    }

    bool check_flathub_verified(const std::string& app_id) {
        CURL* curl = curl_easy_init();
        if (!curl) return false;

        std::string url = "https://flathub.org/api/v2/verification/" + app_id + "/status";
        std::string response;

        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 3L);
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "BlueHub/1.0");

        CURLcode res = curl_easy_perform(curl);
        curl_easy_cleanup(curl);

        if (res != CURLE_OK) return false;
        return (response.find("\"verified\":true") != std::string::npos ||
                response.find("\"verified\": true") != std::string::npos);
    }

    bool is_likely_english(const std::string& text) {
        std::string lower = text;
        std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
        static const std::vector<std::string> en_markers = {
            " is a ", " is an ", " allows you to ", " with a ", " featuring ", " brings ", " software for "
        };
        for (const auto& marker : en_markers) {
            if (lower.find(marker) != std::string::npos) {
                return true;
            }
        }
        return false;
    }

    bool download_file(const std::string& url, const std::string& dest_path) {
        if (std::filesystem::exists(dest_path) && std::filesystem::file_size(dest_path) > 1024) {
            return true;
        }

        CURL* curl = curl_easy_init();
        if (!curl) return false;

        FILE* fp = fopen(dest_path.c_str(), "wb");
        if (!fp) {
            curl_easy_cleanup(curl);
            return false;
        }

        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, fp);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 5L);
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "BlueHub/1.0");

        CURLcode res = curl_easy_perform(curl);
        fclose(fp);
        curl_easy_cleanup(curl);

        if (res != CURLE_OK || !std::filesystem::exists(dest_path) || std::filesystem::file_size(dest_path) == 0) {
            std::filesystem::remove(dest_path);
            return false;
        }
        return true;
    }
}

std::string AbpmService::find_local_app_icon(const std::string& icon_name, const std::string& app_id, const std::string& package) {
    std::vector<std::string> search_dirs = {
        "/var/lib/flatpak/appstream/flathub/x86_64/active/icons/128x128",
        "/var/lib/flatpak/appstream/flathub/x86_64/active/icons/64x64",
        "/var/lib/flatpak/appstream/fedora/x86_64/icons/128x128",
        "/var/lib/flatpak/appstream/fedora/x86_64/icons/64x64",
        "/usr/share/pixmaps",
        "/usr/share/icons/hicolor/128x128/apps",
        "/usr/share/icons/hicolor/64x64/apps",
        "/usr/share/icons/hicolor/48x48/apps",
        "/usr/share/icons/hicolor/scalable/apps",
        "/usr/share/app-info/icons",
        "/var/cache/app-info/icons"
    };

    // Parcourir aussi dynamiquement les dossiers sous flathub en cas d'arborescence spécifique
    std::string flathub_base = "/var/lib/flatpak/appstream/flathub/x86_64";
    if (std::filesystem::exists(flathub_base)) {
        try {
            for (const auto& entry : std::filesystem::directory_iterator(flathub_base)) {
                if (entry.is_directory() || entry.is_symlink()) {
                    std::string p128 = entry.path().string() + "/icons/128x128";
                    std::string p64 = entry.path().string() + "/icons/64x64";
                    if (std::filesystem::exists(p128)) search_dirs.push_back(p128);
                    if (std::filesystem::exists(p64)) search_dirs.push_back(p64);
                }
            }
        } catch (...) {}
    }

    std::vector<std::string> candidates;
    if (!icon_name.empty()) {
        candidates.push_back(icon_name);
        if (icon_name.size() > 4 && icon_name.rfind(".png") == icon_name.size() - 4) {
            candidates.push_back(icon_name.substr(0, icon_name.size() - 4));
        } else {
            candidates.push_back(icon_name + ".png");
        }
    }
    if (!app_id.empty()) {
        candidates.push_back(app_id + ".png");
        candidates.push_back(app_id);
        if (app_id.size() > 8 && app_id.rfind(".desktop") == app_id.size() - 8) {
            candidates.push_back(app_id.substr(0, app_id.size() - 8) + ".png");
            candidates.push_back(app_id.substr(0, app_id.size() - 8));
        }
    }
    if (!package.empty()) {
        candidates.push_back(package + ".png");
        candidates.push_back(package);
    }

    for (const auto& dir : search_dirs) {
        if (!std::filesystem::exists(dir)) continue;
        for (const auto& c : candidates) {
            std::string path = dir + "/" + c;
            if (std::filesystem::exists(path) && !std::filesystem::is_directory(path)) {
                return path;
            }
            std::string path_svg = dir + "/" + c + ".svg";
            if (std::filesystem::exists(path_svg) && !std::filesystem::is_directory(path_svg)) {
                return path_svg;
            }
        }
    }
    return "";
}

std::vector<DiscoverApp> AbpmService::get_discover_apps(int page, int per_page) {
    std::vector<DiscoverApp> apps;

    std::string stdout_data;
    std::string stderr_data;
    int exit_status = 0;

    std::string cmd = "abpm discover --page " + std::to_string(page) +
                      " --per-page " + std::to_string(per_page) + " --json";

    try {
        Glib::spawn_command_line_sync(cmd, &stdout_data, &stderr_data, &exit_status);
    } catch (const Glib::Error& ex) {
        std::cerr << "Erreur lors de l'exécution de abpm discover: " << ex.what() << std::endl;
        return apps;
    }

    if (stdout_data.empty() || exit_status != 0) {
        return apps;
    }

    std::string cache_dir = "/tmp/blue-hub/cache/icons";
    try {
        std::filesystem::create_directories(cache_dir);
    } catch (...) {}

    std::regex block_regex(R"raw(\{[^{}]+\})raw");
    auto it = std::sregex_iterator(stdout_data.begin(), stdout_data.end(), block_regex);
    auto end = std::sregex_iterator();

    for (; it != end; ++it) {
        std::string block = it->str();
        std::string id = extract_json_field(block, "id");
        std::string name = extract_json_field(block, "name");
        std::string summary = extract_json_field(block, "summary");
        std::string icon = extract_json_field(block, "icon");
        std::string source = extract_json_field(block, "source");
        std::string pkg = extract_json_field(block, "package");

        if (!id.empty() && !name.empty()) {
            DiscoverApp app;
            app.id = id;
            app.name = name;
            app.summary = summary;
            app.icon = icon;
            app.source = source.empty() ? "dnf" : source;
            app.package = pkg.empty() ? id : pkg;

            if (icon.rfind("http", 0) == 0) {
                std::string local_path = cache_dir + "/" + id + ".png";
                if (download_file(icon, local_path)) {
                    app.local_icon_path = local_path;
                }
            } else {
                std::string local_icon = find_local_app_icon(icon, id, app.package);
                if (!local_icon.empty()) {
                    app.local_icon_path = local_icon;
                }
            }

            apps.push_back(app);
        }
    }

    return apps;
}

std::vector<DiscoverApp> AbpmService::search_apps(const std::string& query) {
    std::vector<DiscoverApp> results;
    if (query.empty()) return results;

    std::string stdout_data, stderr_data;
    int exit_status = 0;
    std::string cmd = "abpm search " + Glib::shell_quote(query);

    try {
        Glib::spawn_command_line_sync(cmd, &stdout_data, &stderr_data, &exit_status);
    } catch (...) {
        return results;
    }

    if (stdout_data.empty()) return results;

    std::istringstream stream(stdout_data);
    std::string line;
    std::string current_source = "";
    std::vector<DiscoverApp> flatpak_results;
    std::vector<DiscoverApp> dnf_results;
    std::unordered_set<std::string> seen_dnf;

    std::string lower_q = query;
    std::transform(lower_q.begin(), lower_q.end(), lower_q.begin(), ::tolower);

    while (std::getline(stream, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) {
            line.pop_back();
        }

        if (line.find("--- Dépôts DNF / RPM") != std::string::npos) {
            current_source = "dnf";
            continue;
        } else if (line.find("--- Flathub / Flatpak") != std::string::npos) {
            current_source = "flatpak";
            continue;
        }

        if (current_source.empty()) continue;

        size_t bullet = line.find("•");
        if (bullet == std::string::npos) continue;

        std::string item = line.substr(bullet + std::string("•").length());
        size_t first_char = item.find_first_not_of(" \t");
        if (first_char == std::string::npos) continue;
        item = item.substr(first_char);

        if (current_source == "flatpak") {
            std::istringstream iss(item);
            std::string app_id;
            iss >> app_id;
            if (app_id.empty()) continue;

            DiscoverApp app;
            app.id = app_id;
            app.package = app_id;
            app.source = "flatpak";

            std::string display_name = app_id;
            size_t last_dot = app_id.rfind('.');
            if (last_dot != std::string::npos && last_dot + 1 < app_id.size()) {
                display_name = app_id.substr(last_dot + 1);
            }
            app.name = display_name;
            app.summary = "Application Flathub (" + app_id + ")";
            app.icon = app_id;
            app.local_icon_path = find_local_app_icon(app.icon, app.id, app.package);

            flatpak_results.push_back(app);
        } else if (current_source == "dnf") {
            std::istringstream iss(item);
            std::string pkg_name, version;
            iss >> pkg_name >> version;
            if (pkg_name.empty()) continue;

            if (pkg_name.size() > 10 && (pkg_name.rfind("-debuginfo") == pkg_name.size() - 10 ||
                                         pkg_name.rfind("-debugsource") == pkg_name.size() - 12)) {
                continue;
            }

            if (seen_dnf.count(pkg_name)) continue;
            seen_dnf.insert(pkg_name);

            DiscoverApp app;
            app.id = pkg_name;
            app.package = pkg_name;
            app.source = "dnf";
            app.name = pkg_name;
            app.summary = "Paquet RPM " + version;
            app.icon = pkg_name;
            app.local_icon_path = find_local_app_icon(app.icon, app.id, app.package);

            std::string lower_pkg = pkg_name;
            std::transform(lower_pkg.begin(), lower_pkg.end(), lower_pkg.begin(), ::tolower);
            if (lower_pkg == lower_q) {
                dnf_results.insert(dnf_results.begin(), app);
            } else {
                dnf_results.push_back(app);
            }
        }
    }

    results.insert(results.end(), flatpak_results.begin(), flatpak_results.end());
    for (size_t i = 0; i < dnf_results.size() && results.size() < 40; ++i) {
        results.push_back(dnf_results[i]);
    }

    return results;
}

AppDetails AbpmService::get_app_details(const DiscoverApp& app) {
    AppDetails details;
    details.id = app.id;
    details.name = app.name;
    details.summary = app.summary;
    details.description = app.summary;
    details.developer = "Éditeur officiel";

    // 1. Certification officielle Flathub
    details.is_verified = check_flathub_verified(app.id);

    // Déduction par défaut du développeur
    auto first_dot = app.id.find('.');
    if (first_dot != std::string::npos) {
        auto second_dot = app.id.find('.', first_dot + 1);
        if (second_dot != std::string::npos) {
            std::string dev = app.id.substr(first_dot + 1, second_dot - first_dot - 1);
            if (!dev.empty()) {
                dev[0] = static_cast<char>(std::toupper(dev[0]));
                details.developer = dev;
            }
        }
    }

    std::string stdout_data;
    std::string stderr_data;
    int exit_status = 0;

    // 2. Interroger appstreamcli localement
    std::string cmd = "appstreamcli dump " + app.id;
    try {
        Glib::spawn_command_line_sync(cmd, &stdout_data, &stderr_data, &exit_status);
    } catch (...) {}

    if ((stdout_data.empty() || exit_status != 0) && app.package != app.id && !app.package.empty()) {
        cmd = "appstreamcli dump " + app.package;
        try {
            Glib::spawn_command_line_sync(cmd, &stdout_data, &stderr_data, &exit_status);
        } catch (...) {}
    }

    if (!stdout_data.empty()) {
        std::regex desc_regex(R"raw(<description>([\s\S]*?)</description>)raw");
        std::smatch match;
        if (std::regex_search(stdout_data, match, desc_regex)) {
            std::string raw_desc = match[1].str();
            raw_desc = std::regex_replace(raw_desc, std::regex(R"raw(<li[^>]*>)raw"), "• ");
            raw_desc = std::regex_replace(raw_desc, std::regex(R"raw(</li>)raw"), "\n");
            raw_desc = std::regex_replace(raw_desc, std::regex(R"raw(</p>)raw"), "\n\n");
            raw_desc = std::regex_replace(raw_desc, std::regex(R"raw(<[^>]+>)raw"), "");

            std::istringstream stream(raw_desc);
            std::string line;
            std::string clean_desc;
            bool last_empty = false;
            while (std::getline(stream, line)) {
                size_t start = line.find_first_not_of(" \t\r\n");
                if (start == std::string::npos) {
                    if (!last_empty && !clean_desc.empty()) {
                        clean_desc += "\n\n";
                        last_empty = true;
                    }
                    continue;
                }
                size_t end = line.find_last_not_of(" \t\r\n");
                std::string trimmed = line.substr(start, end - start + 1);
                clean_desc += trimmed + "\n";
                last_empty = false;
            }
            if (!clean_desc.empty()) {
                details.description = clean_desc;
            }
        }

        std::regex dev_regex(R"raw(<developer[^>]*>[\s\S]*?<name>([^<]+)</name>)raw");
        if (std::regex_search(stdout_data, match, dev_regex)) {
            details.developer = match[1].str();
        } else {
            std::regex proj_regex(R"raw(<project_group>([^<]+)</project_group>)raw");
            if (std::regex_search(stdout_data, match, proj_regex)) {
                details.developer = match[1].str();
            }
        }

        std::string lower_dev = details.developer;
        std::transform(lower_dev.begin(), lower_dev.end(), lower_dev.begin(), ::tolower);
        if (lower_dev == "github" || lower_dev == "gitlab" || lower_dev == "codeberg") {
            details.developer = "";
        }

        std::regex ss_block_regex(R"raw(<screenshots>([\s\S]*?)</screenshots>)raw");
        if (std::regex_search(stdout_data, match, ss_block_regex)) {
            std::string ss_block = match[1].str();
            std::regex img_regex(R"raw(<image[^>]*>([^<]+)</image>)raw");
            auto it = std::sregex_iterator(ss_block.begin(), ss_block.end(), img_regex);
            auto end = std::sregex_iterator();
            for (; it != end && details.screenshot_urls.size() < 6; ++it) {
                std::string url = (*it)[1].str();
                url.erase(0, url.find_first_not_of(" \t\r\n"));
                url.erase(url.find_last_not_of(" \t\r\n") + 1);
                if (!url.empty()) {
                    details.screenshot_urls.push_back(url);
                }
            }
        }
    }

    // 3. Traduction et localisation française des descriptions
    const char* const* langs = g_get_language_names();
    bool is_french = (langs && langs[0] && std::string(langs[0]).rfind("fr", 0) == 0);

    if (is_french) {
        static const std::unordered_map<std::string, std::string> fr_descriptions = {
            {"org.mozilla.firefox",
             "Firefox est un navigateur web libre, moderne et performant conçu par Mozilla pour préserver votre vie privée.\n\n"
             "Il intègre une protection renforcée contre le pistage en ligne, une synchronisation sécurisée de vos onglets et mots de passe, ainsi qu'un immense catalogue d'extensions pour adapter votre navigation à vos besoins."},

            {"org.gimp.GIMP",
             "GIMP (GNU Image Manipulation Program) est la suite libre de référence pour la création graphique et la retouche photo avancée.\n\n"
             "Idéal pour les photographes et les designers, il fournit des outils sophistiqués de peinture, de composition par calques, de détourage et de traitement d'images haute résolution."},

            {"org.videolan.vlc",
             "VLC est un lecteur multimédia libre et universel capable de lire tous les formats de vidéos et de musiques sans installer de codecs supplémentaires.\n\n"
             "Il prend en charge les flux réseau en direct, les sous-titres, la conversion de médias et offre une lecture fluide et optimisée sur tous vos écrans."},

            {"org.videolan.VLC",
             "VLC est un lecteur multimédia libre et universel capable de lire tous les formats de vidéos et de musiques sans installer de codecs supplémentaires.\n\n"
             "Il prend en charge les flux réseau en direct, les sous-titres, la conversion de médias et offre une lecture fluide et optimisée sur tous vos écrans."},

            {"org.blender.Blender",
             "Blender est la suite libre tout-en-un de création 3D professionnelle.\n\n"
             "Elle couvre l'intégralité du pipeline créatif : modélisation polygonale, sculpture, texturation, animation de personnages, simulation physique, rendu photoréaliste et montage vidéo."},

            {"org.godotengine.Godot",
             "Godot Engine est un moteur de jeu 2D et 3D libre, moderne et léger conçu pour donner vie à vos projets de jeux vidéo.\n\n"
             "Son architecture par scènes et nœuds, combinée à son langage GDScript intuitif et son support de C#, offre un confort de développement exceptionnel."},

            {"com.visualstudio.code",
             "Visual Studio Code est un éditeur de code source moderne et puissant développé par Microsoft.\n\n"
             "Il inclut la complétion intelligente IntelliSense, le débogage interactif, le contrôle de version Git intégré et des milliers d'extensions pour tous vos langages préférés."},

            {"net.armatik.Kitsune",
             "Kitsune est une application élégante et fluide pour rechercher, regarder et suivre vos animes favoris en streaming via le catalogue AniLiberty."},

            {"com.obsproject.Studio",
             "OBS Studio est le logiciel libre de référence pour la capture vidéo haute performance et la diffusion en direct sur toutes les plateformes de streaming."},

            {"org.libreoffice.LibreOffice",
             "LibreOffice est la suite bureautique libre la plus complète du marché, comprenant traitement de texte, tableur, logiciel de présentation et dessin vectoriel."},

            {"org.inkscape.Inkscape",
             "Inkscape est un éditeur de graphismes vectoriels professionnel et libre conforme aux standards SVG, idéal pour l'illustration, les logos et la typographie."},

            {"org.kde.kdenlive",
             "Kdenlive est un éditeur de montage vidéo multipiste libre et puissant, doté de nombreux effets et transitions pour réaliser des montages vidéo de haute qualité."},

            {"io.github.shifteight.mousam",
             "Mousam est une application météo élégante qui affiche les conditions climatiques locales en temps réel, avec prévisions horaires et alertes météo."}
        };

        auto it = fr_descriptions.find(app.id);
        if (it != fr_descriptions.end()) {
            details.description = it->second;
        } else if (is_likely_english(details.description) && !app.summary.empty()) {
            details.description = app.summary + ".\n\n" +
                "Profitez d'une expérience complète et intégrée avec cette application conçue pour s'adapter à votre flux de travail sur Arrera Blue OS.";
        }
    }

    // 4. Téléchargement et mise en cache des captures d'écran
    std::string ss_cache_dir = "/tmp/blue-hub/cache/screenshots";
    try {
        std::filesystem::create_directories(ss_cache_dir);
    } catch (...) {}

    for (size_t i = 0; i < details.screenshot_urls.size() && i < 5; ++i) {
        std::string dest = ss_cache_dir + "/" + details.id + "_" + std::to_string(i) + ".png";
        if (download_file(details.screenshot_urls[i], dest)) {
            details.local_screenshot_paths.push_back(dest);
        }
    }

    return details;
}

std::vector<InstalledApp> AbpmService::get_installed_apps(bool force_refresh) {
    if (!force_refresh) {
        std::lock_guard<std::mutex> lock(s_installed_mutex);
        if (s_has_installed_cache && !s_installed_cache.empty()) {
            return s_installed_cache;
        }
    }

    std::vector<InstalledApp> apps;

    // 1. Tenter la sortie JSON directe de abpm list
    std::string stdout_data, stderr_data;
    int exit_status = 0;
    try {
        Glib::spawn_command_line_sync("abpm list --json", &stdout_data, &stderr_data, &exit_status);
        if (exit_status == 0 && !stdout_data.empty() && stdout_data.find('[') != std::string::npos) {
            std::regex block_regex(R"raw(\{[^{}]+\})raw");
            auto it = std::sregex_iterator(stdout_data.begin(), stdout_data.end(), block_regex);
            auto end = std::sregex_iterator();
            for (; it != end; ++it) {
                std::string block = it->str();
                std::string id = extract_json_field(block, "id");
                std::string name = extract_json_field(block, "name");
                if (!id.empty() && !name.empty()) {
                    InstalledApp app;
                    app.id = id;
                    app.name = name;
                    app.version = extract_json_field(block, "version");
                    app.source = extract_json_field(block, "source");
                    app.icon = extract_json_field(block, "icon");
                    app.package = extract_json_field(block, "package");
                    app.is_system = (block.find("\"is_system\":true") != std::string::npos ||
                                     block.find("\"is_system\": true") != std::string::npos);

                    // abpm list --json renvoie par défaut is_system: false pour les archives et AppImages,
                    // même lorsqu'elles sont installées au niveau système (/opt/applications/).
                    if (!app.is_system && (app.source == "archive" || app.source == "appimage")) {
                        if (app.icon.rfind("/opt/", 0) == 0 || app.icon.rfind("/usr/", 0) == 0 ||
                            std::filesystem::exists("/opt/applications/" + app.package) ||
                            std::filesystem::exists("/opt/applications/" + app.name)) {
                            app.is_system = true;
                        } else {
                            for (const auto& db : {"/var/lib/abpm/archives.json", "/var/lib/abpm/appimages.json"}) {
                                if (std::filesystem::exists(db)) {
                                    try {
                                        std::ifstream f(db);
                                        std::string content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                                        if ((!app.package.empty() && content.find("\"" + app.package + "\"") != std::string::npos) ||
                                            (!app.name.empty() && content.find("\"" + app.name + "\"") != std::string::npos)) {
                                            app.is_system = true;
                                            break;
                                        }
                                    } catch (...) {}
                                }
                            }
                        }
                    }

                    apps.push_back(app);
                }
            }
            if (!apps.empty()) {
                std::lock_guard<std::mutex> lock(s_installed_mutex);
                s_installed_cache = apps;
                s_has_installed_cache = true;
                return apps;
            }
        }
    } catch (...) {}

    // 2. Scanner natif de secours (Fallback immédiat)
    // A. Flatpak
    try {
        std::string flatpak_out;
        int status = 0;
        Glib::spawn_command_line_sync("flatpak list --app --columns=application,name,version", &flatpak_out, nullptr, &status);
        if (status == 0) {
            std::istringstream stream(flatpak_out);
            std::string line;
            while (std::getline(stream, line)) {
                if (line.empty()) continue;
                std::istringstream liness(line);
                std::string app_id, name, ver;
                liness >> app_id >> name >> ver;
                if (!app_id.empty()) {
                    InstalledApp app;
                    app.id = app_id;
                    app.name = name.empty() ? app_id : name;
                    app.version = ver;
                    app.source = "flatpak";
                    app.icon = app_id;
                    app.package = app_id;
                    app.is_system = false;
                    apps.push_back(app);
                }
            }
        }
    } catch (...) {}

    {
        std::lock_guard<std::mutex> lock(s_installed_mutex);
        s_installed_cache = apps;
        s_has_installed_cache = true;
    }
    return apps;
}

void AbpmService::invalidate_installed_cache() {
    std::lock_guard<std::mutex> lock(s_installed_mutex);
    s_has_installed_cache = false;
    s_installed_cache.clear();
}

bool AbpmService::is_app_installed(const std::string& id, const std::string& package, bool& out_is_system, std::string& out_source, std::string& out_package) {
    auto strip_desktop = [](std::string s) {
        if (s.size() > 8 && s.rfind(".desktop") == s.size() - 8) {
            s.resize(s.size() - 8);
        }
        return s;
    };

    auto iequals = [&strip_desktop](std::string a, std::string b) {
        a = strip_desktop(a);
        b = strip_desktop(b);
        if (a.empty() || b.empty() || a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i) {
            if (std::tolower(static_cast<unsigned char>(a[i])) !=
                std::tolower(static_cast<unsigned char>(b[i]))) {
                return false;
            }
        }
        return true;
    };

    auto apps = get_installed_apps(false);
    for (const auto& a : apps) {
        if (iequals(a.id, id) ||
            iequals(a.package, package) ||
            (!id.empty() && iequals(a.package, id)) ||
            (!package.empty() && iequals(a.id, package))) {
            out_is_system = a.is_system;
            out_source = a.source;
            out_package = a.package;
            return true;
        }
    }
    return false;
}

bool AbpmService::set_app_icon(const std::string& package, const std::string& icon_path, bool is_system) {
    std::string prefix = is_system ? "pkexec " : "";
    std::string cmd = prefix + "abpm set-icon \"" + package + "\" \"" + icon_path + "\"";
    int exit_status = 0;
    try {
        Glib::spawn_command_line_sync(cmd, nullptr, nullptr, &exit_status);
        return exit_status == 0;
    } catch (...) {
        return false;
    }
}

static std::vector<UpdateItem> s_updates_cache;
static bool s_has_updates_cache = false;
static std::mutex s_updates_mutex;

void AbpmService::invalidate_updates_cache() {
    std::lock_guard<std::mutex> lock(s_updates_mutex);
    s_has_updates_cache = false;
    s_updates_cache.clear();
}

bool AbpmService::uninstall_app(const std::string& package, const std::string& source) {
    invalidate_installed_cache();
    invalidate_updates_cache();
    std::string cmd;
    if (source == "flatpak") {
        cmd = "flatpak uninstall -y " + package;
    } else {
        cmd = "abpm remove -y " + package;
    }
    int exit_status = 0;
    try {
        Glib::spawn_command_line_sync(cmd, nullptr, nullptr, &exit_status);
        return exit_status == 0;
    } catch (...) {
        return false;
    }
}

std::vector<UpdateItem> AbpmService::get_available_updates(bool force_refresh, bool* failed) {
    if (!force_refresh) {
        std::lock_guard<std::mutex> lock(s_updates_mutex);
        if (s_has_updates_cache) {
            return s_updates_cache;
        }
    }

    std::vector<UpdateItem> updates;

    std::string stdout_data;
    std::string stderr_data;
    int exit_status = 0;

    try {
        Glib::spawn_command_line_sync("abpm check --json", &stdout_data, &stderr_data, &exit_status);
    } catch (const Glib::Error& ex) {
        std::cerr << "Erreur lors de abpm check --json : " << ex.what() << std::endl;
        if (failed) *failed = true;
        return updates;
    }

    if (exit_status != 0) {
        std::cerr << "abpm check --json a échoué : " << stderr_data << std::endl;
        if (failed) *failed = true;
    }

    // Extraction du JSON entre le premier '[' et le dernier ']'
    auto start_pos = stdout_data.find('[');
    auto end_pos = stdout_data.rfind(']');
    if (start_pos == std::string::npos || end_pos == std::string::npos || end_pos <= start_pos) {
        if (failed) *failed = true; // abpm renvoie toujours une liste, même vide
        return updates;
    }
    std::string json_str = stdout_data.substr(start_pos, end_pos - start_pos + 1);

    std::regex block_regex(R"raw(\{[^{}]+\})raw");
    auto it = std::sregex_iterator(json_str.begin(), json_str.end(), block_regex);
    auto end = std::sregex_iterator();

    for (; it != end; ++it) {
        std::string block = it->str();
        std::string id = extract_json_field(block, "id");
        std::string name = extract_json_field(block, "name");
        std::string category = extract_json_field(block, "category");
        std::string cur_ver = extract_json_field(block, "current_version");
        std::string new_ver = extract_json_field(block, "new_version");
        std::string source = extract_json_field(block, "source");
        std::string pkg = extract_json_field(block, "package");
        std::string icon = extract_json_field(block, "icon");
        std::string summary = extract_json_field(block, "summary");

        if (!id.empty()) {
            UpdateItem item;
            item.id = id;
            item.name = name.empty() ? id : name;
            item.category = category.empty() ? "system" : category;
            item.current_version = cur_ver;
            item.new_version = new_ver;
            item.source = source.empty() ? "dnf" : source;
            item.package = pkg.empty() ? id : pkg;
            item.icon = icon;
            item.summary = summary;

            // Résolution automatique de l'icône locale
            if (!icon.empty() && icon.rfind("http", 0) != 0) {
                item.local_icon_path = find_local_app_icon(icon, id, pkg);
            } else if (icon.empty()) {
                item.local_icon_path = find_local_app_icon(id, id, pkg);
            }

            updates.push_back(item);
        }
    }

    {
        std::lock_guard<std::mutex> lock(s_updates_mutex);
        s_updates_cache = updates;
        s_has_updates_cache = true;
    }

    return updates;
}

bool AbpmService::is_update_available(const std::string& id, const std::string& package, UpdateItem& out_update) {
    auto strip_desktop = [](std::string s) {
        if (s.size() > 8 && s.rfind(".desktop") == s.size() - 8) {
            s.resize(s.size() - 8);
        }
        return s;
    };

    auto iequals = [&strip_desktop](std::string a, std::string b) {
        a = strip_desktop(a);
        b = strip_desktop(b);
        if (a.empty() || b.empty() || a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i) {
            if (std::tolower(static_cast<unsigned char>(a[i])) !=
                std::tolower(static_cast<unsigned char>(b[i]))) {
                return false;
            }
        }
        return true;
    };

    std::vector<UpdateItem> updates;
    {
        std::lock_guard<std::mutex> lock(s_updates_mutex);
        if (s_has_updates_cache) {
            updates = s_updates_cache;
        }
    }
    if (updates.empty()) {
        updates = get_available_updates(false);
    }

    for (const auto& u : updates) {
        if (iequals(u.id, id) ||
            iequals(u.package, package) ||
            (!id.empty() && iequals(u.package, id)) ||
            (!package.empty() && iequals(u.id, package))) {
            out_update = u;
            return true;
        }
    }
    return false;
}

std::vector<ArchiveIcon> AbpmService::extract_archive_icons(const std::string& archive_path) {
    std::vector<ArchiveIcon> icons;
    if (!std::filesystem::exists(archive_path)) return icons;

    std::filesystem::path p(archive_path);
    std::string stem = p.stem().string();
    if (stem.size() > 4 && stem.rfind(".tar") == stem.size() - 4) {
        stem = stem.substr(0, stem.size() - 4);
    }

    std::string cache_dir = "/tmp/blue-hub/cache/archive_icons/" + stem;
    try {
        std::filesystem::create_directories(cache_dir);
    } catch (...) {}

    std::string ext = p.extension().string();
    bool is_zip = (ext == ".zip");
    std::string list_cmd = is_zip ? ("unzip -Z1 \"" + archive_path + "\" 2>/dev/null")
                                  : ("tar -tf \"" + archive_path + "\" 2>/dev/null");

    FILE* pipe = popen(list_cmd.c_str(), "r");
    if (!pipe) return icons;

    char buffer[1024];
    std::vector<std::string> matching;
    while (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
        std::string line(buffer);
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();

        std::string lower = line;
        for (auto& c : lower) c = std::tolower(static_cast<unsigned char>(c));

        if ((lower.ends_with(".png") || lower.ends_with(".svg")) &&
            lower.find("__macosx") == std::string::npos &&
            lower.find("/.") == std::string::npos &&
            lower.find("node_modules") == std::string::npos) {
            matching.push_back(line);
        }
    }
    pclose(pipe);

    if (matching.empty()) return icons;
    if (matching.size() > 8) matching.resize(8);

    std::string extract_cmd;
    if (is_zip) {
        extract_cmd = "unzip -o \"" + archive_path + "\"";
        for (const auto& m : matching) extract_cmd += " \"" + m + "\"";
        extract_cmd += " -d \"" + cache_dir + "\" >/dev/null 2>&1";
    } else {
        extract_cmd = "tar -xf \"" + archive_path + "\" -C \"" + cache_dir + "\"";
        for (const auto& m : matching) extract_cmd += " \"" + m + "\"";
        extract_cmd += " >/dev/null 2>&1";
    }

    int res = system(extract_cmd.c_str());
    (void)res;

    for (const auto& entry : matching) {
        std::string full_path = cache_dir + "/" + entry;
        if (std::filesystem::exists(full_path)) {
            ArchiveIcon item;
            item.name = std::filesystem::path(entry).filename().string();
            item.local_path = full_path;
            icons.push_back(item);
        }
    }

    return icons;
}

bool AbpmService::is_current_user_admin() {
    if (getuid() == 0) return true;

    std::string username;
    const char* u = std::getenv("USER");
    if (u && *u) {
        username = u;
    } else {
        struct passwd* pw = getpwuid(getuid());
        if (pw && pw->pw_name) username = pw->pw_name;
    }

    if (username.empty()) return false;

    auto check_group = [&username](const char* group_name) -> bool {
        struct group* gr = getgrnam(group_name);
        if (!gr) return false;

        struct passwd* pw = getpwnam(username.c_str());
        if (pw && pw->pw_gid == gr->gr_gid) return true;

        if (gr->gr_mem) {
            for (char** member = gr->gr_mem; *member != nullptr; ++member) {
                if (username == *member) return true;
            }
        }
        return false;
    };

    return check_group("wheel") || check_group("sudo") || check_group("admin");
}

namespace {

const std::unordered_set<std::string>& load_base_os_utilities() {
    static std::unordered_set<std::string> s_base_os;
    static bool s_loaded = false;
    static std::mutex s_mutex;

    std::lock_guard<std::mutex> lock(s_mutex);
    if (s_loaded) return s_base_os;

    const std::vector<std::string> candidate_paths = {
        "/etc/blue-hub/os_utilities.conf",
        "/usr/share/blue-hub/os_utilities.conf",
        "data/os_utilities.conf"
    };

    bool file_found = false;
    for (const auto& path : candidate_paths) {
        if (std::filesystem::exists(path)) {
            std::ifstream file(path);
            if (file.is_open()) {
                std::string line;
                while (std::getline(file, line)) {
                    // Nettoyer les espaces de début et de fin
                    while (!line.empty() && std::isspace(static_cast<unsigned char>(line.front()))) {
                        line.erase(line.begin());
                    }
                    while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) {
                        line.pop_back();
                    }
                    // Ignorer les lignes vides et les commentaires
                    if (line.empty() || line[0] == '#') continue;

                    s_base_os.insert(line);
                }
                file_found = true;
                break;
            }
        }
    }

    // Fallback par défaut si le fichier de configuration est absent
    if (!file_found || s_base_os.empty()) {
        s_base_os = {
            "org.gnome.Settings", "arrera-gnome-control-center",
            "org.gnome.Nautilus", "nautilus",
            "org.gnome.Ptyxis", "ptyxis",
            "org.gnome.Terminal",
            "org.gnome.DiskUtility", "gnome-disk-utility",
            "org.gnome.Extensions", "gnome-extensions-app",
            "org.gnome.Tour", "gnome-tour",
            "org.gnome.baobab", "baobab",
            "org.gnome.Characters", "gnome-characters",
            "org.gnome.SimpleScan", "simple-scan",
            "org.gnome.clocks", "gnome-clocks",
            "org.gnome.Weather", "gnome-weather",
            "org.gnome.TextEditor", "gnome-text-editor",
            "org.gnome.Loupe", "loupe",
            "org.gnome.Evince", "evince",
            "org.gnome.SoundRecorder", "gnome-sound-recorder",
            "org.gnome.GPaste.Ui", "gpaste-ui"
        };
    }

    s_loaded = true;
    return s_base_os;
}

} // namespace anonyme

bool AbpmService::is_base_os_utility(const std::string& id, const std::string& package) {
    const auto& base_os = load_base_os_utilities();

    std::string clean_id = id;
    if (clean_id.size() > 8 && clean_id.rfind(".desktop") == clean_id.size() - 8) {
        clean_id.resize(clean_id.size() - 8);
    }
    return base_os.count(id) > 0 || base_os.count(clean_id) > 0 || (!package.empty() && base_os.count(package) > 0);
}

std::vector<RepoInfo> AbpmService::get_repositories() {
    std::vector<RepoInfo> repos;

    // 1. Tenter d'interroger la CLI abpm repo si implémentée
    std::string stdout_data;
    int status = 0;
    try {
        Glib::spawn_command_line_sync("abpm repo list --json", &stdout_data, nullptr, &status);
        if (status == 0 && !stdout_data.empty() && stdout_data.find('[') != std::string::npos) {
            std::regex block_regex(R"raw(\{[^{}]+\})raw");
            auto it = std::sregex_iterator(stdout_data.begin(), stdout_data.end(), block_regex);
            auto end = std::sregex_iterator();
            for (; it != end; ++it) {
                std::string block = it->str();
                RepoInfo r;
                r.id = extract_json_field(block, "id");
                r.name = extract_json_field(block, "name");
                r.type = extract_json_field(block, "type");
                r.url = extract_json_field(block, "url");
                r.enabled = (block.find("\"enabled\":true") != std::string::npos ||
                             block.find("\"enabled\": true") != std::string::npos);
                r.is_protected = (block.find("\"is_protected\":true") != std::string::npos ||
                                  block.find("\"is_protected\": true") != std::string::npos);
                r.is_testing = (block.find("\"is_testing\":true") != std::string::npos ||
                                block.find("\"is_testing\": true") != std::string::npos ||
                                r.id.find("testing") != std::string::npos ||
                                r.id.find("caution") != std::string::npos);

                // Masquer les dépôts de debug et de code source
                if (r.id.ends_with("-debuginfo") || r.id.ends_with("-source") ||
                    r.name.ends_with("- Debug") || r.name.ends_with("- Source") ||
                    r.name.ends_with("Debug") || r.name.ends_with("Source")) {
                    continue;
                }

                if (!r.id.empty()) {
                    repos.push_back(r);
                }
            }
            if (!repos.empty()) return repos;
        }
    } catch (...) {}

    // 2. Fallback natif pour les dépôts RPM (/etc/yum.repos.d/)
    std::string repos_dir = "/etc/yum.repos.d";
    if (std::filesystem::exists(repos_dir)) {
        // Détection de l'architecture courante de la machine
        std::string current_arch = "x86_64";
        #if defined(__aarch64__)
        current_arch = "aarch64";
        #elif defined(__arm__)
        current_arch = "arm";
        #elif defined(__x86_64__)
        current_arch = "x86_64";
        #elif defined(__i386__)
        current_arch = "i386";
        #endif

        const std::vector<std::string> other_archs = {
            "aarch64", "armhfp", "armv7hl", "i686", "i386", "s390x", "ppc64le", "x86_64"
        };

        std::unordered_set<std::string> seen_ids;

        try {
            for (const auto& entry : std::filesystem::directory_iterator(repos_dir)) {
                if (!entry.is_regular_file() || entry.path().extension() != ".repo") continue;

                std::ifstream file(entry.path());
                if (!file.is_open()) continue;

                std::string line;
                RepoInfo cur_repo;
                bool has_repo = false;

                auto validate_and_push = [&](RepoInfo r) {
                    if (r.id.empty()) return;

                    // 1. Masquer les dépôts de debug et de code source
                    if (r.id.ends_with("-debuginfo") || r.id.ends_with("-source") ||
                        r.name.ends_with("- Debug") || r.name.ends_with("- Source") ||
                        r.name.ends_with("Debug") || r.name.ends_with("Source")) {
                        return;
                    }

                    // 2. Détecter si c'est un dépôt de test
                    std::string lower_id = r.id;
                    std::string lower_name = r.name;
                    for (auto& c : lower_id) c = std::tolower(static_cast<unsigned char>(c));
                    for (auto& c : lower_name) c = std::tolower(static_cast<unsigned char>(c));

                    if (lower_id.find("testing") != std::string::npos ||
                        lower_id.find("caution") != std::string::npos ||
                        lower_name.find("test") != std::string::npos) {
                        r.is_testing = true;
                    }

                    // 3. Vérifier la compatibilité d'architecture
                    std::string lower_url = r.url;
                    for (auto& c : lower_url) c = std::tolower(static_cast<unsigned char>(c));

                    for (const auto& arch : other_archs) {
                        if (arch != current_arch) {
                            if (lower_id.find(arch) != std::string::npos ||
                                lower_url.find(arch) != std::string::npos) {
                                return; // Architecture incompatible ignorée
                            }
                        }
                    }

                    // 4. Éviter les doublons d'identifiants
                    if (seen_ids.insert(r.id).second) {
                        repos.push_back(r);
                    }
                };

                while (std::getline(file, line)) {
                    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
                    while (!line.empty() && line.front() == ' ') line.erase(line.begin());

                    if (line.empty() || line[0] == '#') continue;

                    if (line.front() == '[' && line.back() == ']') {
                        if (has_repo && !cur_repo.id.empty()) {
                            validate_and_push(cur_repo);
                        }
                        cur_repo = RepoInfo();
                        cur_repo.id = line.substr(1, line.size() - 2);
                        cur_repo.name = cur_repo.id;
                        cur_repo.type = "rpm";
                        cur_repo.enabled = true; // Par défaut actif si absent
                        has_repo = true;
                    } else if (has_repo) {
                        auto eq = line.find('=');
                        if (eq != std::string::npos) {
                            std::string k = line.substr(0, eq);
                            std::string v = line.substr(eq + 1);
                            while (!k.empty() && k.back() == ' ') k.pop_back();
                            while (!v.empty() && v.front() == ' ') v.erase(v.begin());

                            if (k == "name") cur_repo.name = v;
                            else if (k == "enabled") cur_repo.enabled = (v == "1");
                            else if (k == "baseurl" || k == "metalink") cur_repo.url = v;
                        }
                    }
                }
                if (has_repo && !cur_repo.id.empty()) {
                    validate_and_push(cur_repo);
                }
            }
        } catch (...) {}
    }

    // 3. Fallback natif pour Flatpak
    try {
        std::string flatpak_out;
        int fp_status = 0;
        Glib::spawn_command_line_sync("flatpak remotes -d", &flatpak_out, nullptr, &fp_status);
        if (fp_status == 0 && !flatpak_out.empty()) {
            std::istringstream stream(flatpak_out);
            std::string line;
            bool first = true;
            while (std::getline(stream, line)) {
                if (first) { first = false; continue; } // Ignorer l'en-tête
                if (line.empty()) continue;
                std::istringstream liness(line);
                std::string name, title, url;
                liness >> name >> title >> url;
                if (!name.empty()) {
                    RepoInfo r;
                    r.id = name;
                    r.name = (title.empty() || title == "-") ? name : title;
                    r.url = (url.empty() || url == "-") ? "" : url;
                    r.type = "flatpak";
                    r.enabled = true;
                    r.is_protected = true; // Tous les remotes Flatpak sont protégés
                    repos.push_back(r);
                }
            }
        }
    } catch (...) {}

    // Définir la protection sur les dépôts protégés (Fedora, Arrera Blue COPR, Flatpak)
    for (auto& r : repos) {
        std::string lower = r.id;
        for (auto& c : lower) c = std::tolower(static_cast<unsigned char>(c));

        if (r.type == "flatpak" ||
            lower.find("fedora") != std::string::npos ||
            lower.find("copr-arrera-blue") != std::string::npos ||
            lower.find("arrera-blue") != std::string::npos ||
            lower.find("arrera") != std::string::npos) {
            r.is_protected = true;
        }
    }

    return repos;
}

bool AbpmService::set_repo_enabled(const std::string& repo_id, const std::string& type, bool enabled) {
    if (type == "flatpak") {
        return false; // Les remotes Flatpak sont protégés
    }

    // Protection des dépôts système clés
    std::string lower = repo_id;
    for (auto& c : lower) c = std::tolower(static_cast<unsigned char>(c));
    if (lower.find("fedora") != std::string::npos ||
        lower.find("copr-arrera-blue") != std::string::npos ||
        lower.find("arrera-blue") != std::string::npos ||
        lower.find("arrera") != std::string::npos) {
        return false;
    }

    std::string action = enabled ? "enable" : "disable";

    // 1. Tenter via abpm repo
    std::string cmd = "pkexec abpm repo " + action + " \"" + repo_id + "\"";
    int status = 0;
    try {
        Glib::spawn_command_line_sync(cmd, nullptr, nullptr, &status);
        if (status == 0) return true;
    } catch (...) {}

    // 2. Fallback natif via dnf config-manager
    cmd = "pkexec dnf config-manager " + action + " \"" + repo_id + "\"";
    try {
        Glib::spawn_command_line_sync(cmd, nullptr, nullptr, &status);
        return (status == 0);
    } catch (...) {
        return false;
    }
}

std::string AbpmService::get_fedora_base_version() {
    std::ifstream os_file("/etc/os-release");
    if (os_file.is_open()) {
        std::string line;
        while (std::getline(os_file, line)) {
            if (line.rfind("REDHAT_SUPPORT_PRODUCT_VERSION=", 0) == 0 ||
                line.rfind("REDHAT_BUGZILLA_PRODUCT_VERSION=", 0) == 0) {
                auto eq = line.find('=');
                if (eq != std::string::npos) {
                    std::string ver = line.substr(eq + 1);
                    ver.erase(std::remove(ver.begin(), ver.end(), '\"'), ver.end());
                    ver.erase(std::remove(ver.begin(), ver.end(), '\''), ver.end());
                    ver.erase(std::remove_if(ver.begin(), ver.end(), ::isspace), ver.end());
                    if (!ver.empty()) return ver;
                }
            }
        }
    }
    return "44"; // Fallback pour Arrera Blue OS 2026
}

std::string AbpmService::get_system_arch() {
    #if defined(__aarch64__)
    return "aarch64";
    #elif defined(__arm__)
    return "arm";
    #elif defined(__x86_64__)
    return "x86_64";
    #elif defined(__i386__)
    return "i386";
    #else
    return "x86_64";
    #endif
}

bool AbpmService::add_copr_repo(const std::string& copr_identifier) {
    if (copr_identifier.empty()) return false;

    std::string s = copr_identifier;
    s.erase(0, s.find_first_not_of(" \t\n\r"));
    s.erase(s.find_last_not_of(" \t\n\r") + 1);

    if (s.rfind("copr:", 0) == 0) {
        s = s.substr(5);
    }
    std::string prefix = "https://copr.fedorainfracloud.org/coprs/";
    if (s.rfind(prefix, 0) == 0) {
        s = s.substr(prefix.size());
    } else if (s.rfind("copr.fedorainfracloud.org/coprs/", 0) == 0) {
        s = s.substr(std::string("copr.fedorainfracloud.org/coprs/").size());
    }

    std::vector<std::string> parts;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, '/')) {
        if (!item.empty()) parts.push_back(item);
    }

    if (parts.size() < 2) {
        return false;
    }

    std::string owner = parts[0];
    std::string project = parts[1];
    std::string copr_full = owner + "/" + project;

    std::string fedora_ver = get_fedora_base_version();
    std::string arch = get_system_arch();
    std::string chroot = "fedora-" + fedora_ver + "-" + arch;

    int status = 0;

    // 1. Tenter directement via abpm repo add (supporté depuis abpm 2026.1.10)
    std::string cmd = "pkexec abpm repo add \"" + copr_full + "\"";
    try {
        Glib::spawn_command_line_sync(cmd, nullptr, nullptr, &status);
        if (status == 0) return true;
    } catch (...) {}

    cmd = "pkexec abpm repo add \"copr:" + copr_full + "\"";
    try {
        Glib::spawn_command_line_sync(cmd, nullptr, nullptr, &status);
        if (status == 0) return true;
    } catch (...) {}

    cmd = "pkexec abpm repo add-copr \"" + copr_full + "\"";
    try {
        Glib::spawn_command_line_sync(cmd, nullptr, nullptr, &status);
        if (status == 0) return true;
    } catch (...) {}

    // 2. Tenter via DNF5 copr enable avec le chroot Fedora correspondant (ex: fedora-44-x86_64)
    cmd = "pkexec dnf -y copr enable \"" + copr_full + "\" \"" + chroot + "\"";
    try {
        Glib::spawn_command_line_sync(cmd, nullptr, nullptr, &status);
        if (status == 0) return true;
    } catch (...) {}

    // 3. Fallback direct: Téléchargement du fichier .repo depuis l'infrastructure Copr
    std::string repo_filename = owner + "-" + project + "-fedora-" + fedora_ver + ".repo";
    std::string repo_url = "https://copr.fedorainfracloud.org/coprs/" + owner + "/" + project +
                           "/repo/fedora-" + fedora_ver + "/" + repo_filename;
    cmd = "pkexec dnf config-manager addrepo --from-repofile=\"" + repo_url + "\" --overwrite";
    try {
        Glib::spawn_command_line_sync(cmd, nullptr, nullptr, &status);
        return (status == 0);
    } catch (...) {
        return false;
    }
}

bool AbpmService::add_rpm_repo(const std::string& repo_url_or_path) {
    if (repo_url_or_path.empty()) return false;

    // Détection automatique : si l'entrée correspond à un format Copr
    if (repo_url_or_path.find("copr.fedorainfracloud.org") != std::string::npos ||
        repo_url_or_path.rfind("copr:", 0) == 0 ||
        (repo_url_or_path.find('/') != std::string::npos &&
         repo_url_or_path.rfind("http", 0) != 0 &&
         repo_url_or_path.rfind('/', 0) != 0 &&
         repo_url_or_path.find(".repo") == std::string::npos)) {
        return add_copr_repo(repo_url_or_path);
    }

    // 1. Tenter via abpm repo add
    std::string cmd = "pkexec abpm repo add \"" + repo_url_or_path + "\"";
    int status = 0;
    try {
        Glib::spawn_command_line_sync(cmd, nullptr, nullptr, &status);
        if (status == 0) return true;
    } catch (...) {}

    // 2. Fallback natif via dnf config-manager
    cmd = "pkexec dnf config-manager addrepo --from-repofile=\"" + repo_url_or_path + "\" --overwrite";
    try {
        Glib::spawn_command_line_sync(cmd, nullptr, nullptr, &status);
        return (status == 0);
    } catch (...) {
        return false;
    }
}

AutoUpdateSettings AbpmService::get_auto_update_settings() {
    AutoUpdateSettings settings;
    std::string json;
    const int code = run_process({"abpm", "config", "list", "--json"},
                                 [&](const std::string& line) { json += line + "\n"; });

    static const std::regex enabled_regex("\"auto_update\"\\s*:\\s*(true|false)");
    std::smatch match;
    if (code != 0 || !std::regex_search(json, match, enabled_regex)) return settings;

    settings.available = true;
    settings.enabled = (match[1] == "true");
    const std::string frequency = extract_json_field(json, "auto_update_frequency");
    if (!frequency.empty()) settings.frequency = frequency;
    return settings;
}

std::string AbpmService::set_auto_update_setting(const std::string& key, const std::string& value) {
    std::string error;
    const int code = run_process({"pkexec", "/usr/bin/abpm", "config", "set", key, value},
                                 [&](const std::string& line) {
        static const std::regex colors("\x1b\\[[0-9;]*m");
        const std::string text = std::regex_replace(line, colors, "");
        const std::string tag = "[ERREUR] ";
        if (text.rfind(tag, 0) == 0) error = text.substr(tag.size());
    });

    if (code == 0) return "";
    if (code == 126) return "Autorisation administrateur annulée : rien n'a été modifié.";
    if (!error.empty()) return error;
    if (code == 127) return "Autorisation administrateur refusée, ou abpm introuvable.";
    return "Le réglage n'a pas pu être enregistré (code " + std::to_string(code) + ").";
}

} // namespace bluehub::core
