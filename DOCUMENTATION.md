# Documentation Technique - Blue Hub (v2026.2.6)

Ce document détaille l'architecture logicielle, les flux de données, le modèle asynchrone et les contrats d'interfaçage entre **Blue Hub** et le moteur système **abpm** (*Arrera Blue Package Manager*).

---

## 1. Vue d'ensemble de l'architecture

Blue Hub suit une architecture modulaire découplée entre l'interface utilisateur graphique (**UI**) et les services système (**Core**) :

```mermaid
graph TD
    UI[MainWindow GTK4 / Libadwaita] --> DP[DiscoverPage]
    UI --> IP[InstalledPage]
    UI --> UP[UpdatesPage]
    UI --> PM[PreferencesModal]
    UI --> ADM[AppDetailsModal]
    UI --> FPM[FlatpakPermissionsModal]

    DP --> FlathubService[core::FlathubService]
    DP --> AbpmService[core::AbpmService]
    IP --> AbpmService
    UP --> AbpmService
    PM --> AbpmService
    ADM --> AbpmService

    AbpmService --> ABPM_CLI[abpm CLI Engine]
    AbpmService --> DNF_CLI[dnf5 config-manager]
    AbpmService --> FLATPAK_CLI[flatpak CLI]
    AbpmService --> APPSTREAM[appstreamcli]
    FlathubService --> CURL[libcurl / Flathub API v2]
```

---

## 2. Modèle de concurrence et asynchronisme

Pour garantir une interface fluide à 60 FPS sans blocage de la boucle d'événements GTK principale (`Gtk::MainLoop`), toutes les opérations d'entrée/sortie (réseau, disque, commandes CLI longues) s'exécutent dans des threads dédiés (`std::thread`).

### Mécanisme de synchronisation :
1. **Exécution en arrière-plan** : Le worker thread exécute l'appel système bloquant (`Glib::spawn_command_line_sync`, ou `run_abpm()` pour les opérations longues).
2. **Protection des données** : Les structures partagées sont protégées par `std::mutex` et `std::lock_guard`.
3. **Notification de l'UI** : Le thread secondaire émet un signal via `Glib::Dispatcher` qui réveille la boucle GTK sur le thread principal pour mettre à jour les widgets.

---

## 3. Description des composants Core (`src/core/`)

### 3.1. `FlathubService`
* **Rôle** : Récupérer les tendances logicielles depuis l'API publique de Flathub.
* **Endpoint** : `https://flathub.org/api/v2/collection/trending?page=1&per_page=N`
* **Localisation française** : Envoi de l'en-tête HTTP `Accept-Language: fr-FR,fr;q=0.9` et dictionnaire de secours (`localize_summary`).
* **Cache local** : Téléchargement et persistance des icônes dans `~/.cache/blue-hub/icons/`.

### 3.2. `AbpmService`
C'est le pont central entre l'interface et le système d'exploitation.

#### Méthodes majeures :
* `get_discover_apps(page, per_page)` : Appelle `abpm discover --page N --per-page N --json`.
* `get_installed_apps(force_refresh)` : Interroge `abpm list --json` avec mise en cache mémoire (`s_installed_cache`) et détection des paquets système dans `/opt/applications/` et `/var/lib/abpm/`.
* `get_available_updates(force_refresh)` : Appelle `abpm check --json`.
* `get_repositories()` :
  1. Tente `abpm repo list --json`.
  2. Repli natif : Analyse directe de `/etc/yum.repos.d/*.repo` et de `flatpak remotes -d`.
  3. Filtrage architectural : Élimine les architectures incompatibles avec la machine hôte (`uname -m`).
  4. Pruning technique : Masque les dépôts de débogage (`-debuginfo`) et sources (`-source`).
* `set_repo_enabled(repo_id, type, enabled)` : Appelle `abpm repo enable/disable` avec repli `dnf config-manager`.
* `add_rpm_repo(url_or_path)` : Appelle `abpm repo add` avec repli `dnf config-manager addrepo`.
* `get_auto_update_settings()` : Lit l'état réel et la fréquence avec `abpm config list --json`.
* `set_auto_update_setting(key, value)` : Modifie `auto-update` ou `auto-update-frequency` avec `pkexec /usr/bin/abpm config set`, et renvoie le message d'erreur éventuel.
* `extract_archive_icons(archive_path)` : Lit l'archive avec `libarchive` et copie au plus 8 icônes (`.png` / `.svg`) dans un dossier privé de `~/.cache/blue-hub/archive_icons/`. Les noms donnés par l'archive ne servent jamais de chemin. Les anciens dossiers sont supprimés après 24 h.

---

## 4. Protocole de suivi d'exécution temps réel

Pour les opérations longues (installation, désinstallation, mise à jour), Blue Hub lance `abpm` avec `run_abpm()` (`src/core/process.cpp`), sans passer par un shell, et lit son flux jusqu'à la fin. Seul le code de sortie décide du succès.

### Balises interprétées par Blue Hub :
* `PROGRESS:<POURCENTAGE>:<MESSAGE>` : Met à jour la jauge `Gtk::ProgressBar` et le label d'état.
  * *Exemple* : `PROGRESS:45:Téléchargement des paquets en cours...`
* `PROGRESS:ERROR:<MESSAGE_ERREUR>` : Déclenche l'affichage d'échec dans la bannière.
* Codes de sortie standard :
  * `0` : Succès (envoi d'une notification bureau `Gio::Notification`).
  * `126` ou `127` : Élévation `pkexec` annulée par l'utilisateur.

---

## 5. Fichiers de configuration et de données (`data/`)

### `data/os_utilities.conf`
Liste les identifiants d'applications faisant partie du socle de base de l'OS. Les applications listées ici :
* Apparaissent dans la section **« Utilitaires de base de l'OS »**.
* Sont protégées contre toute désinstallation depuis l'interface graphique.

### `data/style.css`
Injecté au démarrage avec la priorité `GTK_STYLE_PROVIDER_PRIORITY_APPLICATION`. Il définit :
* Les styles de modales flottantes transparentes (`.app-details-modal`).
* Le style des cartes applicatives (`.app-card`, `.pref-card`).
* Les dégradés thématiques du carrousel (`.slide-vlc`, `.slide-blender`, etc.).
* Les badges colorés de provenance (`.badge-flatpak`, `.badge-dnf`, `.badge-protected`, `.badge-testing`).

---

## 6. Sécurité et gestion des privilèges

* Les opérations courantes (navigation, consultation de métadonnées, installations Flatpak ou AppImage en espace utilisateur) s'exécutent sous l'UID de l'utilisateur standard sans élévation.
* Les opérations affectant l'intégrité du système (installation RPM, suppression de logiciels système dans `/opt`, activation/désactivation de dépôts DNF) invoquent `pkexec` de manière granulaire et transparente pour solliciter l'authentification PolicyKit.
