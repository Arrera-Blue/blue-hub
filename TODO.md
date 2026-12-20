# TODO : `blue-hub`

Relecture du 14/12/2026. 🔴 grave · 🟠 important · 🟡 qualité. **[testé]** = reproduit, **[lu]** = vu dans le code seulement.

## Plan de mise à jour pour abpm 2026.1.13 (20/12/2026)
Un commit par étape.
- [x] **1. Page Mises à jour :** DNF avec `pkexec` et Flatpak sans, lancés séparément et sans shell (`src/core/process.cpp`).
  - [ ] À tester dans la fenêtre : une application seule, une sélection DNF + Flatpak, « Tout mettre à jour », mot de passe annulé.
- [x] **2. Faux « système à jour » :** `abpm check --json` renvoie le code 1 en cas d'échec, et Blue Hub affiche « Vérification incomplète » (les deux projets).
  - [ ] À tester sans réseau, avec abpm 2026.1.13 installé.
- [x] **3. Installation et suppression :** tout passe par `run_abpm` (`src/core/process.cpp`), sans shell, lu jusqu'au bout, avec le code de sortie comme seul critère. Pareil pour les notifications, le changement d'icône et les permissions Flatpak.
  - [ ] À tester dans la fenêtre : installer et supprimer une application DNF, Flatpak, AppImage et archive (pour soi et pour tout le système), un RPM local, changer une icône, une permission Flatpak.
- [x] **4. Icônes d'archives :** lues avec `libarchive` (`src/core/archive_icons.cpp`), sans aucune commande, dans un dossier privé de `~/.cache/blue-hub`.
  - [ ] À tester dans la fenêtre avec une archive `.tar.gz` et une `.zip`.
- [x] **5. Mises à jour automatiques :** lues avec `abpm config list --json`, modifiées avec `pkexec /usr/bin/abpm config set`, avec choix de la fréquence.
  - [ ] À tester dans la fenêtre : activer, changer la fréquence, désactiver, annuler le mot de passe.
- [x] **6. Dépôts :** tout passe par `abpm repo` (une seule demande de mot de passe, plus aucun appel direct à `dnf`). `abpm` seul décide des dépôts protégés et de la version de Fedora. Erreurs affichées, liste relue après chaque action.
  - [ ] À tester dans la fenêtre : activer et désactiver un dépôt, annuler le mot de passe, dépôt de test refusé puis accepté, ajouter un Copr et un fichier `.repo`.
- [x] **7. Version :** 2026.2.7, `Requires: abpm >= 2026.1.13`, changelog et documentation.
  - [ ] Publier d'abord abpm 2026.1.13 sur Copr : sans lui, ce paquet ne s'installe pas.
  - [ ] Compiler, vérifier « À propos », puis construire le RPM avec `./build_rpm.sh`.

## 🔴 Sécurité
- [x] **Injection de commandes par un nom de fichier** [testé sur la commande `tar -tf`]
  - **Où :** `src/core/abpm_service.cpp:869-907` (`extract_archive_icons`), installation, suppression, notifications. Corrigé partout le 20/12/2026.
  - **Problème :** les noms sont mis entre guillemets doubles puis passés à `popen`/`system`. Un fichier nommé `photo$(commande).tar.gz` exécute la commande, dès le choix « Installer l'application ». Les noms des fichiers *contenus* dans l'archive passent au même endroit.
  - **Correctif :** ne plus utiliser de shell. Passer un tableau d'arguments à `Gio::Subprocess` (ou `Glib::spawn_async_with_pipes`). En attendant, `Glib::shell_quote()` partout, comme déjà fait dans `main_window.cpp:361`.
- [x] **Dossier temporaire prévisible** : `/tmp/blue-hub/cache/archive_icons/<nom>` est partagé entre utilisateurs. Utiliser `g_get_user_cache_dir()` ou `mkdtemp`, et nettoyer ensuite.
- [x] Ajouter `--` avant les noms de fichiers : un nom commençant par `-` est lu comme une option.

## 🟠 Bugs [lu]
- [x] **« Mettre à jour les applications » peut mettre à jour tout le système.** Dans `updates_page.cpp`, si la sélection mélange DNF et Flatpak, la commande devient `pkexec abpm update` sans liste de paquets. Lancer deux commandes ciblées.
- [x] Dans ce même cas, Flatpak est mis à jour en root : les applications installées par l'utilisateur sont oubliées.
- [x] **Interrupteur de mise à jour automatique sans effet** : il écrit dans la config utilisateur et le timer `abpm-auto-update.timer` n'existe dans aucun dépôt (voir TODO d'abpm). De plus `get` lit `/etc/abpm/abpm.conf` en premier. Cacher l'option tant que ce n'est pas fait.
- [x] **Lecture interrompue pendant une transaction** : au premier `PROGRESS:ERROR`, la boucle fait `break` puis `pclose`. abpm émet aussi cette ligne pour un simple script RPM en échec : il peut alors recevoir SIGPIPE en pleine transaction. Continuer à lire jusqu'à la fin.
- [x] `popen` reçoit un succès dès 100 %, même si le code de sortie est non nul (`term_code == 0 || has_finished`). Se fier au code de sortie.
- [ ] **Threads détachés qui capturent `this`** (`installed_page`, `updates_page`, `preferences_modal`, `app_details_modal`, `main_window`) : plantage possible si la fenêtre est fermée pendant l'opération. Utiliser `std::jthread` avec arrêt, ou un jeton `weak_ptr`.
- [x] Interrupteur de dépôt : si `pkexec` est annulé, l'interrupteur reste dans le mauvais état. Utiliser le résultat de `set_repo_enabled`.
- [x] `add_copr_repo` essaie jusqu'à 5 commandes `pkexec` : annuler le mot de passe le redemande plusieurs fois. S'arrêter aux codes 126 et 127. `repo add-copr` n'existe pas dans abpm.
- [x] Les dépôts contenant « fedora » sont impossibles à modifier, y compris `fedora-cisco-openh264` ou un Copr dont le fichier contient ce mot. Utiliser une liste exacte.
- [ ] Chemins d'icônes Flatpak figés sur `x86_64` (`src/main.cpp`) : icônes absentes sur ARM.

## 🟡 Qualité
- [ ] Ajouter un fichier `LICENSE` (GPL-3.0 annoncée dans le spec, texte absent) et `%license`.
- [x] Supprimer la copie de `get_fedora_base_version()` : laisser abpm gérer les Copr.
- [ ] Utiliser `AdwApplicationWindow` et les widgets libadwaita plutôt que 25 Ko de CSS et un mode sombre géré à la main.
- [ ] Chemins relatifs `data/...` lus avant `/usr/share` : à réserver au mode développement.
- [ ] Mettre les textes dans gettext (tout est en français en dur).
- [ ] Les icônes 128x128 sont aussi copiées dans `/usr/share/pixmaps` : inutile.
- [ ] `bluid_launch.sh` : faute de nom, pas de shebang, pas de `set -e`.
- [ ] Ajouter un fichier metainfo AppStream et une CI qui compile.
