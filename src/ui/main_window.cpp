#include "main_window.hpp"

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

    // 3. Bouton Recherche Loupe (haut droite)
    m_search_btn.set_icon_name("system-search-symbolic");
    m_search_btn.add_css_class("flat");
    m_header_bar.pack_end(m_search_btn);

    set_titlebar(m_header_bar);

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

    switch_tab("discover");

    set_child(m_stack);
}

void MainWindow::switch_tab(const std::string& tab_name) {
    m_stack.set_visible_child(tab_name);

    m_btn_discover.remove_css_class("active");
    m_btn_installed.remove_css_class("active");
    m_btn_updates.remove_css_class("active");

    if (tab_name == "discover") {
        m_btn_discover.add_css_class("active");
    } else if (tab_name == "installed") {
        m_btn_installed.add_css_class("active");
        m_installed_page.reload_apps();
    } else if (tab_name == "updates") {
        m_btn_updates.add_css_class("active");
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
                if (archive_path.empty()) return;

                std::string archive_name = file->get_basename();

                // Analyse et extraction des icônes contenues dans l'archive
                auto icons = core::AbpmService::extract_archive_icons(archive_path);

                if (icons.size() > 1) {
                    // Plusieurs icônes trouvées : demande à l'utilisateur via une fenêtre visuelle
                    show_archive_icon_dialog(archive_path, archive_name, icons);
                } else {
                    // 0 ou 1 icône trouvée : sélection directe
                    std::string icon_path = icons.empty() ? "" : icons[0].local_path;
                    prompt_install_scope(archive_path, "archive", archive_name, icon_path);
                }
            }
        } catch (...) {}
    });
}

void MainWindow::show_archive_icon_dialog(const std::string& archive_path, 
                                         const std::string& archive_name, 
                                         const std::vector<core::ArchiveIcon>& icons) {
    auto dialog = new Gtk::Window();
    dialog->set_transient_for(*this);
    dialog->set_modal(true);
    dialog->set_title("Choisir l'icône de l'application");
    dialog->set_default_size(440, 360);

    auto root = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 16);
    root->set_margin(24);

    auto title = Gtk::make_managed<Gtk::Label>("Plusieurs icônes ont été trouvées dans l'archive :");
    title->add_css_class("title-4");
    title->set_wrap(true);
    title->set_halign(Gtk::Align::START);
    root->append(*title);

    auto subtitle = Gtk::make_managed<Gtk::Label>("Cliquez sur celle que vous souhaitez utiliser pour " + archive_name);
    subtitle->add_css_class("dim-label");
    subtitle->set_wrap(true);
    subtitle->set_halign(Gtk::Align::START);
    root->append(*subtitle);

    auto scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
    scroll->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    scroll->set_vexpand(true);

    auto grid = Gtk::make_managed<Gtk::Grid>();
    grid->set_column_spacing(12);
    grid->set_row_spacing(12);
    grid->set_column_homogeneous(true);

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