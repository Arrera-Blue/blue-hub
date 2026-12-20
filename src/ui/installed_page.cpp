#include "installed_page.hpp"
#include "core/process.hpp"
#include <filesystem>
#include <fstream>
#include <thread>
#include <algorithm>
#include <cstdio>

namespace bluehub::ui {

InstalledPage::InstalledPage() {
    set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);

    m_root_box.set_margin_start(36);
    m_root_box.set_margin_end(36);
    m_root_box.set_margin_top(24);
    m_root_box.set_margin_bottom(30);

    // 0. Bannière d'installation active en cours (en haut)
    m_install_card.add_css_class("install-progress-card");
    m_install_card.set_visible(false);

    m_install_icon.add_css_class("installed-app-icon");
    m_install_icon.set_valign(Gtk::Align::CENTER);
    m_install_icon.set_pixel_size(48);

    m_install_info_box.set_hexpand(true);
    m_install_info_box.set_valign(Gtk::Align::CENTER);

    m_install_title_label.add_css_class("install-progress-title");
    m_install_title_label.set_halign(Gtk::Align::START);
    m_install_title_label.set_hexpand(true);
    m_install_title_label.set_ellipsize(Pango::EllipsizeMode::END);

    m_install_pct_label.add_css_class("install-progress-pct");
    m_install_pct_label.set_halign(Gtk::Align::END);
    m_install_pct_label.set_width_chars(6);
    m_install_pct_label.set_xalign(1.0f);

    m_install_header_row.append(m_install_title_label);
    m_install_header_row.append(m_install_pct_label);

    m_install_status_label.add_css_class("install-progress-status");
    m_install_status_label.set_halign(Gtk::Align::START);

    m_install_progress_bar.add_css_class("install-progressbar");
    m_install_progress_bar.set_hexpand(true);

    m_install_info_box.append(m_install_header_row);
    m_install_info_box.append(m_install_status_label);
    m_install_info_box.append(m_install_progress_bar);

    m_install_card.append(m_install_icon);
    m_install_card.append(m_install_info_box);

    m_root_box.append(m_install_card);

    // 1. En-tête des applications utilisateur
    m_user_header_box.add_css_class("installed-header-row");
    m_user_count_label.add_css_class("installed-count-label");
    m_user_count_label.set_halign(Gtk::Align::START);
    m_user_count_label.set_hexpand(true);
    m_user_count_label.set_label("Chargement des applications...");
    m_user_header_box.append(m_user_count_label);

    m_root_box.append(m_user_header_box);
    m_root_box.append(m_user_list_box);

    // 2. En-tête des applications pour tous les utilisateurs (Sudo)
    m_sudo_header_box.add_css_class("installed-section-separator");
    m_sudo_count_label.add_css_class("installed-count-label");
    m_sudo_count_label.set_halign(Gtk::Align::START);
    m_sudo_count_label.set_hexpand(true);
    m_sudo_count_label.set_label("Applications pour tous les utilisateurs (Sudo)");
    m_sudo_header_box.append(m_sudo_count_label);

    m_root_box.append(m_sudo_header_box);
    m_root_box.append(m_sudo_list_box);

    // 3. En-tête des utilitaires de base de l'OS (en dessous)
    m_system_header_box.add_css_class("installed-section-separator");
    m_system_count_label.add_css_class("installed-count-label");
    m_system_count_label.set_halign(Gtk::Align::START);
    m_system_count_label.set_hexpand(true);
    m_system_count_label.set_label("Utilitaires de base de l'OS");
    m_system_header_box.append(m_system_count_label);

    m_root_box.append(m_system_header_box);
    m_root_box.append(m_system_list_box);

    // Label aucun résultat de recherche
    m_no_results_label.set_label("Aucune application trouvée");
    m_no_results_label.add_css_class("dim-label");
    m_no_results_label.set_halign(Gtk::Align::CENTER);
    m_no_results_label.set_margin_top(40);
    m_no_results_label.set_visible(false);
    m_root_box.append(m_no_results_label);

    set_child(m_root_box);

    m_dispatcher.connect([this]() { render_app_list(); });
    m_install_dispatcher.connect([this]() { on_install_progress_updated(); });
    reload_apps();
}

InstalledPage::~InstalledPage() {
    if (m_install_thread.joinable()) {
        m_install_thread.detach();
    }
}

