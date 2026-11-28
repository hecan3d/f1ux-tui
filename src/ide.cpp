#include "ide.hpp"
#include "syntax.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <filesystem>

namespace fs = std::filesystem;

namespace f1ux_tui {

namespace {

// Industrial Dark Palette
constexpr ColorRGB kBgMain     { 17,  19,  23}; // #111317
constexpr ColorRGB kBgPanel    { 13,  15,  18}; // #0D0F12
constexpr ColorRGB kBgCurLine  { 26,  29,  36}; // #1A1D24
constexpr ColorRGB kBgSelect   { 38,  48,  66}; // #263042
constexpr ColorRGB kBgStatus   { 22,  26,  33}; // #161A21
constexpr ColorRGB kBorderNorm { 45,  51,  59}; // #2D333B
constexpr ColorRGB kBorderAct  {224, 138,  60}; // #E08A3C (Industrial Amber)
constexpr ColorRGB kFgMain     {216, 222, 233}; // #D8DEE9
constexpr ColorRGB kFgMuted    {110, 118, 129}; // #6E7681
constexpr ColorRGB kFgAccent   {224, 138,  60}; // #E08A3C
constexpr ColorRGB kFgErr      {248,  81,  73}; // #F85149
constexpr ColorRGB kFgOk       { 63, 185,  80}; // #3FB950
constexpr ColorRGB kFgF1ux     {121, 192, 255}; // #79C0FF

constexpr int kWelcomeActionCount = 5;

int codepoint_display_width(uint32_t cp) {
    if ((cp >= 0x1100 && cp <= 0x115F) ||
        (cp >= 0x2E80 && cp <= 0x9FFF) ||
        (cp >= 0xAC00 && cp <= 0xD7AF) ||
        (cp >= 0xF900 && cp <= 0xFAFF) ||
        (cp >= 0xFE10 && cp <= 0xFE19) ||
        (cp >= 0xFE30 && cp <= 0xFE6F) ||
        (cp >= 0xFF00 && cp <= 0xFF60) ||
        (cp >= 0xFFE0 && cp <= 0xFFE6)) {
        return 2;
    }
    return 1;
}

int utf8_display_width(const std::string& s) {
    int w = 0;
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        uint32_t cp = c;
        size_t len = 1;
        if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
            len = 2;
            cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3F);
        } else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
            len = 3;
            cp = ((c & 0x0F) << 12) | ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(s[i + 2]) & 0x3F);
        } else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
            len = 4;
            cp = ((c & 0x07) << 18) | ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 12) |
                 ((static_cast<unsigned char>(s[i + 2]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(s[i + 3]) & 0x3F);
        }
        w += codepoint_display_width(cp);
        i += len;
    }
    return w;
}

void append_utf8_substr_padded(std::string& out, const std::string& s, int start_char, int max_cols) {
    if (max_cols <= 0) return;
    size_t byte_pos = Editor::utf8_byte_offset(s, start_char);
    int cols = 0;
    size_t i = byte_pos;
    while (i < s.size() && cols < max_cols) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        uint32_t cp = c;
        size_t len = 1;
        if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
            len = 2;
            cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3F);
        } else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
            len = 3;
            cp = ((c & 0x0F) << 12) | ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(s[i + 2]) & 0x3F);
        } else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
            len = 4;
            cp = ((c & 0x07) << 18) | ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 12) |
                 ((static_cast<unsigned char>(s[i + 2]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(s[i + 3]) & 0x3F);
        }
        int cw = codepoint_display_width(cp);
        if (cols + cw > max_cols) break;
        out.append(s.data() + i, len);
        i += len;
        cols += cw;
    }
    while (cols < max_cols) {
        out.push_back(' ');
        ++cols;
    }
}

bool is_f1xproj_path(const fs::path& p) {
    std::string ext = p.extension().string();
    for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return ext == ".f1xproj";
}

} // namespace

Ide::Ide(const std::string& initial_path) {
    lang_ = load_saved_lang();
    recent_projects_ = RecentProjects::load();
    f1ux_bin_ = Toolchain::find_f1ux_binary();
    start_update_check();

    if (!initial_path.empty()) {
        open_path(initial_path);
    } else {
        screen_ = ScreenMode::Welcome;
    }

    append_term_line("F1ux TUI IDE v" + std::string(kAppVersion) + " ready. Ctrl+S: Check | F5: Run | F6: Rel | F7: Bench | Ctrl+F: Find | Ctrl+H: Home");
}

Ide::~Ide() {
    if (update_thread_.joinable()) {
        update_thread_.join();
    }
}

void Ide::open_file_in_tab(const std::string& path) {
    std::error_code ec;
    fs::path canon = fs::weakly_canonical(fs::path(path), ec);
    std::string target = ec ? path : canon.string();

    for (int i = 0; i < static_cast<int>(tabs_.size()); ++i) {
        fs::path tp = fs::weakly_canonical(fs::path(tabs_[i].file_path()), ec);
        std::string tstr = ec ? tabs_[i].file_path() : tp.string();
        if (tstr == target) {
            active_tab_ = i;
            focus_ = FocusPane::Editor;
            follow_cursor_ = true;
            return;
        }
    }

    Editor ed;
    std::string err;
    if (fs::exists(path, ec)) {
        if (!ed.load_file(path, err)) {
            status_msg_ = err;
            return;
        }
    } else {
        ed.new_file(path);
    }
    tabs_.push_back(std::move(ed));
    active_tab_ = static_cast<int>(tabs_.size()) - 1;
    focus_ = FocusPane::Editor;
    follow_cursor_ = true;
}

void Ide::close_tab(int idx) {
    if (idx < 0 || idx >= static_cast<int>(tabs_.size())) return;
    tabs_.erase(tabs_.begin() + idx);
    if (tabs_.empty()) {
        active_tab_ = -1;
        focus_ = FocusPane::Tree;
    } else if (active_tab_ >= static_cast<int>(tabs_.size())) {
        active_tab_ = static_cast<int>(tabs_.size()) - 1;
    }
}

void Ide::open_path(const std::string& path) {
    std::error_code ec;
    fs::path p(path);
    project_ = ProjectConfig{};
    tabs_.clear();
    active_tab_ = -1;

    if (fs::is_regular_file(p, ec) && is_f1xproj_path(p)) {
        std::string err;
        if (load_f1xproj(p.string(), project_, err)) {
            tree_.set_root(project_.root_dir);
            fs::path entry_p = fs::path(project_.root_dir) / project_.entry;
            open_file_in_tab(entry_p.string());
            RecentProjects::add(p.string());
            recent_projects_ = RecentProjects::load();
            status_msg_ = "Project: " + project_.name + " (" + project_.entry + ")";
        } else {
            status_msg_ = err;
        }
    } else if (fs::is_directory(p, ec)) {
        tree_.set_root(p.string());
        fs::path proj_file = p / "project.f1xproj";
        if (fs::exists(proj_file, ec)) {
            std::string err;
            if (load_f1xproj(proj_file.string(), project_, err)) {
                status_msg_ = "Project: " + project_.name;
            }
        }
        RecentProjects::add(p.string());
        recent_projects_ = RecentProjects::load();
        focus_ = FocusPane::Tree;
    } else {
        fs::path parent = p.has_parent_path() ? p.parent_path() : fs::path(".");
        if (parent.empty()) parent = ".";
        tree_.set_root(parent.string());
        open_file_in_tab(p.string());
        if (fs::exists(p, ec)) {
            RecentProjects::add(p.string());
            recent_projects_ = RecentProjects::load();
        }
    }

    screen_ = ScreenMode::Workspace;
    follow_cursor_ = true;
}

void Ide::start_update_check() {
    if (update_checking_.load()) return;
    if (update_thread_.joinable()) update_thread_.join();
    update_checking_.store(true);
    update_info_.message = "Checking for updates...";
    update_thread_ = std::thread([this]() {
        UpdateInfo res = Toolchain::check_for_updates();
        {
            std::lock_guard<std::mutex> lock(update_mutex_);
            pending_update_ = std::move(res);
            update_ready_.store(true);
        }
        update_checking_.store(false);
    });
}

void Ide::poll_update_check() {
    if (!update_ready_.load()) return;
    std::lock_guard<std::mutex> lock(update_mutex_);
    if (!update_ready_.load()) return;
    update_info_ = std::move(pending_update_);
    update_ready_.store(false);
    if (update_info_.update_available) {
        status_msg_ = update_info_.message;
        append_term_line("[UPDATE] " + update_info_.message);
    }
    needs_redraw_ = true;
}

void Ide::start_compiler_install() {
    if (runner_.is_running()) {
        status_msg_ = "Another command is already running";
        return;
    }
    installing_compiler_ = true;
    status_msg_ = "Cloning & building f1ux compiler from GitHub...";
    append_term_line("[TOOLCHAIN] Installing f1ux from https://github.com/hecan3d/f1ux.git ...");
    runner_.run_async(Toolchain::build_install_command(), "", false);
}

bool Ide::ensure_compiler_ready() {
    if (f1ux_bin_.empty()) {
        f1ux_bin_ = Toolchain::find_f1ux_binary();
    }
    if (!f1ux_bin_.empty()) return true;

    modal_ = ModalKind::InstallCompiler;
    status_msg_ = "f1ux compiler not found";
    return false;
}

std::string Ide::quoted_f1ux() const {
    if (f1ux_bin_.empty()) return "f1ux";
    if (f1ux_bin_.find(' ') != std::string::npos) {
        return "\"" + f1ux_bin_ + "\"";
    }
    return f1ux_bin_;
}

