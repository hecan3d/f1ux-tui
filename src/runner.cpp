#include "runner.hpp"

#include <cctype>
#include <cstdio>
#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/wait.h>
#endif

namespace f1ux_tui {

CommandRunner::~CommandRunner() {
    join_worker();
}

void CommandRunner::join_worker() {
    if (worker_.joinable()) {
        worker_.join();
    }
}

void CommandRunner::run_async(const std::string& command, const std::string& working_dir, bool is_check) {
    if (running_.load()) {
        return; // Busy
    }
    join_worker();
    running_.store(true);

    worker_ = std::thread([this, command, working_dir, is_check]() {
        CommandResult res;
        res.command = command;
        res.is_check = is_check;

#ifdef _WIN32
        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;

        HANDLE h_read = nullptr;
        HANDLE h_write = nullptr;
        if (CreatePipe(&h_read, &h_write, &sa, 0)) {
            SetHandleInformation(h_read, HANDLE_FLAG_INHERIT, 0);

            STARTUPINFOA si{};
            si.cb = sizeof(si);
            si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
            si.wShowWindow = SW_HIDE;
            si.hStdOutput = h_write;
            si.hStdError = h_write;
            si.hStdInput = nullptr;

            PROCESS_INFORMATION pi{};
            std::string cmdline = "cmd.exe /C " + command;
            const char* cwd = working_dir.empty() ? nullptr : working_dir.c_str();

            BOOL ok = CreateProcessA(
                nullptr,
                cmdline.data(),
                nullptr,
                nullptr,
                TRUE,
                CREATE_NO_WINDOW,
                nullptr,
                cwd,
                &si,
                &pi
            );

            CloseHandle(h_write);

            if (ok) {
                std::string raw;
                char buf[4096];
                DWORD nread = 0;
                while (ReadFile(h_read, buf, sizeof(buf), &nread, nullptr) && nread > 0) {
                    raw.append(buf, nread);
                }
                WaitForSingleObject(pi.hProcess, INFINITE);
                DWORD code = 0;
                GetExitCodeProcess(pi.hProcess, &code);
                res.exit_code = static_cast<int>(code);
                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);

                // Split raw into lines
                size_t start = 0;
                while (start <= raw.size()) {
                    size_t nl = raw.find('\n', start);
                    std::string line = (nl == std::string::npos)
                        ? raw.substr(start)
                        : raw.substr(start, nl - start);
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    if (!(nl == std::string::npos && line.empty())) {
                        res.output_lines.push_back(std::move(line));
                    }
                    if (nl == std::string::npos) break;
                    start = nl + 1;
                }
            } else {
                res.exit_code = -1;
                res.output_lines.push_back("Failed to spawn: " + command);
            }
            CloseHandle(h_read);
        } else {
            res.exit_code = -1;
            res.output_lines.push_back("Failed to create pipe for command");
        }
#else
        std::string full_cmd;
        if (!working_dir.empty()) {
            full_cmd = "cd \"" + working_dir + "\" && " + command + " 2>&1";
        } else {
            full_cmd = command + " 2>&1";
        }
        FILE* pipe = popen(full_cmd.c_str(), "r");
        if (pipe) {
            char buf[4096];
            std::string raw;
            while (fgets(buf, sizeof(buf), pipe) != nullptr) {
                raw += buf;
            }
            int st = pclose(pipe);
            res.exit_code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;

            size_t start = 0;
            while (start <= raw.size()) {
                size_t nl = raw.find('\n', start);
                std::string line = (nl == std::string::npos)
                    ? raw.substr(start)
                    : raw.substr(start, nl - start);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (!(nl == std::string::npos && line.empty())) {
                    res.output_lines.push_back(std::move(line));
                }
                if (nl == std::string::npos) break;
                start = nl + 1;
            }
        } else {
            res.exit_code = -1;
            res.output_lines.push_back("Failed to execute: " + command);
        }
#endif

        res.diagnostics = parse_diagnostics(res.output_lines);

        {
            std::lock_guard<std::mutex> lock(mutex_);
            pending_result_ = std::move(res);
            has_result_.store(true);
        }
        running_.store(false);
    });
}

bool CommandRunner::poll_result(CommandResult& out) {
    if (!has_result_.load()) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    if (!has_result_.load()) return false;
    out = std::move(pending_result_);
    has_result_.store(false);
    return true;
}

std::vector<Diagnostic> CommandRunner::parse_diagnostics(const std::vector<std::string>& lines) {
    std::vector<Diagnostic> diags;
    for (const auto& ln : lines) {
        int found_line = 0;

        // Pattern 1: "file.f1x:12:5: error..." or ":12:"
        for (size_t i = 0; i < ln.size(); ++i) {
            if (ln[i] == ':' && i + 1 < ln.size() && std::isdigit(static_cast<unsigned char>(ln[i + 1]))) {
                // Skip Windows drive letter like C:\...
                if (i == 1 && std::isalpha(static_cast<unsigned char>(ln[0]))) continue;
                size_t j = i + 1;
                int val = 0;
                while (j < ln.size() && std::isdigit(static_cast<unsigned char>(ln[j]))) {
                    val = val * 10 + (ln[j] - '0');
                    ++j;
                }
                if (val > 0 && (j == ln.size() || ln[j] == ':' || ln[j] == ' ')) {
                    found_line = val;
                    break;
                }
            }
        }

        // Pattern 2: "line 12" or "Line 12"
        if (found_line == 0) {
            for (const char* pat : {"line ", "Line ", "строка "}) {
                size_t pos = ln.find(pat);
                if (pos != std::string::npos) {
                    size_t j = pos + std::char_traits<char>::length(pat);
                    int val = 0;
                    while (j < ln.size() && std::isdigit(static_cast<unsigned char>(ln[j]))) {
                        val = val * 10 + (ln[j] - '0');
                        ++j;
                    }
                    if (val > 0) {
                        found_line = val;
                        break;
                    }
                }
            }
        }

        if (found_line > 0) {
            diags.push_back({found_line, ln});
        }
    }
    return diags;
}

} // namespace f1ux_tui
