# Blue Hub 🚀

> **Gestionnaire d'applications et logithèque moderne pour Arrera Blue OS.**

**Blue Hub** est l'interface graphique officielle de gestion logicielle pour **Arrera Blue OS**. Conçue en **C++20** avec **GTK 4 / gtkmm-4.0** et **Libadwaita**, elle s'appuie sur le gestionnaire de paquets **abpm** (*Arrera Blue Package Manager*) et offre une expérience fluide, réactive et sécurisée pour découvrir, installer, configurer et mettre à jour l'ensemble des logiciels du système (Flatpak, RPM, AppImage et Archives).

---

## ✨ Fonctionnalités principales

### 🌟 1. Découvrir (*Page Découvrir*)
* **Carrousel immersif Adwaita** : Présentation animée des applications populaires en direct depuis l'API Flathub (VLC, Blender, Godot, VS Code, GIMP, etc.).
* **6 Catégories visuelles** : Accès rapide aux thématiques *Créer*, *Travailler*, *Jouer*, *Échanger*, *Apprendre* et *Développer*.
* **Catalogue d'applications populaires** : Grille avec chargement dynamique et infini au défilement.
* **Fiche détaillée complète** :
  * Badges de certification officielle Flathub.
  * Carrousel de captures d'écran haute résolution.
  * Descriptions localisées en français.
  * Détection en temps réel de l'état d'installation ou des mises à jour disponibles.

### 📦 2. Gérer ses applications (*Page Installer*)
* **Suivi de progression en temps réel** : Carte animée affichant le pourcentage exact et le statut d'installation ou de désinstallation.
* **Segmentation claire en 3 catégories** :
  1. **Applications utilisateur** : Logiciels installés dans le profil personnel (`~/.local/share/abpm`, Flatpak utilisateur).
  2. **Applications pour tous les utilisateurs (Sudo)** : Logiciels installés au niveau système (`/opt/applications`, RPM).
  3. **Utilitaires de base de l'OS** : Applications protégées indispensables au fonctionnement du bureau (Nautilus, Paramètres, Terminal Ptyxis, etc.), configurées via `data/os_utilities.conf`.
* **Gestionnaire fin des permissions Flatpak** : Modale dédiée pour contrôler le réseau, les sockets d'affichage (Wayland/X11), l'accès aux périphériques et aux dossiers système.
* **Personnalisation d'icônes** : Outil pour changer l'icône de n'importe quelle AppImage ou Archive installée.
* **Notifications système** : Envoi de notifications natives à la fin des opérations.

### 🔄 3. Mises à jour (*Page Mise à jour*)
* **Tri par type de composants** : Séparation intelligente entre *Applications*, *Utilitaires* et *Composants système*.
* **Visualisation claire** : Badge de source (DNF/Flatpak) et différentiel de versions (`v1.0 ➜ v1.2`).
* **Flexibilité** : Bouton global *Tout mettre à jour* ou mise à jour ciblée par catégorie ou par paquet individuel.
* **Progression temps réel** : Écoute en continu du flux `PROGRESS:` émis par `abpm`.

### ⚙️ 4. Préférences et Dépôts logiciels
* **Mises à jour automatiques** : Activées par défaut, avec choix de la fréquence (jour, semaine, mois), réglées via `abpm config set` (mot de passe administrateur demandé).
* **Dépôts logiciels tiers** : Activation, désactivation et ajout de dépôts Fedora Copr ou RPM (URL ou fichier `.repo`) via un bouton dédié.
* **Dépôts système protégés** : Les dépôts indispensables (Fedora, COPR Arrera Blue, Flathub), désignés par `abpm`, sont identifiés avec un badge **PROTÉGÉ** et sécurisés contre toute désactivation accidentelle.
* **Dépôts de test & expérimentaux** : Relégués en bas d'interface avec bannière d'alerte et dialogue de confirmation sécurisé lors de l'activation.
* **Filtrage** : Les dépôts de débogage et de code source (`-debuginfo`, `-source`) sont masqués.

### 📥 5. Installation locale manuelle
* **Paquets RPM** : Installation directe avec prise en compte des dépendances.
* **AppImages** : Choix de la portée d'installation (*Pour moi uniquement* ou *Pour tout le système*) avec élévation automatique des privilèges `pkexec` pour les administrateurs.
* **Archives (.tar.gz, .zip, etc.)** : Détection et extraction automatique des icônes contenues dans l'archive avec sélection visuelle.

---

## 🛠️ Prérequis et Dépendances

Sur **Arrera Blue OS** ou **Fedora Linux**, installez les outils de développement :

```bash
# Via le script d'automatisation fourni :
./install-dev-deps.sh
```

Ou manuellement via `dnf` :
* Compilateur C++ supportant **C++20** (`g++` >= 11)
* `cmake` (>= 3.20) et `make` / `ninja`
* `gtkmm4.0-devel`
* `libadwaita-devel`
* `libcurl-devel`
* `libarchive-devel`
* `pkgconf-pkg-config`
* `abpm` (>= 2026.1.13)

---

## 🏗️ Compilation et Lancement

```bash
# 1. Configuration du projet
cmake -B build -S .

# 2. Compilation
cmake --build build -j$(nproc)

# 3. Exécution
./build/blue-hub
```

Un script prêt à l'emploi est également disponible :
```bash
./bluid_launch.sh
```

---

## 📂 Structure du projet

```text
blue-hub/
├── CMakeLists.txt              # Configuration du build CMake
├── README.md                   # Présentation du projet
├── DOCUMENTATION.md            # Documentation technique et architecture
├── bluid_launch.sh             # Script de compilation et lancement rapide
├── install-dev-deps.sh         # Script d'installation des dépendances DNF
├── data/
│   ├── os_utilities.conf       # Liste des utilitaires de base protégés
│   ├── style.css               # Feuilles de style personnalisées GTK4
│   ├── icons/                  # Icônes de l'application
│   └── io.github.arrerasoftware.bluehub.desktop
└── src/
    ├── main.cpp                # Point d'entrée, initialisation GTK/Adwaita
    ├── core/
    │   ├── abpm_service.hpp/cpp    # Couche de service et intégration CLI abpm
    │   ├── archive_icons.cpp       # Lecture des icônes d'archives (libarchive)
    │   ├── process.hpp/cpp         # Lancement d'abpm sans shell
    │   └── flathub_service.hpp/cpp # API Flathub (REST, cache d'icônes)
    └── ui/
        ├── main_window.hpp/cpp             # Fenêtre principale et HeaderBar
        ├── discover_page.hpp/cpp           # Page « Découvrir »
        ├── installed_page.hpp/cpp          # Page « Installer »
        ├── updates_page.hpp/cpp            # Page « Mise à jour »
        ├── app_details_modal.hpp/cpp       # Fiche descriptive d'application
        ├── flatpak_permissions_modal.hpp/cpp # Gestionnaire des permissions Flatpak
        └── preferences_modal.hpp/cpp       # Modale des préférences et dépôts
```

---

## 📄 Licence et Crédits

* **Développé par** : Baptiste P. / Arrera Software
* **Système cible** : Arrera Blue OS
* **Copyright** : © 2026 Arrera Software. Tous droits réservés.
