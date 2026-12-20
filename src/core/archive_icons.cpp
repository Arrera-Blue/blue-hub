#include "core/abpm_service.hpp"

#include <algorithm>
#include <archive.h>
#include <archive_entry.h>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <glib.h>
#include <iostream>
#include <memory>

namespace bluehub::core {

namespace fs = std::filesystem;

namespace {

constexpr size_t MAX_ICONS = 8;
constexpr size_t MAX_ICON_SIZE = 10 * 1024 * 1024;

bool is_icon_candidate(std::string name) {
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return std::tolower(c); });
    return (name.ends_with(".png") || name.ends_with(".svg")) &&
           name.find("__macosx") == std::string::npos &&
           name.find("/.") == std::string::npos &&
           name.find("node_modules") == std::string::npos;
}

// Dossier neuf, lisible seulement par l'utilisateur. Vide en cas d'échec.
fs::path create_private_dir() {
    const fs::path base = fs::path(g_get_user_cache_dir()) / "blue-hub" / "archive_icons";
    std::error_code ec;
    fs::create_directories(base, ec);

    // Nettoyer les anciens dossiers, sauf ceux du jour : une installation peut encore s'en servir
    const auto limit = fs::file_time_type::clock::now() - std::chrono::hours(24);
    for (fs::directory_iterator it(base, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code entry_ec;
        const auto modified = fs::last_write_time(it->path(), entry_ec);
        if (!entry_ec && modified < limit) fs::remove_all(it->path(), entry_ec);
    }

    std::string path = (base / "XXXXXX").string();
    return mkdtemp(path.data()) ? fs::path(path) : fs::path();
}

// Copie le contenu de l'entrée en cours. Refuse ce qui dépasse MAX_ICON_SIZE.
bool save_entry(archive* reader, const fs::path& destination) {
    std::ofstream file(destination, std::ios::binary);
    char buffer[16384];
    size_t total = 0;
    la_ssize_t count = 0;
    while ((count = archive_read_data(reader, buffer, sizeof(buffer))) > 0) {
        total += static_cast<size_t>(count);
        if (total > MAX_ICON_SIZE) return false;
        file.write(buffer, count);
    }
    file.close();
    return count == 0 && total > 0 && !file.fail();
}

} // anonymous namespace

std::vector<ArchiveIcon> AbpmService::extract_archive_icons(const std::string& archive_path) {
    std::vector<ArchiveIcon> icons;

    std::unique_ptr<archive, decltype(&archive_read_free)> reader(archive_read_new(), archive_read_free);
    if (!reader) return icons;
    archive_read_support_filter_all(reader.get());
    archive_read_support_format_all(reader.get());
    if (archive_read_open_filename(reader.get(), archive_path.c_str(), 65536) != ARCHIVE_OK) {
        std::cerr << "Archive illisible : " << archive_error_string(reader.get()) << std::endl;
        return icons;
    }

    fs::path directory;
    archive_entry* entry = nullptr;
    while (icons.size() < MAX_ICONS) {
        const int status = archive_read_next_header(reader.get(), &entry);
        if (status == ARCHIVE_RETRY) continue;
        if (status != ARCHIVE_OK && status != ARCHIVE_WARN) break; // fin ou archive abîmée

        const char* name = archive_entry_pathname(entry);
        // Les liens et fichiers spéciaux sont ignorés : seul un vrai contenu est copié
        if (!name || archive_entry_filetype(entry) != AE_IFREG || archive_entry_hardlink(entry) ||
            !is_icon_candidate(name)) {
            continue;
        }

        if (directory.empty()) {
            directory = create_private_dir();
            if (directory.empty()) return icons;
        }

        // Le nom choisi par l'archive est seulement affiché, jamais utilisé comme chemin
        const std::string path(name);
        const bool is_svg = std::tolower(static_cast<unsigned char>(path[path.size() - 3])) == 's';
        const fs::path destination = directory / (std::to_string(icons.size()) + (is_svg ? ".svg" : ".png"));
        if (save_entry(reader.get(), destination)) {
            icons.push_back({fs::path(path).filename().string(), destination.string()});
        } else {
            std::error_code ec;
            fs::remove(destination, ec);
        }
    }
    return icons;
}

} // namespace bluehub::core
