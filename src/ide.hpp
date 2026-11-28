#pragma once

#include "editor.hpp"
#include "file_tree.hpp"
#include "runner.hpp"
#include "terminal.hpp"

#include <string>
#include <vector>

namespace f1ux_tui {

enum class FocusPane {
    Editor = 0,
    Tree,
    Terminal
};

enum class ModalKind {
    None = 0,
    ConfirmQuit,
    CreateFile,
    RenameFile,
    ConfirmDelete
};

class Ide {
public:
    explicit Ide(const std::string& initial_path);

    int run();

private:
    Terminal term_;
    Editor editor_;
    FileTree tree_;
    CommandRunner runner_;

    FocusPane focus_ = FocusPane::Editor;
    bool show_tree_ = true;
    bool running_ = true;
    bool needs_redraw_ = true;
    bool follow_cursor_ = true;

    std::vector<std::string> term_lines_;
    int term_scroll_ = 0;
    std::string status_msg_;

    ModalKind modal_ = ModalKind::None;
    std::string modal_input_;

    void handle_event(const KeyEvent& ev);
    void handle_modal_event(const KeyEvent& ev);
    void handle_mouse_event(const KeyEvent& ev);
    void handle_tree_event(const KeyEvent& ev);
    void handle_editor_event(const KeyEvent& ev);
    void handle_terminal_event(const KeyEvent& ev);

    int editor_gutter_width() const;

    void action_save_and_check();
    void action_run();
    void action_build_release();
    void action_bench();
    void action_quit();

    void append_term_line(const std::string& line);
    void poll_runner();

    void render();
    void render_box(std::string& out, int x, int y, int w, int h, const std::string& title, bool active);
    void render_tree(std::string& out, int x, int y, int w, int h);
    void render_editor(std::string& out, int x, int y, int w, int h, int& out_cursor_r, int& out_cursor_c, bool& out_cursor_vis);
    void render_terminal(std::string& out, int x, int y, int w, int h);
    void render_status_bar(std::string& out, int y, int w);
    void render_modal(std::string& out, int screen_w, int screen_h, int& out_cursor_r, int& out_cursor_c, bool& out_cursor_vis);

    std::string project_working_dir() const;
    bool has_project_file() const;
};

} // namespace f1ux_tui
