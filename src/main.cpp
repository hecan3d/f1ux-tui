#include "ide.hpp"
#include "runner.hpp"
#include "syntax.hpp"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

static int run_self_test(const std::string& path) {
    f1ux_tui::Editor ed;
    std::string err;
    if (!ed.load_file(path, err)) {
        std::fprintf(stderr, "SELF-TEST FAIL: %s\n", err.c_str());
        return 1;
    }

    auto ml_states = ed.compute_multiline_states();
    std::vector<f1ux_tui::TokenKind> tokens;
    int kw_count = 0, ty_count = 0, bi_count = 0, str_count = 0, num_count = 0, cmt_count = 0;

    for (size_t i = 0; i < ed.lines().size(); ++i) {
        f1ux_tui::highlight_f1ux_line(ed.lines()[i], ml_states[i], tokens);
        for (size_t j = 0; j < tokens.size(); ++j) {
            if (j > 0 && tokens[j] == tokens[j - 1]) continue;
            switch (tokens[j]) {
                case f1ux_tui::TokenKind::Keyword: ++kw_count; break;
                case f1ux_tui::TokenKind::Type:    ++ty_count; break;
                case f1ux_tui::TokenKind::Builtin: ++bi_count; break;
                case f1ux_tui::TokenKind::String:  ++str_count; break;
                case f1ux_tui::TokenKind::Number:  ++num_count; break;
                case f1ux_tui::TokenKind::Comment: ++cmt_count; break;
                default: break;
            }
        }
    }

    f1ux_tui::FileTree tree;
    fs::path p(path);
    tree.set_root(p.has_parent_path() ? p.parent_path().string() : ".");

    std::printf("OPEN_OK file=%s lines=%d tree_entries=%zu\n",
                ed.file_name().c_str(),
                ed.line_count(),
                tree.entries().size());
    std::printf("TOKENS kw=%d type=%d builtin=%d str=%d num=%d cmt=%d\n",
                kw_count, ty_count, bi_count, str_count, num_count, cmt_count);
    return 0;
}

static int run_stdin_test() {
    f1ux_tui::CommandRunner runner;
#ifdef _WIN32
    runner.run_async("cmd /c \"set /p X=Prompt: && call echo GOT:%X%\"", ".", false);
#else
    runner.run_async("printf 'Prompt: '; read X; echo \"GOT:$X\"", ".", false);
#endif
    std::string live;
    for (int i = 0; i < 40; ++i) {
        std::string chunk;
        if (runner.poll_live_output(chunk)) live += chunk;
        if (live.find("Prompt:") != std::string::npos) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    if (live.find("Prompt:") == std::string::npos) {
        std::fprintf(stderr, "STDIN_TEST FAIL: did not receive prompt (got: %s)\n", live.c_str());
        return 1;
    }
    runner.send_input("hello_f1ux\n");
    f1ux_tui::CommandResult res;
    for (int i = 0; i < 40; ++i) {
        if (runner.poll_result(res)) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    bool found = false;
    for (const auto& ln : res.output_lines) {
        if (ln.find("GOT:hello_f1ux") != std::string::npos) found = true;
    }
    if (!found) {
        std::fprintf(stderr, "STDIN_TEST FAIL: expected GOT:hello_f1ux\n");
        return 1;
    }
    std::printf("STDIN_TEST_OK exit=%d\n", res.exit_code);
    return 0;
}

int main(int argc, char** argv) {
    if (argc >= 2 && std::strcmp(argv[1], "--test-stdin") == 0) {
        return run_stdin_test();
    }
    if (argc >= 3 && std::strcmp(argv[1], "--self-test") == 0) {
        return run_self_test(argv[2]);
    }

    std::string initial_path;
    if (argc > 1) {
        initial_path = argv[1];
    }

    f1ux_tui::Ide ide(initial_path);
    return ide.run();
}