void InstalledPage::reload_apps() {
    std::thread([this]() {
        auto apps = core::AbpmService::get_installed_apps(true);
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_apps = std::move(apps);
        }
        m_dispatcher.emit();
    }).detach();
}

void InstalledPage::set_search_filter(const std::string& query) {
    m_search_query = query;
    render_app_list();
}

void InstalledPage::render_app_list() {
    // Vider les anciennes listes
    while (auto child = m_user_list_box.get_first_child()) {
        m_user_list_box.remove(*child);
    }
    while (auto child = m_sudo_list_box.get_first_child()) {
        m_sudo_list_box.remove(*child);
    }
    while (auto child = m_system_list_box.get_first_child()) {
        m_system_list_box.remove(*child);
    }

    std::vector<core::InstalledApp> user_apps;
    std::vector<core::InstalledApp> sudo_apps;
    std::vector<core::InstalledApp> os_apps;

    auto to_lower = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
        return s;
    };
    std::string lower_query = to_lower(m_search_query);

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (const auto& app : m_apps) {
            if (!lower_query.empty()) {
                std::string name_l = to_lower(app.name);
                std::string pkg_l = to_lower(app.package);
                std::string id_l = to_lower(app.id);
                if (name_l.find(lower_query) == std::string::npos &&
                    pkg_l.find(lower_query) == std::string::npos &&
                    id_l.find(lower_query) == std::string::npos) {
                    continue;
                }
            }

            if (!app.is_system) {
                user_apps.push_back(app);
            } else if (core::AbpmService::is_base_os_utility(app.id, app.package)) {
                os_apps.push_back(app);
            } else {
                sudo_apps.push_back(app);
            }
        }
    }

    // Tri alphabétique avec gestion propre des accents français (g_utf8_collate)
    auto alphabet_sort = [](const core::InstalledApp& a, const core::InstalledApp& b) {
        return g_utf8_collate(a.name.c_str(), b.name.c_str()) < 0;
    };
    std::sort(user_apps.begin(), user_apps.end(), alphabet_sort);
    std::sort(sudo_apps.begin(), sudo_apps.end(), alphabet_sort);
    std::sort(os_apps.begin(), os_apps.end(), alphabet_sort);

    // 1. Applications utilisateur
    m_user_count_label.set_label("Applications utilisateur (" + std::to_string(user_apps.size()) + ")");
    m_user_header_box.set_visible(!user_apps.empty());
    m_user_list_box.set_visible(!user_apps.empty());
    for (const auto& app : user_apps) {
        m_user_list_box.append(*create_installed_row(app));
    }

    // 2. Applications pour tous les utilisateurs (Sudo)
    m_sudo_count_label.set_label("Applications pour tous les utilisateurs (Sudo) (" + std::to_string(sudo_apps.size()) + ")");
    m_sudo_header_box.set_visible(!sudo_apps.empty());
    m_sudo_list_box.set_visible(!sudo_apps.empty());
    for (const auto& app : sudo_apps) {
        m_sudo_list_box.append(*create_installed_row(app));
    }

    // 3. Utilitaires de base de l'OS
    m_system_count_label.set_label("Utilitaires de base de l'OS (" + std::to_string(os_apps.size()) + ")");
    m_system_header_box.set_visible(!os_apps.empty());
    m_system_list_box.set_visible(!os_apps.empty());
    for (const auto& app : os_apps) {
        m_system_list_box.append(*create_installed_row(app));
    }

    bool has_any_apps = !user_apps.empty() || !sudo_apps.empty() || !os_apps.empty();
    if (!lower_query.empty() && !has_any_apps) {
        m_no_results_label.set_label("Aucune application trouvée pour « " + m_search_query + " »");
        m_no_results_label.set_visible(true);
    } else {
        m_no_results_label.set_visible(false);
    }
}

