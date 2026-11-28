#include "runner.hpp"

#include <cctype>
#include <cstdio>
#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace f1ux_tui {

CommandRunner::~CommandRunner() {
    kill_running();
    join_worker();
}

void CommandRunner::join_worker() {
    if (worker_.joinable()) {
        worker_.join();
    }
}

void CommandRunner::close_stdin_handle() {
    std::lock_guard<std::mutex> lock(io_mutex_);
#ifdef _WIN32
    if (h_in_write_) {
        CloseHandle(static_cast<HANDLE>(h_in_write_));
        h_in_write_ = nullptr;
    }
#else
    if (in_write_fd_ >= 0) {
        close(in_write_fd_);
        in_write_fd_ = -1;
    }
#endif
}

bool CommandRunner::send_input(const std::string& data) {
    if (!running_.load() || data.empty()) return false;
    std::lock_guard<std::mutex> lock(io_mutex_);
#ifdef _WIN32
    if (!h_in_write_) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(static_cast<HANDLE>(h_in_write_), data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
    return ok != FALSE;
#else
    if (in_write_fd_ < 0) return false;
    size_t total = 0;
    while (total < data.size()) {
        ssize_t n = write(in_write_fd_, data.data() + total, data.size() - total);
        if (n <= 0) return false;
        total += static_cast<size_t>(n);
    }
    return true;
#endif
}

void CommandRunner::kill_running() {
    if (!running_.load()) return;
    close_stdin_handle();
    std::lock_guard<std::mutex> lock(io_mutex_);
#ifdef _WIN32
    if (h_proc_) {
        TerminateProcess(static_cast<HANDLE>(h_proc_), 1);
    }
#else
    if (child_pid_ > 0) {
        kill(-child_pid_, SIGKILL);
        kill(child_pid_, SIGKILL);
    }
#endif
}

bool CommandRunner::poll_live_output(std::string& out_chunk) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (live_buffer_.empty()) return false;
    out_chunk = std::move(live_buffer_);
    live_buffer_.clear();
    return true;
}

