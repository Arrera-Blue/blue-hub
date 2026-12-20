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

} // namespace bluehub::core