int Ide::run() {
    if (!term_.init()) {
        std::fprintf(stderr, "Failed to initialize terminal.\n");
        return 1;
    }

    while (running_) {
        poll_runner();
        poll_update_check();

        if (needs_redraw_) {
            render();
            needs_redraw_ = false;
        }

        KeyEvent ev;
        if (term_.poll_event(ev, 50)) {
            if (ev.key == Key::Resize) {
                needs_redraw_ = true;
            } else if (ev.key != Key::None) {
                handle_event(ev);
                needs_redraw_ = true;
            }
        }
    }

    term_.shutdown();
    print_exit_banner(screen_ == ScreenMode::Workspace);
    return 0;
}

void Ide::append_term_line(const std::string& line) {
    term_lines_.push_back(line);
    if (term_lines_.size() > 2000) {
        term_lines_.erase(term_lines_.begin(), term_lines_.begin() + 500);
    }
    term_scroll_ = std::max(0, static_cast<int>(term_lines_.size()) - 1);
}

void Ide::poll_runner() {
    std::string chunk;
    if (runner_.poll_live_output(chunk)) {
        streamed_live_ = true;
        for (char c : chunk) {
            if (c == '\r') continue;
            if (c == '\n') {
                append_term_line(term_partial_line_);
                term_partial_line_.clear();
            } else {
                term_partial_line_.push_back(c);
            }
        }
        needs_redraw_ = true;
    }

    CommandResult res;
    if (!runner_.poll_result(res)) return;

    if (!streamed_live_) {
        append_term_line("$ " + res.command);
        for (const auto& ln : res.output_lines) {
            append_term_line(ln);
        }
    } else {
        if (!term_partial_line_.empty()) {
            append_term_line(term_partial_line_);
            term_partial_line_.clear();
        }
        streamed_live_ = false;
    }
    term_input_buf_.clear();

    if (installing_compiler_) {
        installing_compiler_ = false;
        if (res.exit_code == 0) {
            f1ux_bin_ = Toolchain::find_f1ux_binary();
            if (!f1ux_bin_.empty()) {
                status_msg_ = "f1ux compiler built: " + f1ux_bin_;
                append_term_line("[OK] Compiler ready: " + f1ux_bin_);
            } else {
                status_msg_ = "Build finished, but f1ux binary not found";
                append_term_line("[ERR] Build finished, binary not found in ~/.f1ux");
            }
        } else {
            status_msg_ = "Compiler build failed (exit " + std::to_string(res.exit_code) + ")";
            append_term_line("[ERR] Compiler build failed. Check git/cmake/C++ toolchain.");
        }
        needs_redraw_ = true;
        return;
    }

    if (res.is_check) {
        active_editor().clear_errors();
        for (const auto& d : res.diagnostics) {
            active_editor().set_line_error(d.line, d.message);
        }
        if (res.exit_code == 0 && res.diagnostics.empty()) {
            status_msg_ = "Check OK (0 errors)";
            append_term_line("[OK] Check passed.");
        } else {
            status_msg_ = "Check failed (" + std::to_string(res.diagnostics.size()) + " diagnostic(s))";
            append_term_line("[ERR] Exit code: " + std::to_string(res.exit_code));
        }
    } else {
        if (res.exit_code == 0) {
            status_msg_ = "Done (exit 0)";
            append_term_line("[OK] Exit code: 0");
        } else {
            status_msg_ = "Failed (exit " + std::to_string(res.exit_code) + ")";
            append_term_line("[ERR] Exit code: " + std::to_string(res.exit_code));
        }
    }
    needs_redraw_ = true;
}

std::string Ide::project_working_dir() const {
    if (project_.loaded && !project_.root_dir.empty()) return project_.root_dir;
    if (!tree_.root().empty()) return tree_.root();
    if (!active_editor().file_path().empty()) {
        return fs::path(active_editor().file_path()).parent_path().string();
    }
    return ".";
}

bool Ide::has_project_file() const {
    std::error_code ec;
    return project_.loaded || fs::exists(fs::path(project_working_dir()) / "project.f1xproj", ec);
}

void Ide::action_save_and_check() {
    if (active_editor().file_path().empty()) {
        modal_ = ModalKind::CreateFile;
        modal_input_ = "main.f1x";
        status_msg_ = "Enter filename to save";
        return;
    }
    std::string err;
    if (!active_editor().save_file(err)) {
        status_msg_ = err;
        append_term_line("[ERR] " + err);
        return;
    }
    if (!ensure_compiler_ready()) return;

    status_msg_ = "Saved. Running f1ux check...";
    std::string cmd = quoted_f1ux() + " check \"" + active_editor().file_path() + "\"";
    runner_.run_async(cmd, project_working_dir(), true);
}

void Ide::action_run() {
    if (!active_editor().file_path().empty() && active_editor().is_dirty()) {
        std::string err;
        if (!active_editor().save_file(err)) {
            status_msg_ = err;
            return;
        }
    }
    if (!ensure_compiler_ready()) return;

    std::string cmd;
    if (has_project_file()) {
        cmd = quoted_f1ux() + " run";
    } else if (!active_editor().file_path().empty()) {
        cmd = quoted_f1ux() + " run \"" + active_editor().file_path() + "\"";
    } else {
        cmd = quoted_f1ux() + " run";
    }
    status_msg_ = "Running...";
    term_input_buf_.clear();
    term_partial_line_.clear();
    streamed_live_ = false;
    append_term_line("$ " + cmd);
    focus_ = FocusPane::Terminal;
    runner_.run_async(cmd, project_working_dir(), false);
}

void Ide::action_build_release() {
    if (!active_editor().file_path().empty() && active_editor().is_dirty()) {
        std::string err;
        active_editor().save_file(err);
    }
    if (!ensure_compiler_ready()) return;

    status_msg_ = "Building release...";
    term_input_buf_.clear();
    term_partial_line_.clear();
    streamed_live_ = false;
    append_term_line("$ " + quoted_f1ux() + " build --release");
    runner_.run_async(quoted_f1ux() + " build --release", project_working_dir(), false);
}

void Ide::action_bench() {
    if (active_editor().file_path().empty()) {
        status_msg_ = "No active file for bench";
        return;
    }
    if (active_editor().is_dirty()) {
        std::string err;
        active_editor().save_file(err);
    }
    if (!ensure_compiler_ready()) return;

    status_msg_ = "Benchmarking...";
    std::string cmd = quoted_f1ux() + " bench \"" + active_editor().file_path() + "\"";
    term_input_buf_.clear();
    term_partial_line_.clear();
    streamed_live_ = false;
    append_term_line("$ " + cmd);
    runner_.run_async(cmd, project_working_dir(), false);
}

void Ide::action_quit() {
    if (screen_ == ScreenMode::Workspace && any_tab_dirty()) {
        modal_ = ModalKind::ConfirmQuit;
        modal_input_.clear();
    } else {
        running_ = false;
    }
}

void Ide::handle_event(const KeyEvent& ev) {
    if (modal_ != ModalKind::None) {
        handle_modal_event(ev);
        return;
    }

    if (ev.key == Key::CtrlChar && ev.ctrl == 'Q') {
        action_quit();
        return;
    }
    if (ev.key == Key::F9) {
        lang_ = next_lang(lang_);
        save_lang(lang_);
        return;
    }

    if (screen_ == ScreenMode::Welcome) {
        if (ev.key == Key::MouseDown || ev.key == Key::MouseWheelUp || ev.key == Key::MouseWheelDown) {
            handle_welcome_mouse(ev);
            return;
        }
        handle_welcome_event(ev);
        return;
    }

    if (screen_ == ScreenMode::FileBrowser) {
        if (ev.key == Key::MouseDown || ev.key == Key::MouseWheelUp || ev.key == Key::MouseWheelDown) {
            handle_browser_mouse(ev);
            return;
        }
        handle_browser_event(ev);
        return;
    }

    if (ev.key == Key::MouseDown || ev.key == Key::MouseDrag ||
        ev.key == Key::MouseUp || ev.key == Key::MouseWheelUp ||
        ev.key == Key::MouseWheelDown) {
        handle_mouse_event(ev);
        return;
    }

    // Global Workspace shortcuts
    if (ev.key == Key::CtrlChar) {
        if (ev.ctrl == 'H') {
            screen_ = ScreenMode::Welcome;
            recent_projects_ = RecentProjects::load();
            return;
        }
        if (ev.ctrl == 'S') { action_save_and_check(); return; }
        if (ev.ctrl == 'F') {
            modal_ = ModalKind::FindText;
            modal_input_ = last_search_;
            return;
        }
        if (ev.ctrl == 'G') {
            modal_ = ModalKind::GotoLine;
            modal_input_.clear();
            return;
        }
        if (ev.ctrl == 'W') {
            if (has_open_tab()) close_tab(active_tab_);
            return;
        }
        if (ev.ctrl == 'B') {
            show_tree_ = !show_tree_;
            if (!show_tree_ && focus_ == FocusPane::Tree) {
                focus_ = FocusPane::Editor;
            }
            return;
        }
    }
    if (ev.key == Key::F3 && !last_search_.empty()) {
        if (!active_editor().find_next(last_search_, true)) {
            status_msg_ = "Not found: " + last_search_;
        } else {
            follow_cursor_ = true;
        }
        return;
    }
    if (ev.key == Key::F4 && !tabs_.empty()) {
        active_tab_ = (active_tab_ + 1) % static_cast<int>(tabs_.size());
        focus_ = FocusPane::Editor;
        return;
    }
    if (ev.key == Key::F5) { action_run(); return; }
    if (ev.key == Key::F6) { action_build_release(); return; }
    if (ev.key == Key::F7) { action_bench(); return; }
    if (ev.key == Key::F1) {
        if (focus_ == FocusPane::Editor) {
            focus_ = show_tree_ ? FocusPane::Tree : FocusPane::Terminal;
        } else if (focus_ == FocusPane::Tree) {
            focus_ = FocusPane::Terminal;
        } else {
            focus_ = FocusPane::Editor;
        }
        return;
    }

    switch (focus_) {
        case FocusPane::Tree:     handle_tree_event(ev); break;
        case FocusPane::Editor:   handle_editor_event(ev); break;
        case FocusPane::Terminal: handle_terminal_event(ev); break;
    }
}

