#include "preferences_modal.hpp"
#include <adwaita.h>
#include <filesystem>
#include <algorithm>
#include <thread>

namespace bluehub::ui {

namespace {

// Même ordre que la liste affichée
const std::vector<std::string> FREQUENCIES = {"daily", "weekly", "monthly"};
const std::vector<Glib::ustring> FREQUENCY_LABELS = {"Tous les jours", "Toutes les semaines", "Tous les mois"};

std::string trim(const std::string& text) {
    const auto start = text.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    return text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
}

// Chemin complet d'un fichier .repo local : pkexec change de dossier avant de lancer abpm
std::string resolve_repo_file(const std::string& value) {
    const std::string path = value.rfind("~/", 0) == 0 ? Glib::get_home_dir() + value.substr(1) : value;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return value;
    const auto full_path = std::filesystem::absolute(path, ec);
    return ec ? value : full_path.string();
}

} // anonymous namespace

PreferencesModal::PreferencesModal(Gtk::Window& parent) {
    set_transient_for(parent);
    set_modal(true);
    set_default_size(840, 680);
    set_resizable(false);
    set_decorated(false);

    add_css_class("app-details-window");
    m_root_box.add_css_class("app-details-modal");

    auto sm = adw_style_manager_get_default();
    if (sm && adw_style_manager_get_dark(sm)) {
        add_css_class("dark");
    }

    // 1. Bouton fermer [✕]
    m_top_bar.set_margin_start(24);
    m_top_bar.set_margin_end(24);
    m_top_bar.set_margin_top(18);
    m_btn_close.set_halign(Gtk::Align::START);
    m_btn_close.set_icon_name("window-close-symbolic");
    m_btn_close.add_css_class("modal-close-btn");
    m_btn_close.set_cursor("pointer");
    m_btn_close.signal_clicked().connect([this]() { hide(); });
    m_top_bar.append(m_btn_close);
    m_root_box.append(m_top_bar);

    // 2. En-tête
    m_header_box.set_margin_start(24);
    m_header_box.set_margin_end(24);
    m_header_box.set_margin_bottom(10);

    m_title_label.add_css_class("pref-modal-title");
    m_title_label.set_halign(Gtk::Align::START);

    m_subtitle_label.add_css_class("pref-modal-subtitle");
    m_subtitle_label.set_halign(Gtk::Align::START);

    m_header_box.append(m_title_label);
    m_header_box.append(m_subtitle_label);
    m_root_box.append(m_header_box);

    // 3. Contenu défilable
    m_content_box.set_margin_start(24);
    m_content_box.set_margin_end(32);
    m_content_box.set_margin_bottom(24);

    // Section Mises à jour automatiques
    m_auto_update_title.add_css_class("pref-section-title");
    m_auto_update_title.set_halign(Gtk::Align::START);
    m_auto_update_section.append(m_auto_update_title);

    m_auto_update_card.add_css_class("app-card");
    m_auto_update_card.add_css_class("pref-card");

    auto update_icon = Gtk::make_managed<Gtk::Image>();
    update_icon->set_from_icon_name("software-update-available-symbolic");
    update_icon->set_pixel_size(36);
    update_icon->set_valign(Gtk::Align::CENTER);
    m_auto_update_card.append(*update_icon);

    auto update_text_box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);
    update_text_box->set_hexpand(true);
    update_text_box->set_valign(Gtk::Align::CENTER);

    auto update_lbl = Gtk::make_managed<Gtk::Label>("Mises à jour automatiques");
    update_lbl->add_css_class("pref-card-title");
    update_lbl->set_halign(Gtk::Align::START);

    auto update_desc = Gtk::make_managed<Gtk::Label>("Rechercher et appliquer automatiquement les correctifs et nouvelles versions en arrière-plan.");
    update_desc->add_css_class("pref-card-subtitle");
    update_desc->set_halign(Gtk::Align::START);
    update_desc->set_wrap(true);

    update_text_box->append(*update_lbl);
    update_text_box->append(*update_desc);
    m_auto_update_card.append(*update_text_box);

