Name:           blue-hub
Version:        2026.2.7
Release:        1%{?dist}
Summary:        Gestionnaire d'applications et logithèque moderne pour Arrera Blue OS

License:        GPL-3.0-or-later
URL:            https://github.com/Arrera-Blue/blue-hub
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  gcc-c++
BuildRequires:  cmake >= 3.20
BuildRequires:  make
BuildRequires:  pkgconf-pkg-config
BuildRequires:  gtkmm4.0-devel
BuildRequires:  libadwaita-devel
BuildRequires:  libcurl-devel
BuildRequires:  libarchive-devel
BuildRequires:  desktop-file-utils

Requires:       abpm >= 2026.1.13
Requires:       gtkmm4.0
Requires:       libadwaita
Requires:       libcurl
Requires:       libarchive
Requires:       hicolor-icon-theme

%description
Blue Hub est l'interface graphique officielle de gestion logicielle pour Arrera Blue OS.
Conçue en C++20 avec GTK 4, gtkmm-4.0 et Libadwaita, elle s'appuie sur le gestionnaire
de paquets abpm (Arrera Blue Package Manager) pour offrir une expérience fluide,
sécurisée et moderne pour découvrir, installer, configurer et mettre à jour l'ensemble
des logiciels du système (Flatpak, RPM, AppImage et Archives).

%prep
%autosetup

%build
%cmake
%cmake_build

%install
%cmake_install

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/io.github.arrerasoftware.bluehub.desktop

%files
%doc README.md DOCUMENTATION.md
%{_bindir}/blue-hub
%{_datadir}/blue-hub/
%{_datadir}/applications/io.github.arrerasoftware.bluehub.desktop
%{_datadir}/icons/hicolor/128x128/apps/blue-hub.png
%{_datadir}/pixmaps/blue-hub.png

%changelog
* Sun Dec 20 2026 Baptiste Pauchet <baptiste.pauchet13@gmail.com> - 2026.2.7-1
- Sécurité : abpm est lancé sans shell, un nom de fichier piégé ne peut plus exécuter de commande.
- Sécurité : icônes des archives lues avec libarchive, dans un dossier privé.
- Mises à jour : seuls les éléments choisis sont mis à jour, et les applications Flatpak de l'utilisateur ne sont plus oubliées.
- Mises à jour : « Vérification incomplète » au lieu de « à jour » quand la recherche a échoué.
- Mises à jour automatiques : réglage réel, avec choix de la fréquence.
- Dépôts : gestion confiée entièrement à abpm, un seul mot de passe demandé, erreurs affichées.
- Mise à jour de la dépendance requise : abpm >= 2026.1.13.

* Sat Nov 21 2026 Baptiste Pauchet <baptiste.pauchet13@gmail.com> - 2026.2.6-1
- Correction et optimisation du dialogue d'ajout de dépôts Copr et RPM.
- Support complet du mode sombre dynamique (Libadwaita et style-dark.css).
- Intégration de la recherche en-tête pour Découvrir et filtrage dynamique pour Installer.
- Support de l'ajout simplifié de dépôts Fedora Copr ciblés sur Fedora 44.
- Mise à jour de la dépendance requise : abpm >= 2026.1.10.

* Sun Nov 08 2026 Baptiste Pauchet <baptiste.pauchet13@gmail.com> - 2026.1.0-1
- Version initiale 2026.1.0 pour Arrera Blue OS.
- Intégration complète avec abpm (Arrera Blue Package Manager) comme dépendance requise.
- Interface moderne en C++20, GTK 4 et Libadwaita.
- Pages Découvrir (Flathub), Installer (RPM, Flatpak, AppImage, Archive) et Mises à jour.
- Modale de préférences avec gestion des dépôts logiciels et des mises à jour automatiques.
