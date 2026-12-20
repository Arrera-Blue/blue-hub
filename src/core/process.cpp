#include "core/process.hpp"

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <regex>
#include <spawn.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

namespace bluehub::core {

int run_process(const std::vector<std::string>& args,
                const std::function<void(const std::string&)>& on_line) {
    if (args.empty()) return -1;

    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0) return -1;

    std::vector<char*> argv;
    for (const auto& arg : args) argv.push_back(const_cast<char*>(arg.c_str()));
    argv.push_back(nullptr);

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&actions, fds[1], STDOUT_FILENO);
    posix_spawn_file_actions_adddup2(&actions, fds[1], STDERR_FILENO);

    pid_t pid = -1;
    const int error = posix_spawnp(&pid, argv[0], &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    close(fds[1]);
    if (error != 0) {
        close(fds[0]);
        return -1;
    }

    auto send_line = [&](std::string line) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (on_line) on_line(line);
    };

    std::string pending;
    char buffer[4096];
    while (true) {
        const ssize_t count = read(fds[0], buffer, sizeof(buffer));
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) break;
        pending.append(buffer, static_cast<size_t>(count));
        size_t end;
        while ((end = pending.find('\n')) != std::string::npos) {
            send_line(pending.substr(0, end));
            pending.erase(0, end + 1);
        }
    }
    if (!pending.empty()) send_line(pending);
    close(fds[0]);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return -1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

void start_process(const std::vector<std::string>& args) {
    std::thread([args]() { run_process(args); }).detach();
}

AbpmResult run_abpm(bool as_root, const std::vector<std::string>& args,
                    const std::function<void(int, const std::string&)>& on_progress) {
    std::vector<std::string> command;
    if (as_root) {
        command = {"pkexec", "/usr/bin/abpm"};
    } else {
        command = {"abpm"};
    }
    command.insert(command.end(), args.begin(), args.end());

    std::string progress_error; // PROGRESS:ERROR:...
    std::string log_error;      // [ERREUR] ...

    const int code = run_process(command, [&](const std::string& line) {
        static const std::string ERROR_PREFIX = "PROGRESS:ERROR:";
        static const std::string PROGRESS_PREFIX = "PROGRESS:";
        static const std::string LOG_PREFIX = "[ERREUR] ";

        if (line.rfind(ERROR_PREFIX, 0) == 0) {
            progress_error = line.substr(ERROR_PREFIX.size());
        } else if (line.rfind(PROGRESS_PREFIX, 0) == 0) {
            const auto separator = line.find(':', PROGRESS_PREFIX.size());
            if (separator == std::string::npos || !on_progress) return;
            int percent = 0;
            try {
                percent = std::stoi(line.substr(PROGRESS_PREFIX.size()));
            } catch (...) {
                return;
            }
            on_progress(std::clamp(percent, 0, 100), line.substr(separator + 1));
        } else {
            static const std::regex colors("\x1b\\[[0-9;]*m");
            const std::string text = std::regex_replace(line, colors, "");
            if (text.rfind(LOG_PREFIX, 0) == 0) log_error = text.substr(LOG_PREFIX.size());
        }
    });

    // Le code de sortie décide : un message d'erreur seul (script RPM...) n'est pas un échec
    AbpmResult result;
    result.ok = (code == 0);
    result.cancelled = (as_root && code == 126);
    if (result.ok) return result;

    if (result.cancelled) {
        result.error = "Autorisation administrateur annulée.";
    } else if (!progress_error.empty()) {
        result.error = progress_error;
    } else if (!log_error.empty()) {
        result.error = log_error;
    } else if (as_root && code == 127) {
        result.error = "Autorisation administrateur refusée, ou abpm introuvable.";
    } else if (code == -1) {
        result.error = "abpm n'a pas pu être lancé ou a été interrompu.";
    } else {
        result.error = "L'opération a échoué (code " + std::to_string(code) + ").";
    }
    return result;
}

} // namespace bluehub::core