    m_switch_auto_update.set_valign(Gtk::Align::CENTER);
    m_switch_auto_update.set_cursor("pointer");
    m_switch_auto_update.set_sensitive(false); // jusqu'à la lecture du réglage
    m_switch_auto_update.property_active().signal_changed().connect([this]() {
        if (!m_is_updating_ui) {
            change_auto_update("auto-update", m_switch_auto_update.get_active() ? "true" : "false");
        }
    });

    m_frequency_dropdown.set_model(Gtk::StringList::create(FREQUENCY_LABELS));
    m_frequency_dropdown.set_valign(Gtk::Align::CENTER);
    m_frequency_dropdown.set_tooltip_text("Fréquence des mises à jour automatiques");
    m_frequency_dropdown.set_sensitive(false);
    m_frequency_dropdown.property_selected().signal_changed().connect([this]() {
        const auto index = m_frequency_dropdown.get_selected();
        if (!m_is_updating_ui && index < FREQUENCIES.size()) {
            change_auto_update("auto-update-frequency", FREQUENCIES[index]);
        }
    });

    m_auto_update_card.append(m_frequency_dropdown);
    m_auto_update_card.append(m_switch_auto_update);
    m_auto_update_section.append(m_auto_update_card);

    m_auto_update_error.add_css_class("pref-warning-banner");
    m_auto_update_error.set_halign(Gtk::Align::FILL);
    m_auto_update_error.set_wrap(true);
    m_auto_update_error.set_visible(false);
    m_auto_update_section.append(m_auto_update_error);
    m_content_box.append(m_auto_update_section);

    // Section 2 : Dépôts logiciels tiers (placée en premier)
    m_repos_header_row.set_margin_top(14);
    m_repos_title.add_css_class("pref-section-title");
    m_repos_title.set_halign(Gtk::Align::START);
    m_repos_title.set_hexpand(true);

    m_btn_add_repo.add_css_class("btn-add-repo");
    m_btn_add_repo.set_cursor("pointer");
    m_btn_add_repo.set_valign(Gtk::Align::CENTER);
    m_btn_add_repo.signal_clicked().connect(sigc::mem_fun(*this, &PreferencesModal::on_add_repo_clicked));

    m_repos_header_row.append(m_repos_title);
    m_repos_header_row.append(m_btn_add_repo);
    m_repos_section.append(m_repos_header_row);

    m_repos_error.add_css_class("pref-warning-banner");
    m_repos_error.set_halign(Gtk::Align::FILL);
    m_repos_error.set_wrap(true);
    m_repos_error.set_visible(false);
    m_repos_section.append(m_repos_error);

    m_repos_grid.set_column_spacing(12);
    m_repos_grid.set_row_spacing(12);
    m_repos_grid.set_column_homogeneous(true);
    m_repos_section.append(m_repos_grid);
    m_content_box.append(m_repos_section);

    // Section 3 : Dépôts système de base (Protégés)
    m_protected_section.set_margin_top(16);
    m_protected_title.add_css_class("pref-section-title");
    m_protected_title.set_halign(Gtk::Align::START);

    m_protected_subtitle.add_css_class("pref-section-subtitle");
    m_protected_subtitle.set_halign(Gtk::Align::START);
    m_protected_subtitle.set_wrap(true);

    m_protected_grid.set_column_spacing(12);
    m_protected_grid.set_row_spacing(12);
    m_protected_grid.set_column_homogeneous(true);

    m_protected_section.append(m_protected_title);
    m_protected_section.append(m_protected_subtitle);
    m_protected_section.append(m_protected_grid);
    m_content_box.append(m_protected_section);

    // Section 4 : Dépôts de test (placés tout en bas)
    m_testing_section.set_margin_top(16);
    m_testing_title.add_css_class("pref-section-title");
    m_testing_title.set_halign(Gtk::Align::START);

    m_testing_warning.add_css_class("pref-warning-banner");
    m_testing_warning.set_halign(Gtk::Align::FILL);
    m_testing_warning.set_wrap(true);

    m_testing_grid.set_column_spacing(12);
    m_testing_grid.set_row_spacing(12);
    m_testing_grid.set_column_homogeneous(true);