Gtk::Box* InstalledPage::create_installed_row(const core::InstalledApp& app) {
    auto row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 16);
    row->add_css_class("installed-row");

    // 1. Icône de l'application
    auto icon_img = Gtk::make_managed<Gtk::Image>();
    icon_img->set_pixel_size(44);
    icon_img->add_css_class("installed-app-icon");

    std::string icon_path = app.local_icon_path;
    if (icon_path.empty() || !std::filesystem::exists(icon_path)) {
        icon_path = core::AbpmService::find_local_app_icon(app.icon, app.id, app.package);
    }

    if (!icon_path.empty() && std::filesystem::exists(icon_path)) {
        icon_img->set(icon_path);
    } else {
        auto display = Gdk::Display::get_default();
        std::string clean_icon = app.icon;
        if (clean_icon.size() > 4 && clean_icon.rfind(".png") == clean_icon.size() - 4) {
            clean_icon = clean_icon.substr(0, clean_icon.size() - 4);
        }
        bool has_icon = false;
        if (display) {
            auto theme = Gtk::IconTheme::get_for_display(display);
            if (theme) {
                if (theme->has_icon(clean_icon)) {
                    icon_img->set_from_icon_name(clean_icon);
                    has_icon = true;
                } else if (theme->has_icon(app.id)) {
                    icon_img->set_from_icon_name(app.id);
                    has_icon = true;
                }
            }
        }
        if (!has_icon) {
            icon_img->set_from_icon_name("application-x-executable");
        }
    }

    // 2. Nom, badge éventuel et version
    auto text_box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
    text_box->set_valign(Gtk::Align::CENTER);
    text_box->set_hexpand(true);

    auto title_label = Gtk::make_managed<Gtk::Label>(app.name);
    title_label->add_css_class("installed-app-title");
    title_label->set_halign(Gtk::Align::START);
    text_box->append(*title_label);

    auto sub_box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);

    if (app.source == "flatpak") {
        auto badge = Gtk::make_managed<Gtk::Label>("Flatpak");
        badge->add_css_class("badge-source");
        badge->add_css_class("badge-flatpak");
        sub_box->append(*badge);
    } else if (app.source == "archive") {
        auto badge = Gtk::make_managed<Gtk::Label>("Archive");
        badge->add_css_class("badge-source");
        badge->add_css_class("badge-archive");
        sub_box->append(*badge);
    } else if (app.source == "appimage") {
        auto badge = Gtk::make_managed<Gtk::Label>("AppImage");
        badge->add_css_class("badge-source");
        badge->add_css_class("badge-appimage");
        sub_box->append(*badge);
    } else if (app.source == "dnf" || app.source == "rpm") {
        auto badge = Gtk::make_managed<Gtk::Label>("RPM");
        badge->add_css_class("badge-source");
        badge->add_css_class("badge-dnf");
        sub_box->append(*badge);
    }

    if (!app.version.empty()) {
        auto ver_label = Gtk::make_managed<Gtk::Label>("v" + app.version);
        ver_label->add_css_class("installed-app-subtitle");
        sub_box->append(*ver_label);
    }
    text_box->append(*sub_box);

    // Conteneur cliquable : ouvrir la modale au clic sur l'application
    auto click_box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 16);
    click_box->set_hexpand(true);
    click_box->set_cursor("pointer");
    click_box->append(*icon_img);
    click_box->append(*text_box);

    auto gesture = Gtk::GestureClick::create();
    gesture->signal_pressed().connect([this, app](int, double, double) {
        open_app_details(app);
    });
    click_box->add_controller(gesture);
    row->append(*click_box);

    // 3. Actions contextuelles rapides
    auto actions_box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    actions_box->set_valign(Gtk::Align::CENTER);

    // Action A : Permissions Flatpak
    if (app.source == "flatpak") {
        auto perm_btn = Gtk::make_managed<Gtk::Button>();
        perm_btn->set_icon_name("preferences-system-symbolic");
        perm_btn->add_css_class("row-action-btn");
        perm_btn->add_css_class("perm-btn");
        perm_btn->set_cursor("pointer");
        perm_btn->set_tooltip_text("Modifier les autorisations Flatpak");
        perm_btn->signal_clicked().connect([this, app]() { on_modify_permissions(app); });
        actions_box->append(*perm_btn);
    }

    // Action B : Modifier l'icône (AppImage ou Archive)
    if (app.source == "appimage" || app.source == "archive") {
        auto icon_btn = Gtk::make_managed<Gtk::Button>();
        icon_btn->set_icon_name("insert-image-symbolic");
        icon_btn->add_css_class("row-action-btn");
        icon_btn->add_css_class("icon-btn");
        icon_btn->set_cursor("pointer");
        icon_btn->set_tooltip_text("Modifier l'icône de l'application");
        icon_btn->signal_clicked().connect([this, app]() { on_change_icon(app); });
        actions_box->append(*icon_btn);
    }

    // Action C : Désinstallation directe (autorisée pour toutes les applications sauf les utilitaires de base de l'OS)
    if (!core::AbpmService::is_base_os_utility(app.id, app.package)) {
        auto delete_btn = Gtk::make_managed<Gtk::Button>();
        delete_btn->set_icon_name("user-trash-symbolic");
        delete_btn->add_css_class("row-action-btn");
        delete_btn->add_css_class("delete-btn");
        delete_btn->set_cursor("pointer");
        delete_btn->set_tooltip_text("Désinstaller " + app.name);
        delete_btn->signal_clicked().connect([this, app]() { on_uninstall_requested(app); });
        actions_box->append(*delete_btn);
    }

    row->append(*actions_box);
    return row;
}