void Ide::activate_welcome_item(int idx) {
    if (idx == 0) {
        modal_ = ModalKind::CreateProject;
        modal_input_ = "my_f1ux_app";
    } else if (idx == 1) {
        std::string start = ".";
        if (!recent_projects_.empty()) {
            std::error_code ec;
            fs::path rp(recent_projects_[0]);
            if (fs::is_directory(rp, ec)) start = rp.string();
            else if (rp.has_parent_path() && fs::is_directory(rp.parent_path(), ec)) start = rp.parent_path().string();
        }
        open_file_browser(start);
    } else if (idx == 2) {
        start_update_check();
    } else if (idx == 3) {
        start_compiler_install();
    } else if (idx == 4) {
        lang_ = next_lang(lang_);
        save_lang(lang_);
    } else {
        int rec_idx = idx - kWelcomeActionCount;
        if (rec_idx >= 0 && rec_idx < static_cast<int>(recent_projects_.size())) {
            open_path(recent_projects_[rec_idx]);
        }
    }
}

void Ide::handle_welcome_event(const KeyEvent& ev) {
    int total_items = kWelcomeActionCount + static_cast<int>(recent_projects_.size());
    if (ev.key == Key::Up) {
        welcome_sel_ = (welcome_sel_ > 0) ? welcome_sel_ - 1 : total_items - 1;
        return;
    }
    if (ev.key == Key::Down) {
        welcome_sel_ = (welcome_sel_ + 1) % total_items;
        return;
    }
    if (ev.key == Key::Enter) {
        activate_welcome_item(welcome_sel_);
        return;
    }
    if (ev.key == Key::Escape && !active_editor().file_path().empty()) {
        screen_ = ScreenMode::Workspace;
        return;
    }
}

void Ide::handle_welcome_mouse(const KeyEvent& ev) {
    TermSize sz = term_.size();
    int total_items = kWelcomeActionCount + static_cast<int>(recent_projects_.size());
    if (ev.key == Key::MouseWheelUp) {
        welcome_sel_ = std::max(0, welcome_sel_ - 1);
        return;
    }
    if (ev.key == Key::MouseWheelDown) {
        welcome_sel_ = std::min(total_items - 1, welcome_sel_ + 1);
        return;
    }
    if (ev.key == Key::MouseDown) {
        // Compute same layout coordinates as render_welcome
        int box_w = std::min(72, sz.width - 4);
        int box_x = (sz.width - box_w) / 2;
        int logo_h = 6;
        int menu_y = std::max(2, (sz.height - (logo_h + 14)) / 2) + logo_h + 3;
        if (ev.mouse_x >= box_x && ev.mouse_x < box_x + box_w) {
            for (int i = 0; i < kWelcomeActionCount; ++i) {
                if (ev.mouse_y == menu_y + i) {
                    welcome_sel_ = i;
                    activate_welcome_item(i);
                    return;
                }
            }
            int rec_y = menu_y + kWelcomeActionCount + 2;
            for (int i = 0; i < static_cast<int>(recent_projects_.size()); ++i) {
                if (ev.mouse_y == rec_y + i) {
                    welcome_sel_ = kWelcomeActionCount + i;
                    activate_welcome_item(welcome_sel_);
                    return;
                }
            }
        }
    }
}

void Ide::handle_mouse_event(const KeyEvent& ev) {
    TermSize sz = term_.size();
    int w = sz.width;
    int h = sz.height;
    int work_h = std::max(6, h - 1);
    int tree_w = show_tree_ ? std::max(18, w / 5) : 0;
    int right_x = tree_w;
    int term_h = std::max(5, work_h / 4);
    int ed_h = std::max(4, work_h - term_h);

    int mx = ev.mouse_x;
    int my = ev.mouse_y;

    if (ev.key == Key::MouseWheelUp || ev.key == Key::MouseWheelDown) {
        int delta = (ev.key == Key::MouseWheelUp) ? -3 : 3;
        if (show_tree_ && mx < tree_w && my < work_h) {
            if (delta < 0) tree_.move_up();
            else tree_.move_down();
        } else if (mx >= right_x && my < ed_h) {
            active_editor().scroll_by(delta);
            follow_cursor_ = false;
        } else if (mx >= right_x && my >= ed_h && my < work_h) {
            term_scroll_ = std::clamp(term_scroll_ + delta, 0, std::max(0, static_cast<int>(term_lines_.size()) - 1));
        }
        return;
    }

    if (ev.key == Key::MouseUp) {
        return;
    }

    if (ev.key == Key::MouseDown && show_tree_ && mx < tree_w && my < work_h) {
        focus_ = FocusPane::Tree;
        int inner_row = my - 1;
        if (inner_row >= 0 && inner_row < work_h - 2) {
            int idx = tree_.scroll() + inner_row;
            if (idx >= 0 && idx < static_cast<int>(tree_.entries().size())) {
                tree_.select_index(idx);
                const TreeEntry* e = tree_.current_entry();
                if (e) {
                    if (e->is_dir) {
                        tree_.toggle_expand_selected();
                    } else if (is_f1xproj_path(fs::path(e->full_path))) {
                        open_path(e->full_path);
                    } else {
                        open_file_in_tab(e->full_path);
                        status_msg_ = "Opened " + e->name;
                    }
                }
            }
        }
        return;
    }

    if (ev.key == Key::MouseDown && mx >= right_x && my == 0) {
        handle_tab_bar_click(mx, right_x, w - tree_w);
        return;
    }

    if (ev.key == Key::MouseDown && mx >= right_x && my >= ed_h && my < work_h) {
        focus_ = FocusPane::Terminal;
        return;
    }

    if (((ev.key == Key::MouseDown && mx >= right_x && my >= 1 && my < ed_h) ||
         (ev.key == Key::MouseDrag && focus_ == FocusPane::Editor)) && has_open_tab()) {
        focus_ = FocusPane::Editor;
        int gutter_w = editor_gutter_width();
        int code_x0 = right_x + 1 + gutter_w;
        int code_y0 = 2;
        int rel_r = std::clamp(my - code_y0, 0, std::max(0, ed_h - 4));
        int rel_c = std::max(0, mx - code_x0);

        int target_row = active_editor().scroll_row() + rel_r;
        int target_col = active_editor().scroll_col() + rel_c;
        bool extend = (ev.key == Key::MouseDrag) || ev.shift;
        active_editor().set_cursor_pos(target_row, target_col, extend);
        follow_cursor_ = true;
        return;
    }
}

void Ide::handle_modal_event(const KeyEvent& ev) {
    if (ev.key == Key::Escape) {
        modal_ = ModalKind::None;
        modal_input_.clear();
        return;
    }

    if (modal_ == ModalKind::ConfirmQuit) {
        if (ev.key == Key::Char && !ev.utf8.empty()) {
            char c = static_cast<char>(std::tolower(static_cast<unsigned char>(ev.utf8[0])));
            if (c == 'y') {
                std::string err;
                if (active_editor().file_path().empty()) {
                    modal_ = ModalKind::CreateFile;
                    modal_input_ = "main.f1x";
                    return;
                }
                if (active_editor().save_file(err)) {
                    running_ = false;
                } else {
                    status_msg_ = err;
                    modal_ = ModalKind::None;
                }
            } else if (c == 'n') {
                running_ = false;
            }
        }
        return;
    }

    if (modal_ == ModalKind::InstallCompiler) {
        if (ev.key == Key::Char && !ev.utf8.empty()) {
            char c = static_cast<char>(std::tolower(static_cast<unsigned char>(ev.utf8[0])));
            if (c == 'y') {
                modal_ = ModalKind::None;
                start_compiler_install();
            } else if (c == 'n') {
                modal_ = ModalKind::None;
            }
        }
        return;
    }

    if (modal_ == ModalKind::ConfirmDelete) {
        if (ev.key == Key::Char && !ev.utf8.empty()) {
            char c = static_cast<char>(std::tolower(static_cast<unsigned char>(ev.utf8[0])));
            if (c == 'y') {
                std::string err;
                if (!tree_.delete_selected(err)) {
                    status_msg_ = err;
                } else {
                    status_msg_ = "Deleted.";
                }
                modal_ = ModalKind::None;
            } else if (c == 'n') {
                modal_ = ModalKind::None;
            }
        }
        return;
    }

    if (ev.key == Key::Enter) {
        std::string err;
        std::string out_path;
        if (modal_ == ModalKind::CreateFile) {
            if (tree_.create_file(modal_input_, out_path, err)) {
                open_file_in_tab(out_path);
                status_msg_ = "Created " + fs::path(out_path).filename().string();
            } else {
                status_msg_ = err;
            }
        } else if (modal_ == ModalKind::RenameFile) {
            if (tree_.rename_selected(modal_input_, out_path, err)) {
                status_msg_ = "Renamed to " + fs::path(out_path).filename().string();
            } else {
                status_msg_ = err;
            }
        } else if (modal_ == ModalKind::CreateProject) {
            std::string entry_path;
            if (create_f1ux_project(modal_input_, "", entry_path, err)) {
                open_path((fs::path(modal_input_) / "project.f1xproj").string());
            } else {
                status_msg_ = err;
            }
        } else if (modal_ == ModalKind::OpenPath) {
            if (!modal_input_.empty()) {
                open_path(modal_input_);
            }
        } else if (modal_ == ModalKind::FindText) {
            last_search_ = modal_input_;
            if (!active_editor().find_next(last_search_, false)) {
                status_msg_ = "Not found: " + last_search_;
            } else {
                follow_cursor_ = true;
                status_msg_ = "Found: " + last_search_;
            }
        } else if (modal_ == ModalKind::GotoLine) {
            int ln = 0;
            try { ln = std::stoi(modal_input_); } catch (...) {}
            if (ln > 0) {
                active_editor().goto_line(ln);
                follow_cursor_ = true;
                status_msg_ = "Line " + std::to_string(ln);
            }
        }
        modal_ = ModalKind::None;
        modal_input_.clear();
        return;
    }

    if (ev.key == Key::Backspace) {
        if (!modal_input_.empty()) {
            while (!modal_input_.empty() && (static_cast<unsigned char>(modal_input_.back()) & 0xC0) == 0x80) {
                modal_input_.pop_back();
            }
            if (!modal_input_.empty()) modal_input_.pop_back();
        }
        return;
    }

    if (ev.key == Key::Char) {
        modal_input_ += ev.utf8;
    }
}