    m_testing_section.append(m_testing_title);
    m_testing_section.append(m_testing_warning);
    m_testing_section.append(m_testing_grid);
    m_content_box.append(m_testing_section);

    m_scrolled_window.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    m_scrolled_window.set_vexpand(true);
    m_scrolled_window.set_child(m_content_box);
    m_root_box.append(m_scrolled_window);

    set_child(m_root_box);
}

void PreferencesModal::show_preferences() {
    auto sm = adw_style_manager_get_default();
    if (sm && adw_style_manager_get_dark(sm)) {
        add_css_class("dark");
    } else {
        remove_css_class("dark");
    }
    refresh_auto_update();
    reload_data();
    present();
}

void PreferencesModal::refresh_auto_update() {
    run_auto_update_task([]() { return std::string(); });
}

void PreferencesModal::change_auto_update(const std::string& key, const std::string& value) {
    run_auto_update_task([key, value]() { return core::AbpmService::set_auto_update_setting(key, value); });
}

void PreferencesModal::run_auto_update_task(const std::function<std::string()>& task) {
    m_switch_auto_update.set_sensitive(false);
    m_frequency_dropdown.set_sensitive(false);

    std::weak_ptr<bool> alive = m_alive;
    std::thread([this, alive, task]() {
        const std::string error = task();
        // Relire dans tous les cas : l'écran montre toujours l'état réel du système
        const auto settings = core::AbpmService::get_auto_update_settings();
        Glib::signal_idle().connect_once([this, alive, settings, error]() {
            if (!alive.expired()) show_auto_update(settings, error);
        });
    }).detach();
}

void PreferencesModal::show_auto_update(const core::AutoUpdateSettings& settings, const std::string& error) {
    m_is_updating_ui = true;
    m_switch_auto_update.set_active(settings.enabled);
    const auto it = std::find(FREQUENCIES.begin(), FREQUENCIES.end(), settings.frequency);
    if (it != FREQUENCIES.end()) {
        m_frequency_dropdown.set_selected(static_cast<guint>(it - FREQUENCIES.begin()));
    }
    m_is_updating_ui = false;

    m_switch_auto_update.set_sensitive(settings.available);
    m_frequency_dropdown.set_sensitive(settings.available && settings.enabled);

    const std::string message = !settings.available
        ? "Réglage indisponible : abpm 2026.1.12 ou plus récent est nécessaire." : error;
    m_auto_update_error.set_text(message);
    m_auto_update_error.set_visible(!message.empty());
}

void PreferencesModal::reload_data() {
    run_repo_task([]() { return std::string(); });
}

void PreferencesModal::change_repo(const std::string& repo_id, bool enabled) {
    run_repo_task([repo_id, enabled]() { return core::AbpmService::set_repo_enabled(repo_id, enabled); });
}

void PreferencesModal::run_repo_task(const std::function<std::string()>& task) {
    ++m_repo_tasks;
    for (auto* section : {&m_repos_section, &m_protected_section, &m_testing_section}) {
        section->set_sensitive(false);
    }

    std::weak_ptr<bool> alive = m_alive;
    std::thread([this, alive, task]() {
        std::string error = task();
        // Relire dans tous les cas : les interrupteurs montrent toujours l'état réel du système
        const auto repos = core::AbpmService::get_repositories();
        if (error.empty() && repos.empty()) error = "La liste des dépôts n'a pas pu être lue avec abpm.";
        Glib::signal_idle().connect_once([this, alive, repos, error]() {
            if (alive.expired()) return;
            if (!repos.empty()) m_repos = repos;
            show_repos();
            m_repos_error.set_text(error);
            m_repos_error.set_visible(!error.empty());
            if (--m_repo_tasks > 0) return;
            for (auto* section : {&m_repos_section, &m_protected_section, &m_testing_section}) {
                section->set_sensitive(true);
            }
        });
    }).detach();
}

