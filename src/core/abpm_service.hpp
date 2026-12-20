#pragma once

#include <string>
#include <vector>
#include <fstream>
#include <unordered_set>

namespace bluehub::core {

struct DiscoverApp {
    std::string id;
    std::string name;
    std::string summary;
    std::string icon;
    std::string source;  // "dnf" ou "flatpak"
    std::string package;
    std::string local_icon_path;
};

struct AppDetails {
    std::string id;
    std::string name;
    std::string summary;
    std::string description;
    std::string developer;
    bool is_verified{false};
    std::vector<std::string> screenshot_urls;
    std::vector<std::string> local_screenshot_paths;
};

struct InstalledApp {
    std::string id;
    std::string name;
    std::string version;
    std::string source;      
    std::string icon;
    std::string local_icon_path;
    std::string package;
    bool is_system{false};   
};

struct UpdateItem {
    std::string id;
    std::string name;
    std::string category;        // "app", "utility", "system"
    std::string current_version;
    std::string new_version;
    std::string source;          // "dnf" ou "flatpak"
    std::string package;
    std::string icon;
    std::string local_icon_path;
    std::string summary;
};

struct ArchiveIcon {
    std::string name;
    std::string local_path;
};

struct RepoInfo {
    std::string id;
    std::string name;
    std::string url;
    std::string type; 
    bool enabled{true};
    bool is_protected{false};
    bool is_testing{false};
};

struct AutoUpdateSettings {
    bool available{false};          // false : abpm trop ancien ou absent
    bool enabled{false};
    std::string frequency{"daily"}; // daily, weekly ou monthly
};

class AbpmService {
public:
    static std::vector<DiscoverApp> get_discover_apps(int page = 1, int per_page = 6);
    static std::vector<DiscoverApp> search_apps(const std::string& query);
    static AppDetails get_app_details(const DiscoverApp& app);
    static std::string find_local_app_icon(const std::string& icon_name, const std::string& app_id = "", const std::string& package = "");

    // Gestion des applications installées
    static std::vector<InstalledApp> get_installed_apps(bool force_refresh = false);
    static bool is_app_installed(const std::string& id, const std::string& package, bool& out_is_system, std::string& out_source, std::string& out_package);
    static bool set_app_icon(const std::string& package, const std::string& icon_path, bool is_system = false);
    static bool uninstall_app(const std::string& package, const std::string& source);
    static void invalidate_installed_cache();
    // failed passe à true si la recherche a échoué : la liste peut alors être incomplète ou vide
    static std::vector<UpdateItem> get_available_updates(bool force_refresh = false, bool* failed = nullptr);
    static bool is_update_available(const std::string& id, const std::string& package, UpdateItem& out_update);
    static void invalidate_updates_cache();

    static std::vector<ArchiveIcon> extract_archive_icons(const std::string& archive_path);
    static bool is_current_user_admin();
    static bool is_base_os_utility(const std::string& id, const std::string& package = "");

    // Gestion des dépôts et des préférences
    static std::string get_fedora_base_version();
    static std::string get_system_arch();
    static std::vector<RepoInfo> get_repositories();
    static bool set_repo_enabled(const std::string& repo_id, const std::string& type, bool enabled);
    static bool add_rpm_repo(const std::string& repo_url_or_path);
    static bool add_copr_repo(const std::string& copr_identifier);
    static AutoUpdateSettings get_auto_update_settings();
    // key : "auto-update" ou "auto-update-frequency". Demande le mot de passe administrateur.
    // Renvoie le message d'erreur à afficher, vide si le réglage est enregistré.
    static std::string set_auto_update_setting(const std::string& key, const std::string& value);
};

} // namespace bluehub::core