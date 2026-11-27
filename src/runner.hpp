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

    // Returns true if a new result was ready and moved into `out`
    bool poll_result(CommandResult& out);

    static std::vector<Diagnostic> parse_diagnostics(const std::vector<std::string>& lines);

private:
    std::atomic<bool> running_{false};
    std::atomic<bool> has_result_{false};
    std::mutex mutex_;
    CommandResult pending_result_;
    std::thread worker_;

    void join_worker();
};

} // namespace f1ux_tui