void Ide::handle_tree_event(const KeyEvent& ev) {
    if (ev.key == Key::Escape) {
        focus_ = FocusPane::Editor;
        return;
    }
    if (ev.key == Key::Up) { tree_.move_up(); return; }
    if (ev.key == Key::Down) { tree_.move_down(); return; }
    if (ev.key == Key::Enter) {
        const TreeEntry* e = tree_.current_entry();
        if (!e) return;
        if (e->is_dir) {
            tree_.toggle_expand_selected();
        } else if (is_f1xproj_path(fs::path(e->full_path))) {
            open_path(e->full_path);
        } else {
            open_file_in_tab(e->full_path);
            status_msg_ = "Opened " + e->name;
        }
        return;
    }
    if (ev.key == Key::F2 || (ev.key == Key::Char && ev.utf8 == "r")) {
        const TreeEntry* e = tree_.current_entry();
        if (e) {
            modal_ = ModalKind::RenameFile;
            modal_input_ = e->name;
        }
        return;
    }
    if (ev.key == Key::Delete || (ev.key == Key::Char && ev.utf8 == "d")) {
        if (tree_.current_entry()) {
            modal_ = ModalKind::ConfirmDelete;
        }
        return;
    }
    if (ev.key == Key::Char && ev.utf8 == "n") {
        modal_ = ModalKind::CreateFile;
        modal_input_.clear();
        return;
    }
}

void Ide::handle_editor_event(const KeyEvent& ev) {
    if (!has_open_tab()) return;
    follow_cursor_ = true;
    TermSize sz = term_.size();
    int term_h = std::max(5, (sz.height - 1) / 4);
    int ed_h = std::max(5, (sz.height - 1) - term_h) - 2;

    if (ev.key == Key::CtrlChar) {
        if (ev.ctrl == 'A') {
            active_editor().select_all();
            return;
        }
        if (ev.ctrl == 'C') {
            if (active_editor().has_selection()) {
                Terminal::clipboard_set(active_editor().selected_text());
                status_msg_ = "Copied";
            }
            return;
        }
        if (ev.ctrl == 'X') {
            if (active_editor().has_selection()) {
                Terminal::clipboard_set(active_editor().selected_text());
                active_editor().delete_selection();
                status_msg_ = "Cut";
            }
            return;
        }
        if (ev.ctrl == 'V') {
            std::string clip = Terminal::clipboard_get();
            if (!clip.empty()) {
                active_editor().insert_utf8(clip);
                status_msg_ = "Pasted";
            }
            return;
        }
    }

    switch (ev.key) {
        case Key::Up:       active_editor().move_up(ev.shift); break;
        case Key::Down:     active_editor().move_down(ev.shift); break;
        case Key::Left:     active_editor().move_left(ev.shift); break;
        case Key::Right:    active_editor().move_right(ev.shift); break;
        case Key::Home:     active_editor().move_home(ev.shift); break;
        case Key::End:      active_editor().move_end(ev.shift); break;
        case Key::PageUp:   active_editor().page_up(ed_h, ev.shift); break;
        case Key::PageDown: active_editor().page_down(ed_h, ev.shift); break;
        case Key::Tab:      active_editor().insert_tab(); break;
        case Key::Enter:    active_editor().insert_newline(); break;
        case Key::Backspace:active_editor().backspace(); break;
        case Key::Delete:   active_editor().del(); break;
        case Key::Char:     active_editor().insert_utf8(ev.utf8); break;
        default: break;
    }
}

void Ide::handle_terminal_event(const KeyEvent& ev) {
    if (ev.key == Key::Escape) {
        focus_ = FocusPane::Editor;
        return;
    }
    if (runner_.is_running()) {
        if (ev.key == Key::CtrlChar && ev.ctrl == 'C') {
            runner_.kill_running();
            append_term_line("^C");
            return;
        }
        if (ev.key == Key::Enter) {
            std::string line_echo = term_partial_line_.empty()
                ? ("> " + term_input_buf_)
                : (term_partial_line_ + term_input_buf_);
            append_term_line(line_echo);
            term_partial_line_.clear();
            runner_.send_input(term_input_buf_ + "\n");
            term_input_buf_.clear();
            return;
        }
        if (ev.key == Key::Backspace) {
            if (!term_input_buf_.empty()) {
                while (!term_input_buf_.empty() && (static_cast<unsigned char>(term_input_buf_.back()) & 0xC0) == 0x80) {
                    term_input_buf_.pop_back();
                }
                if (!term_input_buf_.empty()) term_input_buf_.pop_back();
            }
            return;
        }
        if (ev.key == Key::Char) {
            term_input_buf_ += ev.utf8;
            return;
        }
    }
    if (ev.key == Key::Up && term_scroll_ > 0) --term_scroll_;
    if (ev.key == Key::Down && term_scroll_ + 1 < static_cast<int>(term_lines_.size())) ++term_scroll_;
    if (ev.key == Key::PageUp) term_scroll_ = std::max(0, term_scroll_ - 10);
    if (ev.key == Key::PageDown) term_scroll_ = std::min(std::max(0, static_cast<int>(term_lines_.size()) - 1), term_scroll_ + 10);
}

