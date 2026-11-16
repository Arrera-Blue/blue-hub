#pragma once

#include <gtkmm.h>
#include <memory>
#include <string>
#include <vector>
#include "discover_page.hpp"
#include "installed_page.hpp"
#include "updates_page.hpp"
#include "preferences_modal.hpp"

namespace bluehub::ui {

class MainWindow : public Gtk::ApplicationWindow {
public:
    MainWindow();

    // Gestion de l'ouverture d'un fichier externe (RPM, AppImage, Archive)
    void handle_open_file(const std::string& path);

private:
    void on_about_clicked();
    void on_install_archive_clicked();
    void on_install_appimage_clicked();
    void on_install_rpm_clicked();
    void on_preferences_clicked();
    void on_search_clicked();
    void close_search();

    void switch_tab(const std::string& tab_name);

    void prompt_install_scope(const std::string& file_path, 
                              const std::string& type, 
                              const std::string& app_name, 
                              const std::string& icon_path);

    void show_archive_icon_dialog(const std::string& archive_path, 
                                  const std::string& archive_name, 
                                  const std::vector<core::ArchiveIcon>& icons);

    void handle_install_archive_file(const std::string& archive_path);
    void prompt_archive_action(const std::string& archive_path);

    // Barre de titre / HeaderBar
    Gtk::HeaderBar m_header_bar;

    // Menu déroulant Chevron (haut gauche)
    Gtk::MenuButton m_menu_btn;
    Gtk::Popover m_menu_popover;
    Gtk::Box m_menu_box{Gtk::Orientation::VERTICAL, 8};
    Gtk::Button m_btn_install_archive{"Installer depuis une archive"};
    Gtk::Button m_btn_install_appimage{"Installer depuis une APPIMAGE"};
    Gtk::Button m_btn_install_rpm{"Installer depuis un RPM"};
    Gtk::Button m_btn_preferences{"Préférences"};
    Gtk::Button m_btn_about{"A Propos"};

    // Sélecteur d'onglets central
    Gtk::Box m_nav_switcher{Gtk::Orientation::HORIZONTAL, 4};
    Gtk::Button m_btn_discover{"Découvrir"};
    Gtk::Button m_btn_installed{"Installer"};
    Gtk::Button m_btn_updates{"Mise à jour"};

    // Recherche dans l'en-tête (haut droite)
    Gtk::SearchEntry m_search_entry;
    Gtk::Button m_search_btn;
    std::string m_current_tab{"discover"};

    // Conteneur Stack & les 3 pages complètes
    Gtk::Stack m_stack;
    DiscoverPage m_discover_page;
    InstalledPage m_installed_page;
    UpdatesPage m_updates_page;

    // Modale des préférences
    std::unique_ptr<PreferencesModal> m_preferences_modal;
};

} // namespace bluehub::ui