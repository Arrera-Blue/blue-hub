#include <adwaita.h>
#include <gtkmm.h>
#include <filesystem>
#include <functional>
#include "ui/main_window.hpp"

int main(int argc, char* argv[]) {
    // 1. Initialisation de Libadwaita
    adw_init();

    // 2. Création de l'application GTK avec support de l'ouverture de fichiers
    auto app = Gtk::Application::create("io.github.arrerasoftware.bluehub", Gio::Application::Flags::HANDLES_OPEN);

    auto base_provider = Gtk::CssProvider::create();
    auto dark_provider = Gtk::CssProvider::create();

    auto sync_theme = [app, dark_provider]() {
        auto display = Gdk::Display::get_default();
        if (!display) return;

        auto style_manager = adw_style_manager_get_default();
        bool is_dark = style_manager ? adw_style_manager_get_dark(style_manager) : false;

        static bool s_dark_provider_active = false;
        if (is_dark && !s_dark_provider_active) {
            Gtk::StyleProvider::add_provider_for_display(
                display,
                dark_provider,
                GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 10
            );
            s_dark_provider_active = true;
        } else if (!is_dark && s_dark_provider_active) {
            Gtk::StyleProvider::remove_provider_for_display(
                display,
                dark_provider
            );
            s_dark_provider_active = false;
        }

        for (auto* win : app->get_windows()) {
            if (win) {
                if (is_dark) {
                    win->add_css_class("dark");
                } else {
                    win->remove_css_class("dark");
                }
            }
        }
    };

    app->signal_startup().connect([app, base_provider, dark_provider, sync_theme]() {
        auto display = Gdk::Display::get_default();

        // Enregistrement des dossiers d'icônes auprès de GTK
        if (display) {
            auto icon_theme = Gtk::IconTheme::get_for_display(display);
            icon_theme->add_search_path("data/icons");
            icon_theme->add_search_path("/usr/share/blue-hub/icons");
            icon_theme->add_search_path("/usr/share/icons/hicolor/128x128/apps");
            icon_theme->add_search_path("/var/lib/flatpak/appstream/flathub/x86_64/active/icons/128x128");
            icon_theme->add_search_path("/var/lib/flatpak/appstream/flathub/x86_64/active/icons/64x64");
            icon_theme->add_search_path("/var/lib/flatpak/appstream/fedora/x86_64/icons/128x128");
            icon_theme->add_search_path("/var/lib/flatpak/appstream/fedora/x86_64/icons/64x64");
            icon_theme->add_search_path("/usr/share/pixmaps");
        }

        // Chargement du style CSS de base
        try {
            std::string css_path = "data/style.css";
            if (!std::filesystem::exists(css_path) && std::filesystem::exists("/usr/share/blue-hub/style.css")) {
                css_path = "/usr/share/blue-hub/style.css";
            }
            if (std::filesystem::exists(css_path)) {
                base_provider->load_from_path(css_path);
                Gtk::StyleProvider::add_provider_for_display(
                    display,
                    base_provider,
                    GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
                );
            }
        } catch (const Glib::Error& ex) {
            g_warning("Impossible de charger style.css : %s", ex.what());
        }

        // Chargement du style CSS pour le mode sombre
        try {
            std::string dark_css_path = "data/style-dark.css";
            if (!std::filesystem::exists(dark_css_path) && std::filesystem::exists("/usr/share/blue-hub/style-dark.css")) {
                dark_css_path = "/usr/share/blue-hub/style-dark.css";
            }
            if (std::filesystem::exists(dark_css_path)) {
                dark_provider->load_from_path(dark_css_path);
            }
        } catch (const Glib::Error& ex) {
            g_warning("Impossible de charger style-dark.css : %s", ex.what());
        }

        // Connexion aux notifications de changement de thème de Libadwaita
        auto style_manager = adw_style_manager_get_default();
        if (style_manager) {
            g_signal_connect_swapped(
                style_manager,
                "notify::dark",
                G_CALLBACK(+[](gpointer data) {
                    auto* fn = static_cast<std::function<void()>*>(data);
                    (*fn)();
                }),
                new std::function<void()>(sync_theme)
            );
        }

        // Synchronisation initiale du thème
        sync_theme();
    });

    app->signal_window_added().connect([sync_theme](Gtk::Window* win) {
        if (win) {
            sync_theme();
        }
    });

    bluehub::ui::MainWindow* main_window = nullptr;

    auto get_or_create_window = [&main_window, app, sync_theme]() -> bluehub::ui::MainWindow* {
        if (!main_window) {
            main_window = Gtk::make_managed<bluehub::ui::MainWindow>();
            app->add_window(*main_window);
            sync_theme();
            app->signal_window_removed().connect([&main_window](Gtk::Window* win) {
                if (win == main_window) {
                    main_window = nullptr;
                }
            });
        }
        return main_window;
    };

    // Lancement classique sans arguments
    app->signal_activate().connect([get_or_create_window]() {
        auto win = get_or_create_window();
        win->present();
    });

    // Lancement ou ouverture avec des fichiers passés en argument
    app->signal_open().connect([get_or_create_window](const std::vector<Glib::RefPtr<Gio::File>>& files, const Glib::ustring& /*hint*/) {
        auto win = get_or_create_window();
        win->present();
        for (const auto& file : files) {
            if (file) {
                win->handle_open_file(file->get_path());
            }
        }
    });

    // 3. Exécution de la boucle principale
    return app->run(argc, argv);
}