void InstalledPage::open_app_details(const core::InstalledApp& app) {
    if (!m_details_modal) {
        auto root = dynamic_cast<Gtk::Window*>(get_root());
        if (root) {
            m_details_modal = std::make_unique<AppDetailsModal>(*root);
            m_details_modal->signal_app_uninstalled().connect([this]() {
                reload_apps();
            });
            m_details_modal->signal_uninstall_requested().connect([this](const core::InstalledApp& u_app) {
                start_uninstallation(u_app);
            });
            m_details_modal->signal_install_requested().connect([this](const core::DiscoverApp& d_app) {
                start_installation(d_app);
            });
            m_details_modal->signal_update_requested().connect([this](const core::UpdateItem& item) {
                m_signal_update_app.emit(item);
            });
        }
    }
    if (m_details_modal) {
        m_details_modal->show_app(app);
    }
}

void InstalledPage::on_modify_permissions(const core::InstalledApp& app) {
    auto root = dynamic_cast<Gtk::Window*>(get_root());
    if (root) {
        if (!m_permissions_modal) {
            m_permissions_modal = std::make_unique<FlatpakPermissionsModal>(*root);
        }
        m_permissions_modal->show_permissions(app);
    }
}

void InstalledPage::on_change_icon(const core::InstalledApp& app) {
    auto file_dialog = Gtk::FileDialog::create();
    file_dialog->set_title("Sélectionner une nouvelle icône pour " + app.name);

    auto filter = Gtk::FileFilter::create();
    filter->set_name("Images (*.png, *.svg, *.jpg)");
    filter->add_mime_type("image/png");
    filter->add_mime_type("image/svg+xml");
    filter->add_mime_type("image/jpeg");

    auto filters = Gio::ListStore<Gtk::FileFilter>::create();
    filters->append(filter);
    file_dialog->set_filters(filters);

    file_dialog->open([this, app, file_dialog](const Glib::RefPtr<Gio::AsyncResult>& res) {
        try {
            auto file = file_dialog->open_finish(res);
            if (file) {
                std::string path = file->get_path();
                if (!path.empty()) {
                    core::AbpmService::set_app_icon(!app.package.empty() ? app.package : app.name, path, app.is_system);
                    reload_apps();
                }
            }
        } catch (...) {}
    });
}

void InstalledPage::on_uninstall_requested(const core::InstalledApp& app) {
    auto dialog = Gtk::AlertDialog::create("Désinstaller " + app.name + " ?");
    dialog->set_detail("Cette action supprimera définitivement l'application via abpm.");
    dialog->set_buttons({"Annuler", "Désinstaller"});
    dialog->set_cancel_button(0);
    dialog->set_default_button(1);

    dialog->choose([this, app, dialog](const Glib::RefPtr<Gio::AsyncResult>& res) {
        try {
            int btn = dialog->choose_finish(res);
            if (btn == 1) {
                start_uninstallation(app);
            }
        } catch (...) {}
    });
}