void PreferencesModal::show_repos() {
    // Vider les grilles
    while (auto child = m_protected_grid.get_first_child()) {
        m_protected_grid.remove(*child);
    }
    while (auto child = m_repos_grid.get_first_child()) {
        m_repos_grid.remove(*child);
    }
    while (auto child = m_testing_grid.get_first_child()) {
        m_testing_grid.remove(*child);
    }

    std::vector<core::RepoInfo> protected_repos;
    std::vector<core::RepoInfo> normal_repos;
    std::vector<core::RepoInfo> testing_repos;

    for (const auto& repo : m_repos) {
        if (repo.is_protected) {
            protected_repos.push_back(repo);
        } else if (repo.is_testing) {
            testing_repos.push_back(repo);
        } else {
            normal_repos.push_back(repo);
        }
    }

    // 1. Dépôts système protégés
    int prot_idx = 0;
    for (const auto& repo : protected_repos) {
        auto card = create_repo_card(repo);
        m_protected_grid.attach(*card, prot_idx % 2, prot_idx / 2);
        prot_idx++;
    }
    m_protected_section.set_visible(!protected_repos.empty());

    // 2. Dépôts tiers modifiables
    int norm_idx = 0;
    for (const auto& repo : normal_repos) {
        auto card = create_repo_card(repo);
        m_repos_grid.attach(*card, norm_idx % 2, norm_idx / 2);
        norm_idx++;
    }

    // 3. Dépôts de test
    int test_idx = 0;
    for (const auto& repo : testing_repos) {
        auto card = create_repo_card(repo);
        m_testing_grid.attach(*card, test_idx % 2, test_idx / 2);
        test_idx++;
    }
    m_testing_section.set_visible(!testing_repos.empty());
}

Gtk::Box* PreferencesModal::create_repo_card(const core::RepoInfo& repo) {
    auto card = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
    card->add_css_class("app-card");
    card->add_css_class("pref-card");

    // 1. Icône du dépôt
    auto icon_img = Gtk::make_managed<Gtk::Image>();
    icon_img->set_pixel_size(36);
    icon_img->set_valign(Gtk::Align::CENTER);

    std::string lower = repo.id;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);

    if (repo.type == "flatpak") {
        icon_img->set_from_icon_name("software-properties-symbolic");
    } else if (lower.find("copr-arrera-blue") != std::string::npos || lower.find("arrera") != std::string::npos) {
        icon_img->set_from_icon_name("blue-hub");
    } else {
        icon_img->set_from_icon_name("package-x-generic");
    }
    card->append(*icon_img);

    // 2. Nom, URL et Badges
    auto text_box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
    text_box->set_hexpand(true);
    text_box->set_valign(Gtk::Align::CENTER);

    auto name_lbl = Gtk::make_managed<Gtk::Label>(repo.name);
    name_lbl->add_css_class("pref-card-title");
    name_lbl->set_halign(Gtk::Align::START);
    name_lbl->set_ellipsize(Pango::EllipsizeMode::END);
    text_box->append(*name_lbl);

    auto badges_box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 6);

    auto badge_type = Gtk::make_managed<Gtk::Label>(repo.type == "flatpak" ? "FLATPAK" : "RPM");
    badge_type->add_css_class("badge-source");
    badge_type->add_css_class(repo.type == "flatpak" ? "badge-flatpak" : "badge-dnf");
    badges_box->append(*badge_type);

    if (lower.find("copr") != std::string::npos) {
        auto badge_copr = Gtk::make_managed<Gtk::Label>("COPR");
        badge_copr->add_css_class("badge-source");
        badge_copr->add_css_class("badge-appimage");
        badges_box->append(*badge_copr);
    }

    if (repo.is_protected) {
        auto badge_prot = Gtk::make_managed<Gtk::Label>("PROTÉGÉ");
        badge_prot->add_css_class("badge-protected");
        badges_box->append(*badge_prot);
    }

    if (repo.is_testing) {
        auto badge_test = Gtk::make_managed<Gtk::Label>("TEST");
        badge_test->add_css_class("badge-testing");
        badges_box->append(*badge_test);
    }
    text_box->append(*badges_box);

    if (!repo.url.empty()) {
        auto url_lbl = Gtk::make_managed<Gtk::Label>(repo.url);
        url_lbl->add_css_class("pref-card-subtitle");
        url_lbl->set_halign(Gtk::Align::START);
        url_lbl->set_ellipsize(Pango::EllipsizeMode::END);
        text_box->append(*url_lbl);
    }

    card->append(*text_box);

    // 3. Interrupteur d'activation / désactivation
    auto sw = Gtk::make_managed<Gtk::Switch>();
    sw->set_valign(Gtk::Align::CENTER);

    sw->set_active(repo.enabled);

    if (repo.is_protected && repo.enabled) {
        sw->set_sensitive(false);
        sw->set_tooltip_text("Ce dépôt système fait partie du socle d'Arrera Blue OS et ne peut pas être désactivé.");
    } else {
        sw->set_cursor("pointer");
        const std::string repo_id = repo.id;
        const bool is_testing = repo.is_testing;

        sw->property_active().signal_changed().connect([this, sw, repo_id, is_testing]() {
            const bool enabled = sw->get_active();
            if (!enabled || !is_testing) {
                change_repo(repo_id, enabled);
                return;
            }

            // Avertissement de sécurité avant d'activer un dépôt de test
            auto dialog = Gtk::AlertDialog::create("Activer le dépôt de test ?");
            dialog->set_detail("Attention : Les dépôts de test contiennent des logiciels expérimentaux non stabilisés.\n"
                               "Leur activation peut introduire des régressions ou compromettre la stabilité du système.\n\n"
                               "Souhaitez-vous vraiment l'activer ?");
            dialog->set_buttons({"Annuler", "Activer malgré les risques"});
            dialog->set_cancel_button(0);
            dialog->set_default_button(0);

            dialog->choose(*this, [this, repo_id, dialog](const Glib::RefPtr<Gio::AsyncResult>& res) {
                int button = 0;
                try {
                    button = dialog->choose_finish(res);
                } catch (...) {}
                if (button == 1) {
                    change_repo(repo_id, true);
                } else {
                    show_repos(); // remet l'interrupteur dans son état réel
                }
            });
        });
    }

    card->append(*sw);
    return card;
}

