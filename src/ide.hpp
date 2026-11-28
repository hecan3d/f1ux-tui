#pragma once

#include "editor.hpp"
#include "file_tree.hpp"
#include "i18n.hpp"
#include "project.hpp"
#include "runner.hpp"
#include "terminal.hpp"
#include "toolchain.hpp"

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace f1ux_tui {

enum class ScreenMode {
    Welcome = 0,
    FileBrowser,
    Workspace
};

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
    ConfirmDelete,
    CreateProject,
    OpenPath,
    FindText,
    GotoLine,
    InstallCompiler
};

class Ide {
public:
    explicit Ide(const std::string& initial_path);
    ~Ide();

    int run();

private:
    Terminal term_;
    std::vector<Editor> tabs_;
    int active_tab_ = -1;
    Editor empty_editor_;
    FileTree tree_;

    Editor& active_editor() {
        if (active_tab_ >= 0 && active_tab_ < static_cast<int>(tabs_.size())) {
            return tabs_[active_tab_];
        }
        return empty_editor_;
    }
    const Editor& active_editor() const {
        if (active_tab_ >= 0 && active_tab_ < static_cast<int>(tabs_.size())) {
            return tabs_[active_tab_];
        }
        return empty_editor_;
    }
    bool has_open_tab() const {
        return active_tab_ >= 0 && active_tab_ < static_cast<int>(tabs_.size());
    }
    bool any_tab_dirty() const {
        for (const auto& t : tabs_) {
            if (t.is_dirty()) return true;
        }
        return false;
    }
    CommandRunner runner_;
    ProjectConfig project_;

    ScreenMode screen_ = ScreenMode::Welcome;
    FocusPane focus_ = FocusPane::Editor;
    Lang lang_ = Lang::En;
    bool show_tree_ = true;
    bool running_ = true;
    bool needs_redraw_ = true;
    bool follow_cursor_ = true;

    std::vector<std::string> term_lines_;
    std::string term_partial_line_;
    std::string term_input_buf_;
    bool streamed_live_ = false;
    int term_scroll_ = 0;
    std::string status_msg_;

    ModalKind modal_ = ModalKind::None;
    std::string modal_input_;
    std::string last_search_;

    // Welcome screen state
    std::vector<std::string> recent_projects_;
    int welcome_sel_ = 0;

    // File browser state
    struct BrowserEntry {
        std::string name;
        std::string full_path;
        bool is_dir = false;
        bool is_parent = false;
        bool is_open_current = false;
        bool is_f1ux = false;
    };
    std::string fb_dir_;
    std::vector<BrowserEntry> fb_entries_;
    int fb_sel_ = 0;
    int fb_scroll_ = 0;
    ScreenMode fb_return_screen_ = ScreenMode::Welcome;

    // Toolchain & Updates
    std::string f1ux_bin_;
    bool installing_compiler_ = false;
    UpdateInfo update_info_;
    std::atomic<bool> update_checking_{false};
    std::atomic<bool> update_ready_{false};
    std::mutex update_mutex_;
    UpdateInfo pending_update_;
    std::thread update_thread_;

    void open_path(const std::string& path);
    void open_file_in_tab(const std::string& path);
    void close_tab(int idx);
    void render_tab_bar(std::string& out, int x, int y, int w);
    bool handle_tab_bar_click(int mx, int x, int w);
    void start_update_check();
    void poll_update_check();
    void start_compiler_install();
    bool ensure_compiler_ready();
    std::string quoted_f1ux() const;

    void handle_event(const KeyEvent& ev);
    void handle_welcome_event(const KeyEvent& ev);
    void handle_welcome_mouse(const KeyEvent& ev);
    void handle_browser_event(const KeyEvent& ev);
    void handle_browser_mouse(const KeyEvent& ev);
    void handle_modal_event(const KeyEvent& ev);
    void handle_mouse_event(const KeyEvent& ev);
    void handle_tree_event(const KeyEvent& ev);
    void handle_editor_event(const KeyEvent& ev);
    void handle_terminal_event(const KeyEvent& ev);

    void activate_welcome_item(int idx);

    void action_save_and_check();
    void action_run();
    void action_build_release();
    void action_bench();
    void action_quit();

    void append_term_line(const std::string& line);
    void poll_runner();

    void render();
    void render_welcome(std::string& out, int w, int h);
    void render_browser(std::string& out, int w, int h);
    void render_box(std::string& out, int x, int y, int w, int h, const std::string& title, bool active);

    void open_file_browser(const std::string& start_dir);
    void refresh_file_browser();
    void activate_browser_item(int idx);
    void print_exit_banner(bool from_workspace) const;
    void render_tree(std::string& out, int x, int y, int w, int h);
    void render_editor(std::string& out, int x, int y, int w, int h, int& out_cursor_r, int& out_cursor_c, bool& out_cursor_vis);
    void render_terminal(std::string& out, int x, int y, int w, int h, int& out_cursor_r, int& out_cursor_c, bool& out_cursor_vis);
    void render_status_bar(std::string& out, int y, int w);
    void render_modal(std::string& out, int screen_w, int screen_h, int& out_cursor_r, int& out_cursor_c, bool& out_cursor_vis);

    int editor_gutter_width() const;
    std::string project_working_dir() const;
    bool has_project_file() const;
};

} // namespace f1ux_tui