void Ide::render_welcome(std::string& out, int w, int h) {
    // Fill background
    Terminal::append_bg(out, kBgMain.r, kBgMain.g, kBgMain.b);
    for (int r = 0; r < h; ++r) {
        Terminal::append_move(out, r, 0);
        out.append(static_cast<size_t>(w), ' ');
    }

    static const char* kLogo[] = {
        "  ███████╗ ██╗ ██╗   ██╗ ██╗  ██╗",
        "  ██╔════╝███║ ██║   ██║ ╚██╗██╔╝",
        "  █████╗  ╚██║ ██║   ██║  ╚███╔╝ ",
        "  ██╔══╝   ██║ ██║   ██║  ██╔██╗ ",
        "  ██║      ██║ ╚██████╔╝ ██╔╝ ██╗",
        "  ╚═╝      ╚═╝  ╚═════╝  ╚═╝  ╚═╝"
    };
    const int logo_h = 6;
    int top_y = std::max(2, (h - (logo_h + 14)) / 2);

    for (int i = 0; i < logo_h; ++i) {
        int len = Editor::utf8_char_count(kLogo[i]);
        int lx = std::max(0, (w - len) / 2);
        Terminal::append_move(out, top_y + i, lx);
        Terminal::append_fg(out, (i < 3) ? kFgAccent.r : kFgF1ux.r,
                                 (i < 3) ? kFgAccent.g : kFgF1ux.g,
                                 (i < 3) ? kFgAccent.b : kFgF1ux.b);
        out.append(kLogo[i]);
    }

    std::string subtitle = tr(lang_, MsgId::WelcomeSubtitle);
    int sub_x = std::max(0, (w - utf8_display_width(subtitle)) / 2);
    Terminal::append_move(out, top_y + logo_h + 1, sub_x);
    Terminal::append_fg(out, kFgMuted.r, kFgMuted.g, kFgMuted.b);
    out.append(subtitle);

    int box_w = std::min(72, w - 4);
    int box_x = (w - box_w) / 2;
    int menu_y = top_y + logo_h + 3;

    const char* actions[kWelcomeActionCount] = {
        tr(lang_, MsgId::BtnCreateProject),
        tr(lang_, MsgId::BtnOpenPath),
        tr(lang_, MsgId::BtnCheckUpdates),
        tr(lang_, MsgId::BtnInstallCompiler),
        tr(lang_, MsgId::BtnLanguage)
    };

    for (int i = 0; i < kWelcomeActionCount; ++i) {
        bool sel = (welcome_sel_ == i);
        Terminal::append_move(out, menu_y + i, box_x);
        ColorRGB bg = sel ? kBgSelect : kBgPanel;
        ColorRGB fg = sel ? kFgAccent : kFgMain;
        Terminal::append_bg(out, bg.r, bg.g, bg.b);
        Terminal::append_fg(out, fg.r, fg.g, fg.b);
        if (sel) Terminal::append_bold(out);
        std::string label = (sel ? "▸ " : "  ") + std::string(actions[i]);
        append_utf8_substr_padded(out, label, 0, box_w);
        Terminal::append_reset(out);
        Terminal::append_bg(out, kBgMain.r, kBgMain.g, kBgMain.b);
    }

    // Recent projects
    int rec_header_y = menu_y + kWelcomeActionCount + 1;
    Terminal::append_move(out, rec_header_y, box_x);
    Terminal::append_fg(out, kFgMuted.r, kFgMuted.g, kFgMuted.b);
    out.append(tr(lang_, MsgId::RecentProjects));

    int rec_y = rec_header_y + 1;
    if (recent_projects_.empty()) {
        Terminal::append_move(out, rec_y, box_x);
        Terminal::append_fg(out, kFgMuted.r, kFgMuted.g, kFgMuted.b);
        out.append(tr(lang_, MsgId::NoRecentProjects));
    } else {
        for (int i = 0; i < static_cast<int>(recent_projects_.size()); ++i) {
            if (rec_y + i >= h - 4) break;
            int idx = kWelcomeActionCount + i;
            bool sel = (welcome_sel_ == idx);
            Terminal::append_move(out, rec_y + i, box_x);
            ColorRGB bg = sel ? kBgSelect : kBgMain;
            ColorRGB fg = sel ? kFgF1ux : kFgMain;
            Terminal::append_bg(out, bg.r, bg.g, bg.b);
            Terminal::append_fg(out, fg.r, fg.g, fg.b);
            std::string label = (sel ? "▸ " : "  ") + recent_projects_[i];
            append_utf8_substr_padded(out, label, 0, box_w);
        }
    }

    // Bottom info: Compiler + Update status
    int info_y = h - 3;
    Terminal::append_move(out, info_y, box_x);
    Terminal::append_bg(out, kBgMain.r, kBgMain.g, kBgMain.b);
    if (installing_compiler_) {
        Terminal::append_fg(out, kFgAccent.r, kFgAccent.g, kFgAccent.b);
        out.append(tr(lang_, MsgId::CompilerInstalling));
    } else if (!f1ux_bin_.empty()) {
        Terminal::append_fg(out, kFgOk.r, kFgOk.g, kFgOk.b);
        out.append(std::string(tr(lang_, MsgId::CompilerFound)) + f1ux_bin_);
    } else {
        Terminal::append_fg(out, kFgErr.r, kFgErr.g, kFgErr.b);
        out.append(tr(lang_, MsgId::CompilerNotFound));
    }

    Terminal::append_move(out, info_y + 1, box_x);
    if (update_info_.update_available) {
        Terminal::append_fg(out, kFgAccent.r, kFgAccent.g, kFgAccent.b);
    } else {
        Terminal::append_fg(out, kFgMuted.r, kFgMuted.g, kFgMuted.b);
    }
    std::string upd = update_info_.message.empty() ? ("Version: v" + std::string(kAppVersion)) : update_info_.message;
    if (!status_msg_.empty()) upd += "  |  " + status_msg_;
    append_utf8_substr_padded(out, upd, 0, box_w);

    // Status bar
    Terminal::append_move(out, h - 1, 0);
    Terminal::append_bg(out, kBgStatus.r, kBgStatus.g, kBgStatus.b);
    Terminal::append_fg(out, kFgMuted.r, kFgMuted.g, kFgMuted.b);
    append_utf8_substr_padded(out, tr(lang_, MsgId::WelcomeHint), 0, w);
}

void Ide::render_box(std::string& out, int x, int y, int w, int h, const std::string& title, bool active) {
    if (w < 2 || h < 2) return;
    ColorRGB bc = active ? kBorderAct : kBorderNorm;
    ColorRGB bg = kBgPanel;

    Terminal::append_move(out, y, x);
    Terminal::append_bg(out, bg.r, bg.g, bg.b);
    Terminal::append_fg(out, bc.r, bc.g, bc.b);
    out.append("┌");
    int inner_w = w - 2;
    std::string label = title.empty() ? "" : (" " + title + " ");
    int label_chars = utf8_display_width(label);
    if (label_chars > inner_w) label.clear(), label_chars = 0;

    if (label_chars > 0) {
        out.append("─");
        if (active) Terminal::append_bold(out);
        Terminal::append_fg(out, active ? kFgAccent.r : kFgMain.r, active ? kFgAccent.g : kFgMain.g, active ? kFgAccent.b : kFgMain.b);
        out.append(label);
        Terminal::append_reset(out);
        Terminal::append_bg(out, bg.r, bg.g, bg.b);
        Terminal::append_fg(out, bc.r, bc.g, bc.b);
        for (int i = 1 + label_chars; i < inner_w; ++i) out.append("─");
    } else {
        for (int i = 0; i < inner_w; ++i) out.append("─");
    }
    out.append("┐");

    for (int r = 1; r < h - 1; ++r) {
        Terminal::append_move(out, y + r, x);
        out.append("│");
        Terminal::append_move(out, y + r, x + w - 1);
        out.append("│");
    }

    Terminal::append_move(out, y + h - 1, x);
    out.append("└");
    for (int i = 0; i < inner_w; ++i) out.append("─");
    out.append("┘");
}

void Ide::render_tree(std::string& out, int x, int y, int w, int h) {
    std::string title = project_.loaded ? (std::string(tr(lang_, MsgId::PaneProject)) + ": " + project_.name) : tr(lang_, MsgId::PaneProject);
    render_box(out, x, y, w, h, title, focus_ == FocusPane::Tree);
    int inner_w = w - 2;
    int inner_h = h - 2;
    if (inner_w <= 0 || inner_h <= 0) return;

    tree_.ensure_visible(inner_h);
    const auto& entries = tree_.entries();
    int scroll = tree_.scroll();

    for (int row = 0; row < inner_h; ++row) {
        int idx = scroll + row;
        Terminal::append_move(out, y + 1 + row, x + 1);
        if (idx < static_cast<int>(entries.size())) {
            const auto& e = entries[idx];
            bool sel = (idx == tree_.selected());
            ColorRGB bg = sel ? kBgSelect : kBgPanel;
            ColorRGB fg = kFgMain;
            if (e.is_dir) fg = kFgAccent;
            else if (e.is_f1ux_file) fg = kFgF1ux;
            else fg = kFgMuted;

            Terminal::append_bg(out, bg.r, bg.g, bg.b);
            Terminal::append_fg(out, fg.r, fg.g, fg.b);

            std::string line(static_cast<size_t>(std::min(e.depth * 2, 12)), ' ');
            if (e.is_dir) {
                line += e.expanded ? "▾ " : "▸ ";
            } else {
                line += e.is_f1ux_file ? "◆ " : "  ";
            }
            line += e.name;
            append_utf8_substr_padded(out, line, 0, inner_w);
        } else {
            Terminal::append_bg(out, kBgPanel.r, kBgPanel.g, kBgPanel.b);
            out.append(static_cast<size_t>(inner_w), ' ');
        }
    }
}

int Ide::editor_gutter_width() const {
    int total_lines = active_editor().line_count();
    int tmp = total_lines;
    int d = 0;
    while (tmp > 0) { tmp /= 10; ++d; }
    int digits = std::max(3, d);
    return 2 + digits + 2;
}