void InstalledPage::start_installation(const core::DiscoverApp& app) {
    if (m_is_installing) {
        g_warning("[InstalledPage] Une installation est déjà en cours !");
        return;
    }
    m_is_installing = true;

    // 1. Mise à jour de la bannière visuelle
    m_install_title_label.set_text("Installation de " + app.name);
    m_install_status_label.set_text("Démarrage de l'installation...");
    m_install_pct_label.set_text("0 %");
    m_install_progress_bar.set_fraction(0.0);

    std::string icon_path = app.local_icon_path;
    if (icon_path.empty() || !std::filesystem::exists(icon_path)) {
        icon_path = core::AbpmService::find_local_app_icon(app.icon, app.id, app.package);
    }

    if (!icon_path.empty() && std::filesystem::exists(icon_path)) {
        m_install_icon.set(icon_path);
    } else {
        auto display = Gdk::Display::get_default();
        std::string clean_icon = app.icon;
        if (clean_icon.size() > 4 && clean_icon.rfind(".png") == clean_icon.size() - 4) {
            clean_icon = clean_icon.substr(0, clean_icon.size() - 4);
        }
        bool has_icon = false;
        if (display) {
            auto theme = Gtk::IconTheme::get_for_display(display);
            if (theme) {
                if (theme->has_icon(clean_icon)) {
                    m_install_icon.set_from_icon_name(clean_icon);
                    has_icon = true;
                } else if (theme->has_icon(app.id)) {
                    m_install_icon.set_from_icon_name(app.id);
                    has_icon = true;
                }
            }
        }
        if (!has_icon) {
            m_install_icon.set_from_icon_name("application-x-executable");
        }
    }
    m_install_icon.set_pixel_size(48);
    m_install_card.set_visible(true);

    {
        std::lock_guard<std::mutex> lock(m_install_mutex);
        m_current_install.app_name = app.name;
        m_current_install.percentage = 0;
        m_current_install.status_message = "Démarrage de l'installation...";
        m_current_install.is_finished = false;
        m_current_install.is_error = false;
        m_current_install.error_message = "";
        m_current_install.is_uninstall = false;
    }

    if (m_install_thread.joinable()) {
        m_install_thread.detach();
    }

    m_install_thread = std::thread([this, app]() {
        const std::string target = !app.package.empty() ? app.package : app.id;

        // Flatpak utilise libflatpak (avec le SystemHelper de Flatpak), donc sans pkexec.
        // DNF modifie les fichiers du système et demande les droits administrateur.
        // Les AppImage et archives s'installent dans l'espace de l'utilisateur.
        const bool is_dnf = (app.source == "dnf" || app.source == "rpm");
        std::vector<std::string> args{"install", "-y", "--progress"};
        if (is_dnf) args.push_back("--dnf");
        if (app.source == "flatpak") args.push_back("--flatpak");
        args.insert(args.end(), {"--", target});
        run_operation(is_dnf, args, "Installation terminée avec succès !");
    });
}

void InstalledPage::run_operation(bool as_root, const std::vector<std::string>& args, const std::string& success_message) {
    const auto result = core::run_abpm(as_root, args, [this](int percent, const std::string& message) {
        {
            std::lock_guard<std::mutex> lock(m_install_mutex);
            m_current_install.percentage = percent;
            m_current_install.status_message = message;
        }
        m_install_dispatcher.emit();
    });

    {
        std::lock_guard<std::mutex> lock(m_install_mutex);
        if (result.ok) {
            m_current_install.percentage = 100;
            m_current_install.status_message = success_message;
            m_current_install.is_finished = true;
        } else {
            m_current_install.is_error = true;
            m_current_install.error_message = result.error;
        }
    }
    m_is_installing = false;
    m_install_dispatcher.emit();
}

void InstalledPage::on_install_progress_updated() {
    InstallProgress progress;
    {
        std::lock_guard<std::mutex> lock(m_install_mutex);
        progress = m_current_install;
    }

    if (progress.is_error) {
        m_install_status_label.set_text("Erreur : " + progress.error_message);
        m_install_pct_label.set_text("Échec");
        m_is_installing = false;
        Glib::signal_timeout().connect_once([this]() {
            if (!m_is_installing) {
                m_install_card.set_visible(false);
            }
        }, 5000);
        return;
    }

    if (m_install_status_label.get_text() != progress.status_message) {
        m_install_status_label.set_text(progress.status_message);
    }
    std::string pct_text = std::to_string(progress.percentage) + " %";
    if (m_install_pct_label.get_text() != pct_text) {
        m_install_pct_label.set_text(pct_text);
    }
    m_install_progress_bar.set_fraction(std::clamp(progress.percentage / 100.0, 0.0, 1.0));

    if (progress.is_finished) {
        if (progress.is_uninstall) {
            send_uninstall_notification(progress.app_name);
        } else {
            send_install_notification(progress.app_name);
        }
        core::AbpmService::invalidate_installed_cache();
        core::AbpmService::invalidate_updates_cache();
        reload_apps();

        Glib::signal_timeout().connect_once([this]() {
            if (!m_is_installing) {
                m_install_card.set_visible(false);
            }
        }, 2500);
    }
}