void PreferencesModal::on_add_repo_clicked() {
    auto dialog = new Gtk::Window();
    dialog->set_transient_for(*this);
    dialog->set_modal(true);
    dialog->set_default_size(520, -1);
    dialog->set_resizable(false);
    dialog->set_decorated(false); // Pas de barre de fenêtre système en double
    dialog->add_css_class("app-details-window");

    auto sm = adw_style_manager_get_default();
    if (sm && adw_style_manager_get_dark(sm)) {
        dialog->add_css_class("dark");
    }

    // Gestion propre de la destruction après fermeture
    dialog->signal_close_request().connect([dialog]() {
        Glib::signal_idle().connect_once([dialog]() {
            delete dialog;
        });
        return false;
    }, false);

    // Conteneur racine sans marges externes pour épouser parfaitement les bords de la fenêtre
    auto root = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    root->add_css_class("app-details-modal");

    // Conteneur interne avec les marges pour espacer le contenu
    auto inner = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 16);
    inner->set_margin_start(24);
    inner->set_margin_end(24);
    inner->set_margin_top(20);
    inner->set_margin_bottom(24);
    root->append(*inner);

    // 1. En-tête : Titre sur la gauche et bouton fermer [✕] sur la droite
    auto header_box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);

    auto title = Gtk::make_managed<Gtk::Label>("Ajouter un dépôt logiciel");
    title->add_css_class("pref-modal-title");
    title->set_halign(Gtk::Align::START);
    title->set_hexpand(true);
    header_box->append(*title);

    auto btn_close = Gtk::make_managed<Gtk::Button>();
    btn_close->set_icon_name("window-close-symbolic");
    btn_close->add_css_class("modal-close-btn");
    btn_close->set_cursor("pointer");
    btn_close->set_valign(Gtk::Align::CENTER);
    btn_close->signal_clicked().connect([dialog]() {
        dialog->close();
    });
    header_box->append(*btn_close);
    inner->append(*header_box);

    // 2. Sélecteur : Dépôt Fedora Copr / Dépôt RPM classique (.repo)
    auto switcher_box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 6);
    switcher_box->add_css_class("nav-switcher");
    switcher_box->set_halign(Gtk::Align::START);

    auto btn_type_copr = Gtk::make_managed<Gtk::Button>("Dépôt Fedora Copr");
    btn_type_copr->add_css_class("nav-pill");
    btn_type_copr->set_cursor("pointer");

    auto btn_type_rpm = Gtk::make_managed<Gtk::Button>("Dépôt RPM classique (.repo)");
    btn_type_rpm->add_css_class("nav-pill");
    btn_type_rpm->set_cursor("pointer");

    switcher_box->append(*btn_type_copr);
    switcher_box->append(*btn_type_rpm);
    inner->append(*switcher_box);

    auto is_copr = std::make_shared<bool>(true);

    // 3. Description explicative (sans balise <br/> non supportée par Pango !)
    auto desc_label = Gtk::make_managed<Gtk::Label>();
    desc_label->add_css_class("pref-modal-subtitle");
    desc_label->set_halign(Gtk::Align::START);
    desc_label->set_wrap(true);
    inner->append(*desc_label);

    // 4. Champ de saisie
    auto entry = Gtk::make_managed<Gtk::Entry>();
    entry->add_css_class("header-search-entry");
    inner->append(*entry);

    auto update_view = [btn_type_copr, btn_type_rpm, desc_label, entry, is_copr]() {
        if (*is_copr) {
            btn_type_copr->add_css_class("active");
            btn_type_rpm->remove_css_class("active");
            desc_label->set_markup("Entrez le projet Copr au format <b>propriétaire/projet</b> (ex: <i>sentriz/clipcat</i>).\nLa version adaptée à votre système est choisie automatiquement.");
            entry->set_placeholder_text("propriétaire/projet (ex: arrera-software/blue-hub)");
        } else {
            btn_type_rpm->add_css_class("active");
            btn_type_copr->remove_css_class("active");
            desc_label->set_markup("Entrez l'URL d'un fichier <b>.repo</b> distant ou son chemin d'accès local sur votre disque.");
            entry->set_placeholder_text("https://example.com/fedora/mon-depot.repo");
        }
    };

    btn_type_copr->signal_clicked().connect([is_copr, update_view]() {
        if (!*is_copr) {
            *is_copr = true;
            update_view();
        }
    });

    btn_type_rpm->signal_clicked().connect([is_copr, update_view]() {
        if (*is_copr) {
            *is_copr = false;
            update_view();
        }
    });

    // Initialisation cohérente de la vue
    update_view();

    // 5. Boutons d'action
    auto btn_box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
    btn_box->set_halign(Gtk::Align::END);
    btn_box->set_margin_top(8);

    auto btn_cancel = Gtk::make_managed<Gtk::Button>("Annuler");
    btn_cancel->add_css_class("pill");
    btn_cancel->set_cursor("pointer");
    btn_cancel->signal_clicked().connect([dialog]() {
        dialog->close();
    });

    auto btn_confirm = Gtk::make_managed<Gtk::Button>("Ajouter le dépôt");
    btn_confirm->add_css_class("pill");
    btn_confirm->add_css_class("suggested-action");
    btn_confirm->set_cursor("pointer");

    auto on_confirm_action = [this, dialog, entry, is_copr]() {
        const std::string value = trim(entry->get_text());
        if (value.empty()) return;
        if (*is_copr && value.find('/') == std::string::npos) {
            entry->add_css_class("error");
            entry->set_tooltip_text("Format attendu : propriétaire/projet");
            return;
        }
        const std::string target = *is_copr ? value : resolve_repo_file(value);
        run_repo_task([target]() { return core::AbpmService::add_repo(target); });
        dialog->close();
    };

    btn_confirm->signal_clicked().connect(on_confirm_action);
    entry->signal_activate().connect(on_confirm_action);

    btn_box->append(*btn_cancel);
    btn_box->append(*btn_confirm);
    inner->append(*btn_box);

    dialog->set_child(*root);
    dialog->present();
}

} // namespace bluehub::ui