void Ide::render_editor(std::string& out, int x, int y, int w, int h, int& out_cursor_r, int& out_cursor_c, bool& out_cursor_vis) {
    std::string title = active_editor().file_name() + (active_editor().is_dirty() ? " *" : "");
    render_box(out, x, y, w, h, title, focus_ == FocusPane::Editor);

    int inner_w = w - 2;
    int inner_h = h - 2;
    if (inner_w <= 6 || inner_h <= 0) return;

    int total_lines = active_editor().line_count();
    int gutter_w = editor_gutter_width();
    int digits = gutter_w - 4;
    int code_w = std::max(1, inner_w - gutter_w);

    if (follow_cursor_) {
        active_editor().ensure_visible(inner_h, code_w);
    }

    int scroll_r = active_editor().scroll_row();
    int scroll_c = active_editor().scroll_col();
    const auto& lines = active_editor().lines();
    const auto& errors = active_editor().line_errors();
    auto ml_states = active_editor().compute_multiline_states();

    int sel_r1 = 0, sel_c1 = 0, sel_r2 = 0, sel_c2 = 0;
    bool has_sel = active_editor().selection_range(sel_r1, sel_c1, sel_r2, sel_c2);

    std::vector<TokenKind> tokens;

    for (int row = 0; row < inner_h; ++row) {
        int line_idx = scroll_r + row;
        Terminal::append_move(out, y + 1 + row, x + 1);

        if (line_idx < total_lines) {
            bool is_cur = (line_idx == active_editor().cursor_row());
            bool has_err = errors.count(line_idx + 1) > 0;
            ColorRGB row_bg = is_cur ? kBgCurLine : kBgMain;

            Terminal::append_bg(out, row_bg.r, row_bg.g, row_bg.b);
            if (has_err) {
                Terminal::append_fg(out, kFgErr.r, kFgErr.g, kFgErr.b);
                out.append("● ");
            } else {
                Terminal::append_fg(out, kFgMuted.r, kFgMuted.g, kFgMuted.b);
                out.append("  ");
            }

            char num_buf[16];
            std::snprintf(num_buf, sizeof(num_buf), "%*d ", digits, line_idx + 1);
            if (has_err) {
                Terminal::append_fg(out, kFgErr.r, kFgErr.g, kFgErr.b);
            } else if (is_cur) {
                Terminal::append_fg(out, kFgAccent.r, kFgAccent.g, kFgAccent.b);
            } else {
                Terminal::append_fg(out, kFgMuted.r, kFgMuted.g, kFgMuted.b);
            }
            out.append(num_buf);
            Terminal::append_fg(out, kBorderNorm.r, kBorderNorm.g, kBorderNorm.b);
            out.append("│");

            const std::string& ln = lines[line_idx];
            highlight_f1ux_line(ln, ml_states[line_idx], tokens);

            size_t byte_pos = Editor::utf8_byte_offset(ln, scroll_c);
            int cols = 0;
            size_t i = byte_pos;
            TokenKind prev_kind = static_cast<TokenKind>(255);
            bool prev_sel = false;
            Terminal::append_bg(out, row_bg.r, row_bg.g, row_bg.b);

            while (i < ln.size() && cols < code_w) {
                bool in_sel = false;
                if (has_sel) {
                    if (line_idx > sel_r1 && line_idx < sel_r2) {
                        in_sel = true;
                    } else if (line_idx == sel_r1 && line_idx == sel_r2) {
                        in_sel = (static_cast<int>(i) >= sel_c1 && static_cast<int>(i) < sel_c2);
                    } else if (line_idx == sel_r1) {
                        in_sel = (static_cast<int>(i) >= sel_c1);
                    } else if (line_idx == sel_r2) {
                        in_sel = (static_cast<int>(i) < sel_c2);
                    }
                }
                if (in_sel != prev_sel) {
                    ColorRGB cbg = in_sel ? kBgSelect : row_bg;
                    Terminal::append_bg(out, cbg.r, cbg.g, cbg.b);
                    prev_sel = in_sel;
                }

                TokenKind tk = (i < tokens.size()) ? tokens[i] : TokenKind::Normal;
                if (tk != prev_kind) {
                    ColorRGB fg = token_color(tk);
                    Terminal::append_fg(out, fg.r, fg.g, fg.b);
                    prev_kind = tk;
                }
                unsigned char c = static_cast<unsigned char>(ln[i]);
                size_t len = 1;
                if ((c & 0xE0) == 0xC0) len = 2;
                else if ((c & 0xF0) == 0xE0) len = 3;
                else if ((c & 0xF8) == 0xF0) len = 4;
                if (i + len > ln.size()) len = ln.size() - i;
                out.append(ln.data() + i, len);
                i += len;
                ++cols;
            }
            if (cols < code_w) {
                bool tail_sel = has_sel && (line_idx >= sel_r1 && line_idx < sel_r2);
                if (tail_sel != prev_sel) {
                    ColorRGB cbg = tail_sel ? kBgSelect : row_bg;
                    Terminal::append_bg(out, cbg.r, cbg.g, cbg.b);
                }
                out.append(static_cast<size_t>(code_w - cols), ' ');
            }
        } else {
            Terminal::append_bg(out, kBgMain.r, kBgMain.g, kBgMain.b);
            Terminal::append_fg(out, kFgMuted.r, kFgMuted.g, kFgMuted.b);
            out.append(static_cast<size_t>(gutter_w - 1), ' ');
            Terminal::append_fg(out, kBorderNorm.r, kBorderNorm.g, kBorderNorm.b);
            out.append("│");
            out.append(static_cast<size_t>(code_w), ' ');
        }
    }

    if (focus_ == FocusPane::Editor && modal_ == ModalKind::None) {
        int cur_screen_r = y + 1 + (active_editor().cursor_row() - scroll_r);
        int cur_screen_c = x + 1 + gutter_w + (active_editor().cursor_col_chars() - scroll_c);
        if (cur_screen_r >= y + 1 && cur_screen_r < y + 1 + inner_h &&
            cur_screen_c >= x + 1 + gutter_w && cur_screen_c < x + 1 + inner_w) {
            out_cursor_r = cur_screen_r;
            out_cursor_c = cur_screen_c;
            out_cursor_vis = true;
        }
    }
}

void Ide::render_terminal(std::string& out, int x, int y, int w, int h, int& out_cursor_r, int& out_cursor_c, bool& out_cursor_vis) {
    std::string title = runner_.is_running() ? tr(lang_, MsgId::PaneTerminalRunning) : tr(lang_, MsgId::PaneTerminal);
    render_box(out, x, y, w, h, title, focus_ == FocusPane::Terminal);

    int inner_w = w - 2;
    int inner_h = h - 2;
    if (inner_w <= 0 || inner_h <= 0) return;

    bool has_live_input = runner_.is_running() || !term_partial_line_.empty();
    int total = static_cast<int>(term_lines_.size()) + (has_live_input ? 1 : 0);
    int start = std::max(0, std::min(term_scroll_, std::max(0, total - inner_h)));
    if (term_scroll_ >= static_cast<int>(term_lines_.size()) - 1 && total > inner_h) {
        start = total - inner_h;
    }

    for (int row = 0; row < inner_h; ++row) {
        int idx = start + row;
        Terminal::append_move(out, y + 1 + row, x + 1);
        Terminal::append_bg(out, kBgPanel.r, kBgPanel.g, kBgPanel.b);
        if (idx < static_cast<int>(term_lines_.size())) {
            const std::string& ln = term_lines_[idx];
            ColorRGB fg = kFgMain;
            if (ln.rfind("[ERR]", 0) == 0 || ln.find("error") != std::string::npos || ln.find("Error") != std::string::npos) {
                fg = kFgErr;
            } else if (ln.rfind("[OK]", 0) == 0) {
                fg = kFgOk;
            } else if (ln.rfind("$ ", 0) == 0 || ln.rfind("[TOOLCHAIN]", 0) == 0 || ln.rfind("[UPDATE]", 0) == 0) {
                fg = kFgAccent;
            }
            Terminal::append_fg(out, fg.r, fg.g, fg.b);
            append_utf8_substr_padded(out, ln, 0, inner_w);
        } else if (has_live_input && idx == static_cast<int>(term_lines_.size())) {
            std::string prompt = term_partial_line_.empty() ? "> " : term_partial_line_;
            std::string live_line = prompt + term_input_buf_;
            Terminal::append_fg(out, kFgF1ux.r, kFgF1ux.g, kFgF1ux.b);
            append_utf8_substr_padded(out, live_line, 0, inner_w);
            if (focus_ == FocusPane::Terminal && runner_.is_running() && modal_ == ModalKind::None) {
                int cur_col = x + 1 + std::min(inner_w - 1, utf8_display_width(live_line));
                out_cursor_r = y + 1 + row;
                out_cursor_c = cur_col;
                out_cursor_vis = true;
            }
        } else {
            out.append(static_cast<size_t>(inner_w), ' ');
        }
    }
}

void Ide::render_status_bar(std::string& out, int y, int w) {
    Terminal::append_move(out, y, 0);
    Terminal::append_bg(out, kBgStatus.r, kBgStatus.g, kBgStatus.b);
    Terminal::append_fg(out, kFgAccent.r, kFgAccent.g, kFgAccent.b);

    char pos_buf[64];
    std::snprintf(pos_buf, sizeof(pos_buf), "Ln %d, Col %d", active_editor().cursor_row() + 1, active_editor().cursor_col_chars() + 1);

    std::string left = " " + active_editor().file_name() + (active_editor().is_dirty() ? "*" : "") + "  |  " + pos_buf + "  |  " + tr(lang_, MsgId::StatusIndent);
    if (!status_msg_.empty()) {
        left += "  |  " + status_msg_;
    }

    std::string right = tr(lang_, MsgId::StatusHint);
    int left_chars = utf8_display_width(left);
    int right_chars = utf8_display_width(right);

    if (left_chars + right_chars + 1 <= w) {
        out.append(left);
        out.append(static_cast<size_t>(w - left_chars - right_chars), ' ');
        Terminal::append_fg(out, kFgMuted.r, kFgMuted.g, kFgMuted.b);
        out.append(right);
    } else {
        append_utf8_substr_padded(out, left, 0, w);
    }
}

void Ide::render_modal(std::string& out, int screen_w, int screen_h, int& out_cursor_r, int& out_cursor_c, bool& out_cursor_vis) {
    int mw = std::min(62, screen_w - 4);
    int mh = 5;
    int mx = (screen_w - mw) / 2;
    int my = (screen_h - mh) / 2;
    if (mw < 20 || mh < 5) return;

    std::string title;
    std::string prompt;
    bool text_input = false;

    switch (modal_) {
        case ModalKind::ConfirmQuit:
            title = tr(lang_, MsgId::ModalUnsavedTitle);
            prompt = tr(lang_, MsgId::ModalUnsavedPrompt);
            break;
        case ModalKind::InstallCompiler:
            title = tr(lang_, MsgId::ModalNoCompilerTitle);
            prompt = tr(lang_, MsgId::ModalNoCompilerPrompt);
            break;
        case ModalKind::ConfirmDelete:
            title = tr(lang_, MsgId::ModalDeleteTitle);
            prompt = tr(lang_, MsgId::ModalDeletePrompt);
            break;
        case ModalKind::CreateFile:
            title = tr(lang_, MsgId::ModalNewFileTitle);
            prompt = std::string(tr(lang_, MsgId::PromptName)) + modal_input_;
            text_input = true;
            break;
        case ModalKind::RenameFile:
            title = tr(lang_, MsgId::ModalRenameTitle);
            prompt = std::string(tr(lang_, MsgId::PromptNewName)) + modal_input_;
            text_input = true;
            break;
        case ModalKind::CreateProject:
            title = tr(lang_, MsgId::ModalCreateProjTitle);
            prompt = std::string(tr(lang_, MsgId::PromptProjDir)) + modal_input_;
            text_input = true;
            break;
        case ModalKind::OpenPath:
            title = tr(lang_, MsgId::ModalOpenPathTitle);
            prompt = std::string(tr(lang_, MsgId::PromptPath)) + modal_input_;
            text_input = true;
            break;
        case ModalKind::FindText:
            title = tr(lang_, MsgId::ModalFindTitle);
            prompt = std::string(tr(lang_, MsgId::PromptSearch)) + modal_input_;
            text_input = true;
            break;
        case ModalKind::GotoLine:
            title = tr(lang_, MsgId::ModalGotoTitle);
            prompt = std::string(tr(lang_, MsgId::PromptLineNum)) + modal_input_;
            text_input = true;
            break;
        default:
            return;
    }

    render_box(out, mx, my, mw, mh, title, true);
    for (int r = 1; r < mh - 1; ++r) {
        Terminal::append_move(out, my + r, mx + 1);
        Terminal::append_bg(out, kBgPanel.r, kBgPanel.g, kBgPanel.b);
        out.append(static_cast<size_t>(mw - 2), ' ');
    }
    Terminal::append_move(out, my + 2, mx + 2);
    Terminal::append_fg(out, kFgMain.r, kFgMain.g, kFgMain.b);
    append_utf8_substr_padded(out, prompt, 0, mw - 4);

    if (text_input) {
        int col = mx + 2 + utf8_display_width(prompt);
        if (col < mx + mw - 1) {
            out_cursor_r = my + 2;
            out_cursor_c = col;
            out_cursor_vis = true;
        }
    }
}

