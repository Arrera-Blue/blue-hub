#include "main_window.hpp"
#include "../core/abpm_service.hpp"
#include <iostream>
#include <filesystem>
#include <cctype>

namespace bluehub::ui {

MainWindow::MainWindow() {
    set_title("Blue Hub");
    set_default_size(1050, 700);

    set_icon_name("blue-hub");

    // 1. Menu déroulant haut gauche
    m_menu_btn.set_icon_name("open-menu-symbolic");
    m_menu_btn.add_css_class("flat");

    m_menu_btn.property_active().signal_changed().connect([this]() {
        if (m_menu_btn.property_active().get_value()) {
            m_menu_btn.set_icon_name("pan-down-symbolic");
        } else {
            m_menu_btn.set_icon_name("open-menu-symbolic");
        }
    });

    auto setup_menu_btn = [](Gtk::Button& btn) {
        btn.add_css_class("menu-item-btn");
        btn.set_cursor("pointer");
    };

    setup_menu_btn(m_btn_install_archive);
    setup_menu_btn(m_btn_install_appimage);
    setup_menu_btn(m_btn_install_rpm);
    setup_menu_btn(m_btn_preferences);
    setup_menu_btn(m_btn_about);

    m_btn_install_archive.signal_clicked().connect(sigc::mem_fun(*this, &MainWindow::on_install_archive_clicked));
    m_btn_install_appimage.signal_clicked().connect(sigc::mem_fun(*this, &MainWindow::on_install_appimage_clicked));
    m_btn_install_rpm.signal_clicked().connect(sigc::mem_fun(*this, &MainWindow::on_install_rpm_clicked));
    m_btn_preferences.signal_clicked().connect(sigc::mem_fun(*this, &MainWindow::on_preferences_clicked));
    m_btn_about.signal_clicked().connect(sigc::mem_fun(*this, &MainWindow::on_about_clicked));

    m_menu_box.add_css_class("app-menu-box");
    m_menu_box.append(m_btn_install_archive);
    m_menu_box.append(m_btn_install_appimage);
    m_menu_box.append(m_btn_install_rpm);
    m_menu_box.append(m_btn_preferences);
    m_menu_box.append(m_btn_about);

    m_menu_popover.set_child(m_menu_box);
    m_menu_btn.set_popover(m_menu_popover);
    m_header_bar.pack_start(m_menu_btn);

    // 2. Sélecteur central d'onglets
    m_nav_switcher.add_css_class("nav-switcher");

    m_btn_discover.add_css_class("nav-pill");
    m_btn_installed.add_css_class("nav-pill");
    m_btn_updates.add_css_class("nav-pill");

    m_btn_discover.signal_clicked().connect([this]() { switch_tab("discover"); });
    m_btn_installed.signal_clicked().connect([this]() { switch_tab("installed"); });
    m_btn_updates.signal_clicked().connect([this]() { switch_tab("updates"); });

    m_nav_switcher.append(m_btn_discover);
    m_nav_switcher.append(m_btn_installed);
    m_nav_switcher.append(m_btn_updates);
    m_header_bar.set_title_widget(m_nav_switcher);

    // 3. Bouton Recherche et champ de recherche dans l'en-tête (haut droite)
    m_search_btn.set_icon_name("system-search-symbolic");
    m_search_btn.add_css_class("flat");
    m_search_btn.add_css_class("circular");
    m_search_btn.signal_clicked().connect(sigc::mem_fun(*this, &MainWindow::on_search_clicked));

    m_search_entry.add_css_class("header-search-entry");
    m_search_entry.set_placeholder_text("Rechercher...");
    m_search_entry.set_hexpand(false);
    m_search_entry.set_size_request(280, -1);
    m_search_entry.set_visible(false);

    m_header_bar.pack_end(m_search_btn);
    m_header_bar.pack_end(m_search_entry);

    set_titlebar(m_header_bar);

    // Signaux de recherche
    m_search_entry.signal_search_changed().connect([this]() {
        std::string query = m_search_entry.get_text();
        if (m_current_tab == "installed") {
            m_installed_page.set_search_filter(query);
        } else if (m_current_tab == "discover") {
            if (query.empty()) {
                m_discover_page.clear_search();
            }
        }
    });

    m_search_entry.signal_activate().connect([this]() {
        std::string query = m_search_entry.get_text();
        if (m_current_tab == "discover") {
            if (!query.empty()) {
                m_discover_page.perform_search(query);
            } else {
                m_discover_page.clear_search();
            }
        }
    });

    m_search_entry.signal_stop_search().connect([this]() {
        close_search();
    });

    // 4. Configuration de la Stack avec les 3 vraies pages
    m_stack.set_transition_type(Gtk::StackTransitionType::CROSSFADE);
    m_stack.set_transition_duration(200);

    m_stack.add(m_discover_page, "discover");
    m_stack.add(m_installed_page, "installed");
    m_stack.add(m_updates_page, "updates");

    m_discover_page.signal_install_app().connect([this](const core::DiscoverApp& app) {
        switch_tab("installed");
        m_installed_page.start_installation(app);
    });

    m_discover_page.signal_uninstall_app().connect([this](const core::InstalledApp& app) {
        switch_tab("installed");
        m_installed_page.start_uninstallation(app);
    });

    m_discover_page.signal_update_app().connect([this](const core::UpdateItem& item) {
        switch_tab("updates");
        m_updates_page.start_single_update(item);
    });

    m_installed_page.signal_update_app().connect([this](const core::UpdateItem& item) {
        switch_tab("updates");
        m_updates_page.start_single_update(item);
    });

    set_child(m_stack);

    switch_tab("discover");
}

void MainWindow::on_search_clicked() {
    if (!m_search_entry.get_visible()) {
        m_search_entry.set_visible(true);
        m_search_btn.set_icon_name("window-close-symbolic");
        m_search_btn.set_tooltip_text("Fermer la recherche");
        m_search_entry.grab_focus();
    } else {
        close_search();
    }
}

void MainWindow::close_search() {
    m_search_entry.set_text("");
    m_search_entry.set_visible(false);
    m_search_btn.set_icon_name("system-search-symbolic");
    m_search_btn.set_tooltip_text("Rechercher");

    if (m_current_tab == "discover") {
        m_discover_page.clear_search();
    } else if (m_current_tab == "installed") {
        m_installed_page.set_search_filter("");
    }
}

void MainWindow::switch_tab(const std::string& tab_name) {
    m_current_tab = tab_name;
    m_stack.set_visible_child(tab_name);

    m_btn_discover.remove_css_class("active");
    m_btn_installed.remove_css_class("active");
    m_btn_updates.remove_css_class("active");

    if (tab_name == "discover") {
        m_btn_discover.add_css_class("active");
        m_search_btn.set_visible(true);
        m_search_entry.set_placeholder_text("Rechercher dans Découvrir...");
    } else if (tab_name == "installed") {
        m_btn_installed.add_css_class("active");
        m_search_btn.set_visible(true);
        m_search_entry.set_placeholder_text("Rechercher dans les installées...");
        m_installed_page.reload_apps();
        if (m_search_entry.get_visible()) {
            std::string query = m_search_entry.get_text();
            m_installed_page.set_search_filter(query);
        }
    } else if (tab_name == "updates") {
        m_btn_updates.add_css_class("active");
        m_search_btn.set_visible(false);
        m_search_entry.set_visible(false);
        close_search();
        m_updates_page.reload_updates();
    }
}

void MainWindow::on_about_clicked() {
    m_menu_popover.popdown();

    auto about = Gtk::make_managed<Gtk::AboutDialog>();
    about->set_transient_for(*this);
    about->set_modal(true);
    about->set_program_name("Blue Hub");
    about->set_version("2026.1.0");
    about->set_comments("Gestionnaire d'applications et logithèque pour Arrera Blue OS");
    about->set_logo_icon_name("blue-hub");
    about->set_copyright("© 2026 Arrera Software");
    about->present();
}

void MainWindow::on_install_rpm_clicked() {
    m_menu_popover.popdown();

    auto file_dialog = Gtk::FileDialog::create();
    file_dialog->set_title("Sélectionner un paquet RPM");

    auto filter = Gtk::FileFilter::create();
    filter->set_name("Paquets RPM (*.rpm)");
    filter->add_pattern("*.rpm");
    filter->add_mime_type("application/x-rpm");

    auto filters = Gio::ListStore<Gtk::FileFilter>::create();
    filters->append(filter);
    file_dialog->set_filters(filters);

    file_dialog->open(*this, [this, file_dialog](const Glib::RefPtr<Gio::AsyncResult>& res) {
        try {
            auto file = file_dialog->open_finish(res);
            if (file) {
                std::string path = file->get_path();
                if (!path.empty()) {
                    switch_tab("installed");
                    m_installed_page.start_local_installation(path, "rpm");
                }
            }
        } catch (...) {}
    });
}

void MainWindow::on_install_appimage_clicked() {
    m_menu_popover.popdown();

    auto file_dialog = Gtk::FileDialog::create();
    file_dialog->set_title("Sélectionner une application AppImage");

    auto filter = Gtk::FileFilter::create();
    filter->set_name("Applications AppImage (*.AppImage, *.appimage)");
    filter->add_pattern("*.AppImage");
    filter->add_pattern("*.appimage");

    auto filters = Gio::ListStore<Gtk::FileFilter>::create();
    filters->append(filter);
    file_dialog->set_filters(filters);

    file_dialog->open(*this, [this, file_dialog](const Glib::RefPtr<Gio::AsyncResult>& res) {
        try {
            auto file = file_dialog->open_finish(res);
            if (file) {
                std::string path = file->get_path();
                if (!path.empty()) {
                    std::string app_name = file->get_basename();
                    prompt_install_scope(path, "appimage", app_name, "");
                }
            }
        } catch (...) {}
    });
}

void MainWindow::on_preferences_clicked() {
    m_menu_popover.popdown();
    if (!m_preferences_modal) {
        m_preferences_modal = std::make_unique<PreferencesModal>(*this);
    }
    m_preferences_modal->show_preferences();
}

void MainWindow::on_install_archive_clicked() {
    m_menu_popover.popdown();

    auto file_dialog = Gtk::FileDialog::create();
    file_dialog->set_title("Sélectionner une archive d'application");

    auto filter = Gtk::FileFilter::create();
    filter->set_name("Archives (*.tar.gz, *.tar.xz, *.tar.bz2, *.tar, *.zip)");
    filter->add_pattern("*.tar.gz");
    filter->add_pattern("*.tar.xz");
    filter->add_pattern("*.tar.bz2");
    filter->add_pattern("*.tar");
    filter->add_pattern("*.tgz");
    filter->add_pattern("*.zip");

    auto filters = Gio::ListStore<Gtk::FileFilter>::create();
    filters->append(filter);
    file_dialog->set_filters(filters);

    file_dialog->open(*this, [this, file_dialog](const Glib::RefPtr<Gio::AsyncResult>& res) {
        try {
            auto file = file_dialog->open_finish(res);
            if (file) {
                std::string archive_path = file->get_path();
                if (!archive_path.empty()) {
                    handle_install_archive_file(archive_path);
                }
            }
        } catch (...) {}
    });
}

void MainWindow::handle_install_archive_file(const std::string& archive_path) {
    if (archive_path.empty()) return;

    std::string abs_path = std::filesystem::absolute(archive_path).string();
    std::filesystem::path p(abs_path);
    std::string archive_name = p.filename().string();

    // Analyse et extraction des icônes en arrière-plan pour ne PAS bloquer l'UI GTK
    std::thread([this, abs_path, archive_name]() {
        auto icons = core::AbpmService::extract_archive_icons(abs_path);

        Glib::signal_idle().connect_once([this, abs_path, archive_name, icons]() {
            if (icons.size() > 1) {
                show_archive_icon_dialog(abs_path, archive_name, icons);
            } else {
                std::string icon_path = icons.empty() ? "" : icons[0].local_path;
                prompt_install_scope(abs_path, "archive", archive_name, icon_path);
            }
        });
    }).detach();
}

void MainWindow::prompt_archive_action(const std::string& archive_path) {
    if (!std::filesystem::exists(archive_path)) return;

    std::string abs_path = std::filesystem::absolute(archive_path).string();
    std::filesystem::path p(abs_path);
    std::string filename = p.filename().string();

    auto dialog = Gtk::AlertDialog::create("Archive détectée : " + filename);
    dialog->set_detail("Souhaitez-vous installer cette application dans Blue Hub ou extraire son contenu dans le gestionnaire de fichiers Nautilus ?");
    dialog->set_buttons({"Installer l'application", "Extraire dans Nautilus", "Annuler"});
    dialog->set_default_button(0);
    dialog->set_cancel_button(2);

    dialog->choose(*this, [this, abs_path, dialog](const Glib::RefPtr<Gio::AsyncResult>& res) {
        try {
            int btn = dialog->choose_finish(res);
            if (btn == 0) {
                handle_install_archive_file(abs_path);
            } else if (btn == 1) {
                // Lancement de Nautilus en arrière-plan avec le fichier sélectionné
                std::thread([abs_path]() {
                    std::filesystem::path p(abs_path);
                    std::string parent_dir = p.parent_path().string();

                    // 1. Tenter d'ouvrir Nautilus en sélectionnant directement l'archive
                    std::string cmd = "nautilus --select " + Glib::shell_quote(abs_path) + " 2>/dev/null";
                    int ret = std::system(cmd.c_str());

                    // 2. Si échec, ouvrir le dossier parent dans Nautilus
                    if (ret != 0 && !parent_dir.empty()) {
                        std::string fallback = "nautilus " + Glib::shell_quote(parent_dir) + " 2>/dev/null";
                        int ret2 = std::system(fallback.c_str());
                        if (ret2 != 0) {
                            std::string xdg = "xdg-open " + Glib::shell_quote(parent_dir);
                            (void)std::system(xdg.c_str());
                        }
                    }
                }).detach();
            }
        } catch (...) {}
    });
}

void MainWindow::handle_open_file(const std::string& path) {
    std::string local_path = path;
    if (local_path.rfind("file://", 0) == 0) {
        try {
            local_path = Glib::filename_from_uri(local_path);
        } catch (...) {}
    }

    if (local_path.empty() || !std::filesystem::exists(local_path)) return;

    std::string abs_path = std::filesystem::absolute(local_path).string();
    std::filesystem::path p(abs_path);
    std::string ext = p.extension().string();
    for (auto& c : ext) c = std::tolower(static_cast<unsigned char>(c));

    std::string filename = p.filename().string();
    std::string lower_filename = filename;
    for (auto& c : lower_filename) c = std::tolower(static_cast<unsigned char>(c));

    if (ext == ".rpm") {
        switch_tab("installed");
        m_installed_page.start_local_installation(abs_path, "rpm");
    } else if (ext == ".appimage" || lower_filename.ends_with(".appimage")) {
        prompt_install_scope(abs_path, "appimage", filename, "");
    } else if (lower_filename.ends_with(".tar.gz") ||
               lower_filename.ends_with(".tar.xz") ||
               lower_filename.ends_with(".tar.bz2") ||
               lower_filename.ends_with(".tgz") ||
               lower_filename.ends_with(".tbz2") ||
               lower_filename.ends_with(".txz") ||
               ext == ".tar" ||
               ext == ".zip") {
        prompt_archive_action(abs_path);
    } else {
        g_warning("Type de fichier non supporté par Blue Hub : %s", abs_path.c_str());
    }
}

void MainWindow::show_archive_icon_dialog(const std::string& archive_path, 
                                         const std::string& archive_name, 
                                         const std::vector<core::ArchiveIcon>& icons) {
    auto dialog = new Gtk::Window();
    dialog->set_title("Sélection de l'icône - " + archive_name);
    dialog->set_transient_for(*this);
    dialog->set_modal(true);
    dialog->set_default_size(480, 360);

    auto root = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 16);
    root->set_margin(20);