void InstalledPage::send_install_notification(const std::string& app_name) {
    bool has_desktop = false;
    const char* home = std::getenv("HOME");
    if (std::filesystem::exists("/usr/share/applications/io.github.arrerasoftware.bluehub.desktop") ||
        (home && std::filesystem::exists(std::string(home) + "/.local/share/applications/io.github.arrerasoftware.bluehub.desktop"))) {
        has_desktop = true;
    }

    if (has_desktop) {
        try {
            auto app = Gio::Application::get_default();
            if (app) {
                auto notif = Gio::Notification::create("Installation terminée");
                notif->set_body(app_name + " est prête à être utilisée.");
                notif->set_icon(Gio::ThemedIcon::create("software-installed-symbolic"));
                app->send_notification("install-" + app_name, notif);
                return;
            }
        } catch (...) {}
    }

    core::start_process({"notify-send", "-i", "software-installed-symbolic", "--",
                         "Installation terminée", app_name + " est prête à être utilisée."});
}

void InstalledPage::send_uninstall_notification(const std::string& app_name) {
    bool has_desktop = false;
    const char* home = std::getenv("HOME");
    if (std::filesystem::exists("/usr/share/applications/io.github.arrerasoftware.bluehub.desktop") ||
        (home && std::filesystem::exists(std::string(home) + "/.local/share/applications/io.github.arrerasoftware.bluehub.desktop"))) {
        has_desktop = true;
    }

    if (has_desktop) {
        try {
            auto app = Gio::Application::get_default();
            if (app) {
                auto notif = Gio::Notification::create("Désinstallation terminée");
                notif->set_body(app_name + " a été désinstallée avec succès.");
                notif->set_icon(Gio::ThemedIcon::create("user-trash-symbolic"));
                app->send_notification("uninstall-" + app_name, notif);
                return;
            }
        } catch (...) {}
    }

    core::start_process({"notify-send", "-i", "user-trash-symbolic", "--",
                         "Désinstallation terminée", app_name + " a été désinstallée avec succès."});
}

void InstalledPage::start_local_installation(const std::string& file_path, const std::string& type, const std::string& icon_path, bool as_system) {
    if (m_is_installing) {
        g_warning("[InstalledPage] Une installation est déjà en cours !");
        return;
    }
    m_is_installing = true;

    // Détermination du nom propre de l'application à partir du fichier
    std::filesystem::path p(file_path);
    std::string app_name = p.stem().string();
    if (app_name.size() > 4 && app_name.rfind(".tar") == app_name.size() - 4) {
        app_name = app_name.substr(0, app_name.size() - 4);
    }

    // 1. Configuration de la bannière visuelle
    std::string title_text = "Installation de " + app_name + (as_system ? " (Système)" : "");
    std::string status_text = as_system ? "Démarrage de l'installation système..." : "Démarrage de l'installation...";
    m_install_title_label.set_text(title_text);
    m_install_status_label.set_text(status_text);
    m_install_pct_label.set_text("0 %");
    m_install_progress_bar.set_fraction(0.0);

    if (!icon_path.empty() && std::filesystem::exists(icon_path)) {
        m_install_icon.set(icon_path);
    } else if (type == "rpm") {
        m_install_icon.set_from_icon_name("package-x-generic");
    } else {
        m_install_icon.set_from_icon_name("application-x-executable");
    }
    m_install_icon.set_pixel_size(48);
    m_install_card.set_visible(true);

    {
        std::lock_guard<std::mutex> lock(m_install_mutex);
        m_current_install.app_name = app_name;
        m_current_install.percentage = 0;
        m_current_install.status_message = status_text;
        m_current_install.is_finished = false;
        m_current_install.is_error = false;
        m_current_install.error_message = "";
        m_current_install.is_uninstall = false;
    }

    if (m_install_thread.joinable()) {
        m_install_thread.detach();
    }

    m_install_thread = std::thread([this, file_path, type, icon_path, as_system]() {
        const bool is_rpm = (type == "rpm");
        std::vector<std::string> args{"install", "-y", "--progress"};
        if (is_rpm) {
            args.push_back("--rpm");
        } else {
            if (type == "appimage") args.push_back("--appimage");
            if (type == "archive") args.push_back("--tar");
            if (!icon_path.empty()) args.insert(args.end(), {"--icon", icon_path});
            args.push_back(as_system ? "--system" : "--user");
        }
        args.insert(args.end(), {"--", file_path});
        run_operation(is_rpm || as_system, args, "Installation terminée avec succès !");
    });
}

