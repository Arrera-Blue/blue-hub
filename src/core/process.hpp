#pragma once

#include <functional>
#include <string>
#include <vector>

namespace bluehub::core {

// Lance un programme sans passer par un shell : les noms de fichiers et de paquets
// ne sont jamais interprétés. Chaque ligne affichée (sorties normale et d'erreur)
// est transmise à on_line, jusqu'à la fin du programme.
// Renvoie le code de sortie, ou -1 si le programme n'a pas pu être lancé ou a été interrompu.
int run_process(const std::vector<std::string>& args,
                const std::function<void(const std::string&)>& on_line = {});

// Lance un petit programme sans attendre sa fin (notification...)
void start_process(const std::vector<std::string>& args);

struct AbpmResult {
    bool ok{false};
    bool cancelled{false}; // fenêtre du mot de passe fermée
    std::string error;     // message à afficher si ok est faux
};

// Lance abpm, avec pkexec si as_root, et suit son flux PROGRESS jusqu'à la fin.
// Mettre "--" avant les noms de paquets ou de fichiers : ils ne sont alors jamais lus comme des options.
AbpmResult run_abpm(bool as_root, const std::vector<std::string>& args,
                    const std::function<void(int, const std::string&)>& on_progress = {});

} // namespace bluehub::core