    auto lbl_title = Gtk::make_managed<Gtk::Label>("Plusieurs icônes ont été trouvées dans l'archive.");
    lbl_title->add_css_class("title-3");
    root->append(*lbl_title);

    auto lbl_sub = Gtk::make_managed<Gtk::Label>("Cliquez sur l'icône représentative de votre application :");
    lbl_sub->add_css_class("dim-label");
    root->append(*lbl_sub);

    auto scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
    scroll->set_vexpand(true);

    auto grid = Gtk::make_managed<Gtk::Grid>();
    grid->set_row_spacing(12);
    grid->set_column_spacing(12);
    grid->set_halign(Gtk::Align::CENTER);

    int idx = 0;
    for (const auto& icon_item : icons) {
        auto btn = Gtk::make_managed<Gtk::Button>();
        btn->add_css_class("app-card");
        btn->set_cursor("pointer");

        auto box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
        box->set_margin(12);
        box->set_halign(Gtk::Align::CENTER);

        auto img = Gtk::make_managed<Gtk::Image>(icon_item.local_path);
        img->set_pixel_size(48);
        box->append(*img);

        auto lbl = Gtk::make_managed<Gtk::Label>(icon_item.name);
        lbl->set_ellipsize(Pango::EllipsizeMode::END);
        lbl->set_max_width_chars(15);
        box->append(*lbl);

        btn->set_child(*box);

        std::string chosen_icon = icon_item.local_path;
        btn->signal_clicked().connect([this, dialog, archive_path, archive_name, chosen_icon]() {
            dialog->close();
            delete dialog;
            prompt_install_scope(archive_path, "archive", archive_name, chosen_icon);
        });

        grid->attach(*btn, idx % 3, idx / 3);
        idx++;
    }