void CommandRunner::run_async(const std::string& command, const std::string& working_dir, bool is_check) {
    if (running_.load()) {
        return;
    }
    join_worker();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        live_buffer_.clear();
    }
    running_.store(true);

    worker_ = std::thread([this, command, working_dir, is_check]() {
        CommandResult res;
        res.command = command;
        res.is_check = is_check;
        std::string raw_all;

#ifdef _WIN32
        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;

        HANDLE h_out_read = nullptr, h_out_write = nullptr;
        HANDLE h_in_read = nullptr, h_in_write = nullptr;

        if (CreatePipe(&h_out_read, &h_out_write, &sa, 0) &&
            CreatePipe(&h_in_read, &h_in_write, &sa, 0)) {
            SetHandleInformation(h_out_read, HANDLE_FLAG_INHERIT, 0);
            SetHandleInformation(h_in_write, HANDLE_FLAG_INHERIT, 0);

            STARTUPINFOA si{};
            si.cb = sizeof(si);
            si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
            si.wShowWindow = SW_HIDE;
            si.hStdOutput = h_out_write;
            si.hStdError = h_out_write;
            si.hStdInput = h_in_read;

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

            CloseHandle(h_out_write);
            CloseHandle(h_in_read);

            if (ok) {
                {
                    std::lock_guard<std::mutex> lock(io_mutex_);
                    h_in_write_ = h_in_write;
                    h_proc_ = pi.hProcess;
                }

                char buf[1024];
                DWORD nread = 0;
                while (ReadFile(h_out_read, buf, sizeof(buf), &nread, nullptr) && nread > 0) {
                    raw_all.append(buf, nread);
                    if (!is_check) {
                        std::lock_guard<std::mutex> lock(mutex_);
                        live_buffer_.append(buf, nread);
                    }
                }
                WaitForSingleObject(pi.hProcess, INFINITE);
                DWORD code = 0;
                GetExitCodeProcess(pi.hProcess, &code);
                res.exit_code = static_cast<int>(code);

                {
                    std::lock_guard<std::mutex> lock(io_mutex_);
                    h_proc_ = nullptr;
                    if (h_in_write_) {
                        CloseHandle(static_cast<HANDLE>(h_in_write_));
                        h_in_write_ = nullptr;
                    }
                }
                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);
            } else {
                CloseHandle(h_in_write);
                res.exit_code = -1;
                res.output_lines.push_back("Failed to spawn: " + command);
            }
            CloseHandle(h_out_read);
        } else {
            if (h_out_read) CloseHandle(h_out_read);
            if (h_out_write) CloseHandle(h_out_write);
            if (h_in_read) CloseHandle(h_in_read);
            if (h_in_write) CloseHandle(h_in_write);
            res.exit_code = -1;
            res.output_lines.push_back("Failed to create pipes for command");
        }
#else
        int in_pipe[2]{-1, -1};
        int out_pipe[2]{-1, -1};
        if (pipe(in_pipe) == 0 && pipe(out_pipe) == 0) {
            pid_t pid = fork();
            if (pid == 0) {
                setpgid(0, 0);
                dup2(in_pipe[0], STDIN_FILENO);
                dup2(out_pipe[1], STDOUT_FILENO);
                dup2(out_pipe[1], STDERR_FILENO);
                close(in_pipe[0]);
                close(in_pipe[1]);
                close(out_pipe[0]);
                close(out_pipe[1]);
                if (!working_dir.empty()) {
                    if (chdir(working_dir.c_str()) != 0) {}
                }
                execl("/bin/sh", "sh", "-c", command.c_str(), static_cast<char*>(nullptr));
                _exit(127);
            } else if (pid > 0) {
                close(in_pipe[0]);
                close(out_pipe[1]);
                {
                    std::lock_guard<std::mutex> lock(io_mutex_);
                    in_write_fd_ = in_pipe[1];
                    child_pid_ = pid;
                }

                char buf[1024];
                ssize_t nread = 0;
                while ((nread = read(out_pipe[0], buf, sizeof(buf))) > 0) {
                    raw_all.append(buf, static_cast<size_t>(nread));
                    if (!is_check) {
                        std::lock_guard<std::mutex> lock(mutex_);
                        live_buffer_.append(buf, static_cast<size_t>(nread));
                    }
                }
                close(out_pipe[0]);

                int st = 0;
                waitpid(pid, &st, 0);
                res.exit_code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;

                {
                    std::lock_guard<std::mutex> lock(io_mutex_);
                    child_pid_ = -1;
                    if (in_write_fd_ >= 0) {
                        close(in_write_fd_);
                        in_write_fd_ = -1;
                    }
                }
            } else {
                close(in_pipe[0]); close(in_pipe[1]);
                close(out_pipe[0]); close(out_pipe[1]);
                res.exit_code = -1;
                res.output_lines.push_back("Failed to fork process");
            }
        } else {
            if (in_pipe[0] >= 0) { close(in_pipe[0]); close(in_pipe[1]); }
            if (out_pipe[0] >= 0) { close(out_pipe[0]); close(out_pipe[1]); }
            res.exit_code = -1;
            res.output_lines.push_back("Failed to create pipes");
        }
#endif

        size_t start = 0;
        while (start <= raw_all.size()) {
            size_t nl = raw_all.find('\n', start);
            std::string line = (nl == std::string::npos)
                ? raw_all.substr(start)
                : raw_all.substr(start, nl - start);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!(nl == std::string::npos && line.empty())) {
                res.output_lines.push_back(std::move(line));
            }
            if (nl == std::string::npos) break;
            start = nl + 1;
        }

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

        for (size_t i = 0; i < ln.size(); ++i) {
            if (ln[i] == ':' && i + 1 < ln.size() && std::isdigit(static_cast<unsigned char>(ln[i + 1]))) {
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