void Ide::open_file_browser(const std::string& start_dir) {
    fb_return_screen_ = screen_;
    std::error_code ec;
    fs::path p = fs::weakly_canonical(fs::path(start_dir.empty() ? "." : start_dir), ec);
    fb_dir_ = ec ? fs::current_path(ec).string() : p.string();
    if (fb_dir_.empty()) fb_dir_ = ".";
    fb_sel_ = 0;
    fb_scroll_ = 0;
    refresh_file_browser();
    screen_ = ScreenMode::FileBrowser;
}

void Ide::refresh_file_browser() {
    fb_entries_.clear();
    fb_entries_.push_back({tr(lang_, MsgId::FileBrowserOpenDir), fb_dir_, true, false, true, false});

    std::error_code ec;
    fs::path cur(fb_dir_);
    if (cur.has_parent_path() && cur.parent_path() != cur) {
        fb_entries_.push_back({".. (parent)", cur.parent_path().string(), true, true, false, false});
    }

    std::vector<BrowserEntry> dirs;
    std::vector<BrowserEntry> files;
    fs::directory_iterator it(cur, fs::directory_options::skip_permission_denied, ec);
    if (!ec) {
        for (const auto& de : it) {
            std::string name = de.path().filename().string();
            if (name == "." || name == "..") continue;
            std::error_code tec;
            bool is_d = de.is_directory(tec);
            if (is_d) {
                dirs.push_back({name, de.path().string(), true, false, false, false});
            } else {
                bool is_f = FileTree::is_f1ux_filename(name);
                files.push_back({name, de.path().string(), false, false, false, is_f});
            }
        }
    }
    auto by_name = [](const BrowserEntry& a, const BrowserEntry& b) {
        if (a.is_f1ux != b.is_f1ux) return a.is_f1ux > b.is_f1ux;
        return a.name < b.name;
    };
    std::sort(dirs.begin(), dirs.end(), by_name);
    std::sort(files.begin(), files.end(), by_name);
    for (auto& d : dirs) fb_entries_.push_back(std::move(d));
    for (auto& f : files) fb_entries_.push_back(std::move(f));

    if (fb_sel_ >= static_cast<int>(fb_entries_.size())) {
        fb_sel_ = std::max(0, static_cast<int>(fb_entries_.size()) - 1);
    }
}

void Ide::activate_browser_item(int idx) {
    if (idx < 0 || idx >= static_cast<int>(fb_entries_.size())) return;
    const auto& e = fb_entries_[idx];
    if (e.is_open_current) {
        open_path(fb_dir_);
        return;
    }
    if (e.is_dir) {
        fb_dir_ = e.full_path;
        fb_sel_ = 0;
        fb_scroll_ = 0;
        refresh_file_browser();
        return;
    }
    open_path(e.full_path);
}

void Ide::handle_browser_event(const KeyEvent& ev) {
    if (ev.key == Key::Escape) {
        screen_ = fb_return_screen_;
        return;
    }
    if (ev.key == Key::Up) {
        if (fb_sel_ > 0) --fb_sel_;
        return;
    }
    if (ev.key == Key::Down) {
        if (fb_sel_ + 1 < static_cast<int>(fb_entries_.size())) ++fb_sel_;
        return;
    }
    if (ev.key == Key::PageUp) {
        fb_sel_ = std::max(0, fb_sel_ - 10);
        return;
    }
    if (ev.key == Key::PageDown) {
        fb_sel_ = std::min(std::max(0, static_cast<int>(fb_entries_.size()) - 1), fb_sel_ + 10);
        return;
    }
    if (ev.key == Key::Backspace) {
        std::error_code ec;
        fs::path cur(fb_dir_);
        if (cur.has_parent_path() && cur.parent_path() != cur) {
            fb_dir_ = cur.parent_path().string();
            fb_sel_ = 0;
            fb_scroll_ = 0;
            refresh_file_browser();
        }
        return;
    }
    if (ev.key == Key::Enter) {
        activate_browser_item(fb_sel_);
        return;
    }
    if (ev.key == Key::Char && (ev.utf8 == "o" || ev.utf8 == "O")) {
        open_path(fb_dir_);
        return;
    }
}

void Ide::handle_browser_mouse(const KeyEvent& ev) {
    TermSize sz = term_.size();
    int bw = std::min(84, sz.width - 4);
    int bh = std::max(10, sz.height - 4);
    int bx = (sz.width - bw) / 2;
    int by = (sz.height - bh) / 2;
    int list_y0 = by + 3;
    int list_h = std::max(1, bh - 5);

    if (ev.key == Key::MouseWheelUp) {
        fb_sel_ = std::max(0, fb_sel_ - 2);
        return;
    }
    if (ev.key == Key::MouseWheelDown) {
        fb_sel_ = std::min(std::max(0, static_cast<int>(fb_entries_.size()) - 1), fb_sel_ + 2);
        return;
    }
    if (ev.key == Key::MouseDown) {
        if (ev.mouse_x >= bx && ev.mouse_x < bx + bw &&
            ev.mouse_y >= list_y0 && ev.mouse_y < list_y0 + list_h) {
            int idx = fb_scroll_ + (ev.mouse_y - list_y0);
            if (idx >= 0 && idx < static_cast<int>(fb_entries_.size())) {
                fb_sel_ = idx;
                activate_browser_item(idx);
            }
        }
    }
}

void Ide::render_browser(std::string& out, int w, int h) {
    Terminal::append_bg(out, kBgMain.r, kBgMain.g, kBgMain.b);
    for (int r = 0; r < h; ++r) {
        Terminal::append_move(out, r, 0);
        out.append(static_cast<size_t>(w), ' ');
    }

    int bw = std::min(84, w - 4);
    int bh = std::max(10, h - 4);
    int bx = (w - bw) / 2;
    int by = (h - bh) / 2;

    render_box(out, bx, by, bw, bh, tr(lang_, MsgId::FileBrowserTitle), true);

    int inner_w = bw - 2;
    Terminal::append_move(out, by + 1, bx + 1);
    Terminal::append_bg(out, kBgStatus.r, kBgStatus.g, kBgStatus.b);
    Terminal::append_fg(out, kFgAccent.r, kFgAccent.g, kFgAccent.b);
    append_utf8_substr_padded(out, " " + fb_dir_, 0, inner_w);

    Terminal::append_move(out, by + 2, bx + 1);
    Terminal::append_bg(out, kBgPanel.r, kBgPanel.g, kBgPanel.b);
    Terminal::append_fg(out, kBorderNorm.r, kBorderNorm.g, kBorderNorm.b);
    for (int i = 0; i < inner_w; ++i) out.append("─");

    int list_h = std::max(1, bh - 5);
    if (fb_sel_ < fb_scroll_) fb_scroll_ = fb_sel_;
    if (fb_sel_ >= fb_scroll_ + list_h) fb_scroll_ = fb_sel_ - list_h + 1;

    for (int r = 0; r < list_h; ++r) {
        int idx = fb_scroll_ + r;
        Terminal::append_move(out, by + 3 + r, bx + 1);
        if (idx < static_cast<int>(fb_entries_.size())) {
            const auto& e = fb_entries_[idx];
            bool sel = (idx == fb_sel_);
            ColorRGB bg = sel ? kBgSelect : kBgPanel;
            ColorRGB fg = kFgMain;
            if (e.is_open_current) fg = kFgOk;
            else if (e.is_dir) fg = kFgAccent;
            else if (e.is_f1ux) fg = kFgF1ux;
            else fg = kFgMuted;

            Terminal::append_bg(out, bg.r, bg.g, bg.b);
            Terminal::append_fg(out, fg.r, fg.g, fg.b);
            std::string prefix = sel ? "▸ " : "  ";
            if (!e.is_open_current && !e.is_parent) {
                prefix += e.is_dir ? "▸ " : (e.is_f1ux ? "◆ " : "  ");
            }
            append_utf8_substr_padded(out, prefix + e.name, 0, inner_w);
        } else {
            Terminal::append_bg(out, kBgPanel.r, kBgPanel.g, kBgPanel.b);
            out.append(static_cast<size_t>(inner_w), ' ');
        }
    }

    Terminal::append_move(out, h - 1, 0);
    Terminal::append_bg(out, kBgStatus.r, kBgStatus.g, kBgStatus.b);
    Terminal::append_fg(out, kFgMuted.r, kFgMuted.g, kFgMuted.b);
    append_utf8_substr_padded(out, tr(lang_, MsgId::FileBrowserHint), 0, w);
}

