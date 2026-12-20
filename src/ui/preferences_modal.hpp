#pragma once

#include <functional>
#include <gtkmm.h>
#include <memory>
#include <string>
#include <vector>
#include "core/abpm_service.hpp"

namespace bluehub::ui {

class PreferencesModal : public Gtk::Window {
public:
    explicit PreferencesModal(Gtk::Window& parent);
    void show_preferences();

private:
    // Dépôts : la tâche tourne en arrière-plan, puis la liste est toujours relue
    void reload_data();
    void run_repo_task(const std::function<std::string()>& task);
    void change_repo(const std::string& repo_id, bool enabled);
    void show_repos();
    void on_add_repo_clicked();

    // Réglages des mises à jour automatiques, lus et modifiés en arrière-plan
    void refresh_auto_update();
    void change_auto_update(const std::string& key, const std::string& value);
    void run_auto_update_task(const std::function<std::string()>& task);
    void show_auto_update(const core::AutoUpdateSettings& settings, const std::string& error);
    Gtk::Box* create_repo_card(const core::RepoInfo& repo);

    Gtk::Box m_root_box{Gtk::Orientation::VERTICAL, 14};
    Gtk::ScrolledWindow m_scrolled_window;
    Gtk::Box m_content_box{Gtk::Orientation::VERTICAL, 18};

    // Barre supérieure avec bouton fermer
    Gtk::Box m_top_bar{Gtk::Orientation::HORIZONTAL};
    Gtk::Button m_btn_close;

    // En-tête de la modale
    Gtk::Box m_header_box{Gtk::Orientation::VERTICAL, 4};
    Gtk::Label m_title_label{"Préférences"};
    Gtk::Label m_subtitle_label{"Paramètres de maintenance et dépôts logiciels de votre système"};

    // Section 1 : Mises à jour automatiques
    Gtk::Box m_auto_update_section{Gtk::Orientation::VERTICAL, 8};
    Gtk::Label m_auto_update_title{"Mises à jour du système"};
    Gtk::Box m_auto_update_card{Gtk::Orientation::HORIZONTAL, 14};
    Gtk::DropDown m_frequency_dropdown;
    Gtk::Switch m_switch_auto_update;
    Gtk::Label m_auto_update_error;

    // Section 2 : Dépôts système de base (Protégés)
    Gtk::Box m_protected_section{Gtk::Orientation::VERTICAL, 8};
    Gtk::Label m_protected_title{"Dépôts système de base (Protégés)"};
    Gtk::Label m_protected_subtitle{"Ces dépôts constituent le socle d'Arrera Blue OS et ne peuvent pas être désactivés."};
    Gtk::Grid m_protected_grid;

    // Section 3 : Dépôts logiciels additionnels / tiers
    Gtk::Box m_repos_section{Gtk::Orientation::VERTICAL, 10};
    Gtk::Box m_repos_header_row{Gtk::Orientation::HORIZONTAL, 12};
    Gtk::Label m_repos_title{"Dépôts logiciels tiers"};
    Gtk::Button m_btn_add_repo{"Ajouter un dépôt"};
    Gtk::Label m_repos_error;
    Gtk::Grid m_repos_grid;

    // Section 4 : Dépôts de test (placés tout en bas)
    Gtk::Box m_testing_section{Gtk::Orientation::VERTICAL, 10};
    Gtk::Label m_testing_title{"Dépôts de test et expérimentaux"};
    Gtk::Label m_testing_warning{"Attention : Ces dépôts contiennent des paquets en phase de test pouvant compromettre la stabilité de votre système."};
    Gtk::Grid m_testing_grid;

    std::vector<core::RepoInfo> m_repos;
    int m_repo_tasks{0}; // tâches en cours sur les dépôts
    bool m_is_updating_ui{false};
    // Détruit avec la fenêtre : une tâche qui se termine après ne touche plus à rien
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
};

} // namespace bluehub::ui