void InstalledPage::start_uninstallation(const core::InstalledApp& app) {
    if (m_is_installing) {
        g_warning("[InstalledPage] Une opération est déjà en cours !");
        return;
    }
    m_is_installing = true;

    // 1. Mise à jour de la bannière visuelle
    m_install_title_label.set_text("Désinstallation de " + app.name);
    m_install_status_label.set_text("Démarrage de la désinstallation...");
    m_install_pct_label.set_text("0 %");
    m_install_progress_bar.set_fraction(0.0);

    std::string icon_path = app.local_icon_path;
    if (icon_path.empty() || !std::filesystem::exists(icon_path)) {
        icon_path = core::AbpmService::find_local_app_icon(app.icon, app.id, app.package);
    }

    if (!icon_path.empty() && std::filesystem::exists(icon_path)) {
        m_install_icon.set(icon_path);
    } else {
        auto display = Gdk::Display::get_default();
        std::string clean_icon = app.icon;
        if (clean_icon.size() > 4 && clean_icon.rfind(".png") == clean_icon.size() - 4) {
            clean_icon = clean_icon.substr(0, clean_icon.size() - 4);
        }
        bool has_icon = false;
        if (display) {
            auto theme = Gtk::IconTheme::get_for_display(display);
            if (theme) {
                if (theme->has_icon(clean_icon)) {
                    m_install_icon.set_from_icon_name(clean_icon);
                    has_icon = true;
                } else if (theme->has_icon(app.id)) {
                    m_install_icon.set_from_icon_name(app.id);
                    has_icon = true;
                }
            }
        }
        if (!has_icon) {
            m_install_icon.set_from_icon_name("user-trash-symbolic");
        }
    }
    m_install_icon.set_pixel_size(48);
    m_install_card.set_visible(true);

    {
        std::lock_guard<std::mutex> lock(m_install_mutex);
        m_current_install.app_name = app.name;
        m_current_install.percentage = 0;
        m_current_install.status_message = "Démarrage de la désinstallation...";
        m_current_install.is_finished = false;
        m_current_install.is_error = false;
        m_current_install.error_message = "";
        m_current_install.is_uninstall = true;
    }

    if (m_install_thread.joinable()) {
        m_install_thread.detach();
    }

    m_install_thread = std::thread([this, app]() {
        std::string target = !app.package.empty() ? app.package : app.id;
        if (target.empty()) target = app.name;

        // Détection si l'application nécessite les droits administrateur (pkexec)
        bool needs_pkexec = false;
        if (app.source == "dnf" || app.source == "rpm") {
            needs_pkexec = true;
        } else if (app.is_system) {
            needs_pkexec = true;
        } else if (app.source == "archive" || app.source == "appimage") {
            if (app.icon.rfind("/opt/", 0) == 0 || app.icon.rfind("/usr/", 0) == 0 ||
                std::filesystem::exists("/opt/applications/" + target) ||
                std::filesystem::exists("/opt/applications/" + app.name)) {
                needs_pkexec = true;
            } else {
                for (const auto& db : {"/var/lib/abpm/archives.json", "/var/lib/abpm/appimages.json"}) {
                    if (std::filesystem::exists(db)) {
                        try {
                            std::ifstream f(db);
                            std::string content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                            if ((!target.empty() && content.find("\"" + target + "\"") != std::string::npos) ||
                                (!app.name.empty() && content.find("\"" + app.name + "\"") != std::string::npos)) {
                                needs_pkexec = true;
                                break;
                            }
                        } catch (...) {}
                    }
                }
            }
        }

        std::vector<std::string> args{"remove", "-y", "--progress"};
        if (app.source == "flatpak") {
            args.push_back("--flatpak");
            needs_pkexec = false;
        } else if (app.source == "dnf" || app.source == "rpm") {
            args.push_back("--dnf");
        } else {
            args.push_back(needs_pkexec ? "--system" : "--user");
        }
        args.insert(args.end(), {"--", target});
        run_operation(needs_pkexec, args, "Désinstallation terminée avec succès !");
    });
}

} // namespace bluehub::ui