void Ide::print_exit_banner(bool from_workspace) const {
    static const char* kLogo[] = {
        "  ███████╗ ██╗ ██╗   ██╗ ██╗  ██╗",
        "  ██╔════╝███║ ██║   ██║ ╚██╗██╔╝",
        "  █████╗  ╚██║ ██║   ██║  ╚███╔╝ ",
        "  ██╔══╝   ██║ ██║   ██║  ██╔██╗ ",
        "  ██║      ██║ ╚██████╔╝ ██╔╝ ██╗",
        "  ╚═╝      ╚═╝  ╚═════╝  ╚═╝  ╚═╝"
    };
    static const char* kFactsEn[] = {
        "Fact: F1ux compiles straight to native x86-64 machine code with zero garbage collection.",
        "Fact: F1ux uses strict 4-space indentation — curly braces {} and tabs are syntax errors.",
        "Fact: In F1ux, struct pointer fields are accessed with '.' directly (no '->' operator).",
        "Fact: F1ux has built-in 32-byte aligned AVX2/FMA tensors with compile-time shape checks.",
        "Fact: mem.Arena in F1ux gives O(1) bump allocation and O(1) reset for real-time loops.",
        "Fact: F1ux supports bare-metal & Linux kernel development via --kernel-mode and syscall().",
        "Fact: F1ux v1.1 includes tagged enum + exhaustive match, defer, and inline asm(...).",
        "Fact: F1ux ships an integrated GPU-batched 2D/3D/UI engine in the stdlib gfx module."
    };
    static const char* kFactsRu[] = {
        "Факт: F1ux компилируется напрямую в нативный x86-64 машинный код без сборщика мусора.",
        "Факт: В F1ux строгие 4-пробельные отступы — фигурные скобки {} и табы запрещены.",
        "Факт: В F1ux поля через указатель на структуру читаются точкой '.' (без '->').",
        "Факт: В F1ux встроенные AVX2/FMA тензоры с выравниванием 32 байта и проверкой форм на компиляции.",
        "Факт: mem.Arena в F1ux даёт аллокацию и сброс за O(1) для реалтайма и игр.",
        "Факт: F1ux умеет собирать код под bare-metal и ядро Linux через --kernel-mode и syscall().",
        "Факт: В F1ux v1.1 есть enum + исчерпывающий match, defer и встроенный asm(...).",
        "Факт: В стандартной библиотеке F1ux встроен GPU-ускоренный 2D/3D/UI движок gfx."
    };
    static const char* kFactsZh[] = {
        "冷知识: F1ux 直接编译为原生 x86-64 机器码，零垃圾回收 (Zero-GC)。",
        "冷知识: F1ux 强制使用 4 空格缩进，不允许使用花括号 {} 和 Tab 制表符。",
        "冷知识: 在 F1ux 中，结构体指针字段直接用 '.' 访问，没有 '->' 运算符。",
        "冷知识: F1ux 内置 32 字节对齐的 AVX2/FMA 张量，并在编译期检查形状。",
        "冷知识: F1ux 的 mem.Arena 提供 O(1) 线性分配与 O(1) 整体释放。",
        "冷知识: F1ux 支持通过 --kernel-mode 和 syscall() 进行裸机与 Linux 内核开发。",
        "冷知识: F1ux v1.1 支持带标签的 enum + 穷尽 match、defer 和内联 asm(...)。",
        "冷知识: F1ux 标准库内置基于 GPU 批处理的 2D/3D/UI 引擎 gfx。"
    };

    const int n_facts = static_cast<int>(sizeof(kFactsEn) / sizeof(kFactsEn[0]));
    unsigned int seed = static_cast<unsigned int>(std::time(nullptr));
    int idx = static_cast<int>(seed % static_cast<unsigned int>(n_facts));
    const char* fact = (lang_ == Lang::Ru) ? kFactsRu[idx] : (lang_ == Lang::Zh ? kFactsZh[idx] : kFactsEn[idx]);

    std::printf("\n");
    for (int i = 0; i < 6; ++i) {
        std::printf("%s\n", kLogo[i]);
    }
    std::printf("f1ux-tui v%s\n", kAppVersion);
    if (from_workspace) {
        std::string pname = project_.loaded ? project_.name : "";
        if (pname.empty() && !tree_.root().empty()) {
            pname = fs::path(tree_.root()).filename().string();
        }
        if (pname.empty()) pname = active_editor().file_name();
        std::printf("%s%s\n", tr(lang_, MsgId::ExitProjectLabel), pname.c_str());
    }
    std::printf("%s\n\n", fact);
    std::fflush(stdout);
}

void Ide::render_tab_bar(std::string& out, int x, int y, int w) {
    Terminal::append_move(out, y, x);
    Terminal::append_bg(out, kBgPanel.r, kBgPanel.g, kBgPanel.b);
    if (tabs_.empty()) {
        out.append(static_cast<size_t>(w), ' ');
        return;
    }

    int used = 0;
    for (int i = 0; i < static_cast<int>(tabs_.size()) && used < w; ++i) {
        bool act = (i == active_tab_);
        std::string title = tabs_[i].file_name();
        if (tabs_[i].is_dirty()) title += "*";
        std::string label = " " + title + " × ";
        int lw = utf8_display_width(label);
        if (used + lw > w) {
            int rem = w - used;
            if (rem > 0) {
                ColorRGB bg = act ? kBgMain : kBgPanel;
                ColorRGB fg = act ? kFgAccent : kFgMuted;
                Terminal::append_bg(out, bg.r, bg.g, bg.b);
                Terminal::append_fg(out, fg.r, fg.g, fg.b);
                append_utf8_substr_padded(out, label, 0, rem);
                used = w;
            }
            break;
        }
        ColorRGB bg = act ? kBgMain : kBgPanel;
        ColorRGB fg = act ? kFgAccent : kFgMuted;
        Terminal::append_bg(out, bg.r, bg.g, bg.b);
        Terminal::append_fg(out, fg.r, fg.g, fg.b);
        if (act) Terminal::append_bold(out);
        out.append(label);
        if (act) Terminal::append_reset(out);
        used += lw;
        if (used < w) {
            Terminal::append_bg(out, kBgPanel.r, kBgPanel.g, kBgPanel.b);
            Terminal::append_fg(out, kBorderNorm.r, kBorderNorm.g, kBorderNorm.b);
            out.append("│");
            ++used;
        }
    }
    if (used < w) {
        Terminal::append_bg(out, kBgPanel.r, kBgPanel.g, kBgPanel.b);
        out.append(static_cast<size_t>(w - used), ' ');
    }
}

bool Ide::handle_tab_bar_click(int mx, int x, int w) {
    if (tabs_.empty()) return false;
    int col = x;
    for (int i = 0; i < static_cast<int>(tabs_.size()) && col < x + w; ++i) {
        std::string title = tabs_[i].file_name();
        if (tabs_[i].is_dirty()) title += "*";
        std::string label = " " + title + " × ";
        int lw = utf8_display_width(label);
        if (mx >= col && mx < col + lw) {
            // Check if clicked on '×' near right edge of tab
            if (mx >= col + lw - 3) {
                close_tab(i);
            } else {
                active_tab_ = i;
                focus_ = FocusPane::Editor;
            }
            return true;
        }
        col += lw + 1;
    }
    return false;
}

void Ide::render() {
    TermSize sz = term_.size();
    int w = sz.width;
    int h = sz.height;

    std::string frame;
    frame.reserve(static_cast<size_t>(w * h * 8));
    frame.append("\x1b[?25l");

    int cur_r = 0;
    int cur_c = 0;
    bool cur_vis = false;

    if (screen_ == ScreenMode::Welcome) {
        render_welcome(frame, w, h);
    } else if (screen_ == ScreenMode::FileBrowser) {
        render_browser(frame, w, h);
    } else {
        int work_h = std::max(6, h - 1);
        int tree_w = show_tree_ ? std::max(18, w / 5) : 0;
        int right_x = tree_w;
        int right_w = w - tree_w;
        int term_h = std::max(5, work_h / 4);
        int ed_h = std::max(5, work_h - term_h);

        if (show_tree_) {
            render_tree(frame, 0, 0, tree_w, work_h);
        }
        render_tab_bar(frame, right_x, 0, right_w);
        if (has_open_tab()) {
            render_editor(frame, right_x, 1, right_w, ed_h - 1, cur_r, cur_c, cur_vis);
        } else {
            render_box(frame, right_x, 1, right_w, ed_h - 1, "", focus_ == FocusPane::Editor);
            Terminal::append_bg(frame, kBgMain.r, kBgMain.g, kBgMain.b);
            for (int r = 2; r < ed_h - 1; ++r) {
                Terminal::append_move(frame, r, right_x + 1);
                frame.append(static_cast<size_t>(std::max(0, right_w - 2)), ' ');
            }
        }
        render_terminal(frame, right_x, ed_h, right_w, term_h, cur_r, cur_c, cur_vis);
        render_status_bar(frame, h - 1, w);
    }

    if (modal_ != ModalKind::None) {
        render_modal(frame, w, h, cur_r, cur_c, cur_vis);
    }

    Terminal::append_reset(frame);
    if (cur_vis) {
        Terminal::append_move(frame, cur_r, cur_c);
        frame.append("\x1b[?25h");
    }

    term_.write_frame(frame);
}

} // namespace f1ux_tui
