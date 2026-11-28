#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace f1ux_tui {

struct Diagnostic {
    int line = 0; // 1-based line number if parsed, 0 otherwise
    std::string message;
};

struct CommandResult {
    std::string command;
    int exit_code = 0;
    std::vector<std::string> output_lines;
    std::vector<Diagnostic> diagnostics;
    bool is_check = false;
};

class CommandRunner {
public:
    CommandRunner() = default;
    ~CommandRunner();

    CommandRunner(const CommandRunner&) = delete;
    CommandRunner& operator=(const CommandRunner&) = delete;

    bool is_running() const { return running_.load(); }
    void run_async(const std::string& command, const std::string& working_dir, bool is_check);

    // Send input bytes to the running child process's stdin
    bool send_input(const std::string& data);
    void kill_running();

    // Poll incremental stdout/stderr chunks while process is running
    bool poll_live_output(std::string& out_chunk);

    // Returns true if finished and result was moved into `out`
    bool poll_result(CommandResult& out);

    static std::vector<Diagnostic> parse_diagnostics(const std::vector<std::string>& lines);

private:
    std::atomic<bool> running_{false};
    std::atomic<bool> has_result_{false};
    std::mutex mutex_;
    std::mutex io_mutex_;
    std::string live_buffer_;
    CommandResult pending_result_;
    std::thread worker_;

#ifdef _WIN32
    void* h_in_write_ = nullptr;
    void* h_proc_ = nullptr;
#else
    int in_write_fd_ = -1;
    int child_pid_ = -1;
#endif

    void join_worker();
    void close_stdin_handle();
};

} // namespace f1ux_tui