    scroll->set_child(*grid);
    root->append(*scroll);

    auto btn_cancel = Gtk::make_managed<Gtk::Button>("Utiliser l'icône par défaut");
    btn_cancel->add_css_class("pill");
    btn_cancel->set_halign(Gtk::Align::CENTER);
    btn_cancel->signal_clicked().connect([this, dialog, archive_path, archive_name]() {
        dialog->close();
        delete dialog;
        prompt_install_scope(archive_path, "archive", archive_name, "");
    });
    root->append(*btn_cancel);

    dialog->set_child(*root);
    dialog->present();
}

void MainWindow::prompt_install_scope(const std::string& file_path, 
                                     const std::string& type, 
                                     const std::string& app_name, 
                                     const std::string& icon_path) {
    if (!core::AbpmService::is_current_user_admin()) {
        switch_tab("installed");
        m_installed_page.start_local_installation(file_path, type, icon_path, false);
        return;
    }

    auto dialog = Gtk::AlertDialog::create("Type d'installation pour " + app_name);
    dialog->set_detail("Vous disposez des privilèges administrateur.\nSouhaitez-vous installer cette application uniquement pour votre compte ou pour l'ensemble du système ?");
    dialog->set_buttons({"Pour moi uniquement", "Pour tout le système", "Annuler"});
    dialog->set_default_button(0);
    dialog->set_cancel_button(2);

    dialog->choose(*this, [this, file_path, type, icon_path, dialog](const Glib::RefPtr<Gio::AsyncResult>& res) {
        try {
            int btn = dialog->choose_finish(res);
            if (btn == 0) {
                switch_tab("installed");
                m_installed_page.start_local_installation(file_path, type, icon_path, false);
            } else if (btn == 1) {
                switch_tab("installed");
                m_installed_page.start_local_installation(file_path, type, icon_path, true);
            }
        } catch (...) {}
    });
}

} // namespace bluehub::ui