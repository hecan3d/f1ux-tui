#include "ide.hpp"
#include "syntax.hpp"

#include <algorithm>
#include <cstdio>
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

void append_utf8_substr_padded(std::string& out, const std::string& s, int start_char, int max_cols) {
    if (max_cols <= 0) return;
    size_t byte_pos = Editor::utf8_byte_offset(s, start_char);
    int cols = 0;
    size_t i = byte_pos;
    while (i < s.size() && cols < max_cols) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        size_t len = 1;
        if ((c & 0xE0) == 0xC0) len = 2;
        else if ((c & 0xF0) == 0xE0) len = 3;
        else if ((c & 0xF8) == 0xF0) len = 4;
        if (i + len > s.size()) len = s.size() - i;
        out.append(s.data() + i, len);
        i += len;
        ++cols;
    }
    while (cols < max_cols) {
        out.push_back(' ');
        ++cols;
    }
}

} // namespace

Ide::Ide(const std::string& initial_path) {
    std::string target = initial_path.empty() ? "." : initial_path;
    std::error_code ec;
    fs::path p(target);
    if (fs::is_directory(p, ec)) {
        tree_.set_root(p.string());
        // Try opening src/main.f1x or first .f1x file if present
        fs::path main_f1x = p / "src" / "main.f1x";
        if (fs::exists(main_f1x, ec)) {
            std::string err;
            editor_.load_file(main_f1x.string(), err);
        } else {
            for (const auto& e : tree_.entries()) {
                if (!e.is_dir && e.is_f1ux_file) {
                    std::string err;
                    editor_.load_file(e.full_path, err);
                    break;
                }
            }
        }
    } else {
        fs::path parent = p.has_parent_path() ? p.parent_path() : fs::path(".");
        if (parent.empty()) parent = ".";
        tree_.set_root(parent.string());
        if (fs::exists(p, ec)) {
            std::string err;
            if (!editor_.load_file(p.string(), err)) {
                status_msg_ = err;
            }
        } else {
            editor_.new_file(p.string());
        }
    }

    append_term_line("F1ux TUI IDE ready. Ctrl+S: Check | F5: Run | F6: Release | F7: Bench | Ctrl+B: Tree | F1: Switch Pane");
}

int Ide::run() {
    if (!term_.init()) {
        std::fprintf(stderr, "Failed to initialize terminal.\n");
        return 1;
    }

    while (running_) {
        poll_runner();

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
    CommandResult res;
    if (!runner_.poll_result(res)) return;

    append_term_line("$ " + res.command);
    for (const auto& ln : res.output_lines) {
        append_term_line(ln);
    }

    if (res.is_check) {
        editor_.clear_errors();
        for (const auto& d : res.diagnostics) {
            editor_.set_line_error(d.line, d.message);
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
    if (!tree_.root().empty()) return tree_.root();
    if (!editor_.file_path().empty()) {
        return fs::path(editor_.file_path()).parent_path().string();
    }
    return ".";
}

bool Ide::has_project_file() const {
    std::error_code ec;
    return fs::exists(fs::path(project_working_dir()) / "project.f1xproj", ec);
}

void Ide::action_save_and_check() {
    if (editor_.file_path().empty()) {
        modal_ = ModalKind::CreateFile;
        modal_input_ = "main.f1x";
        status_msg_ = "Enter filename to save";
        return;
    }
    std::string err;
    if (!editor_.save_file(err)) {
        status_msg_ = err;
        append_term_line("[ERR] " + err);
        return;
    }
    status_msg_ = "Saved. Running f1ux check...";
    std::string cmd = "f1ux check \"" + editor_.file_path() + "\"";
    runner_.run_async(cmd, project_working_dir(), true);
}

void Ide::action_run() {
    if (!editor_.file_path().empty() && editor_.is_dirty()) {
        std::string err;
        if (!editor_.save_file(err)) {
            status_msg_ = err;
            return;
        }
    }
    std::string cmd;
    if (has_project_file()) {
        cmd = "f1ux run";
    } else if (!editor_.file_path().empty()) {
        cmd = "f1ux run \"" + editor_.file_path() + "\"";
    } else {
        cmd = "f1ux run";
    }
    status_msg_ = "Running...";
    runner_.run_async(cmd, project_working_dir(), false);
}

void Ide::action_build_release() {
    if (!editor_.file_path().empty() && editor_.is_dirty()) {
        std::string err;
        editor_.save_file(err);
    }
    status_msg_ = "Building release...";
    runner_.run_async("f1ux build --release", project_working_dir(), false);
}

void Ide::action_bench() {
    if (editor_.file_path().empty()) {
        status_msg_ = "No active file for bench";
        return;
    }
    if (editor_.is_dirty()) {
        std::string err;
        editor_.save_file(err);
    }
    status_msg_ = "Benchmarking...";
    std::string cmd = "f1ux bench \"" + editor_.file_path() + "\"";
    runner_.run_async(cmd, project_working_dir(), false);
}

void Ide::action_quit() {
    if (editor_.is_dirty()) {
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

    if (ev.key == Key::MouseDown || ev.key == Key::MouseDrag ||
        ev.key == Key::MouseUp || ev.key == Key::MouseWheelUp ||
        ev.key == Key::MouseWheelDown) {
        handle_mouse_event(ev);
        return;
    }

    // Global shortcuts
    if (ev.key == Key::CtrlChar) {
        if (ev.ctrl == 'Q') { action_quit(); return; }
        if (ev.ctrl == 'S') { action_save_and_check(); return; }
        if (ev.ctrl == 'B') {
            show_tree_ = !show_tree_;
            if (!show_tree_ && focus_ == FocusPane::Tree) {
                focus_ = FocusPane::Editor;
            }
            return;
        }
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

void Ide::handle_mouse_event(const KeyEvent& ev) {
    TermSize sz = term_.size();
    int w = sz.width;
    int h = sz.height;
    int work_h = std::max(6, h - 1);
    int tree_w = show_tree_ ? std::max(18, w / 5) : 0;
    int right_x = tree_w;
    int right_w = w - tree_w;
    int term_h = std::max(5, work_h / 4);
    int ed_h = std::max(4, work_h - term_h);

    int mx = ev.mouse_x;
    int my = ev.mouse_y;

    // Scroll wheel
    if (ev.key == Key::MouseWheelUp || ev.key == Key::MouseWheelDown) {
        int delta = (ev.key == Key::MouseWheelUp) ? -3 : 3;
        if (show_tree_ && mx < tree_w && my < work_h) {
            if (delta < 0) tree_.move_up();
            else tree_.move_down();
        } else if (mx >= right_x && my < ed_h) {
            editor_.scroll_by(delta);
            follow_cursor_ = false;
        } else if (mx >= right_x && my >= ed_h && my < work_h) {
            term_scroll_ = std::clamp(term_scroll_ + delta, 0, std::max(0, static_cast<int>(term_lines_.size()) - 1));
        }
        return;
    }

    if (ev.key == Key::MouseUp) {
        return;
    }

    // Click in Tree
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
                    } else {
                        std::string err;
                        if (editor_.load_file(e->full_path, err)) {
                            status_msg_ = "Opened " + e->name;
                            focus_ = FocusPane::Editor;
                        } else {
                            status_msg_ = err;
                        }
                    }
                }
            }
        }
        return;
    }

    // Click in Terminal
    if (ev.key == Key::MouseDown && mx >= right_x && my >= ed_h && my < work_h) {
        focus_ = FocusPane::Terminal;
        return;
    }

    // Click or Drag in Editor
    if ((ev.key == Key::MouseDown && mx >= right_x && my < ed_h) ||
        (ev.key == Key::MouseDrag && focus_ == FocusPane::Editor)) {
        focus_ = FocusPane::Editor;
        int gutter_w = editor_gutter_width();
        int code_x0 = right_x + 1 + gutter_w;
        int code_y0 = 1;
        int rel_r = std::clamp(my - code_y0, 0, std::max(0, ed_h - 3));
        int rel_c = std::max(0, mx - code_x0);

        int target_row = editor_.scroll_row() + rel_r;
        int target_col = editor_.scroll_col() + rel_c;
        bool extend = (ev.key == Key::MouseDrag) || ev.shift;
        editor_.set_cursor_pos(target_row, target_col, extend);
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
                if (editor_.file_path().empty()) {
                    modal_ = ModalKind::CreateFile;
                    modal_input_ = "main.f1x";
                    return;
                }
                if (editor_.save_file(err)) {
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

    // Text input modals (CreateFile / RenameFile)
    if (ev.key == Key::Enter) {
        std::string err;
        std::string out_path;
        if (modal_ == ModalKind::CreateFile) {
            if (tree_.create_file(modal_input_, out_path, err)) {
                editor_.load_file(out_path, err);
                status_msg_ = "Created " + fs::path(out_path).filename().string();
                focus_ = FocusPane::Editor;
            } else {
                status_msg_ = err;
            }
        } else if (modal_ == ModalKind::RenameFile) {
            if (tree_.rename_selected(modal_input_, out_path, err)) {
                status_msg_ = "Renamed to " + fs::path(out_path).filename().string();
            } else {
                status_msg_ = err;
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
        } else {
            std::string err;
            if (editor_.load_file(e->full_path, err)) {
                status_msg_ = "Opened " + e->name;
                focus_ = FocusPane::Editor;
            } else {
                status_msg_ = err;
            }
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
    follow_cursor_ = true;
    TermSize sz = term_.size();
    int term_h = std::max(5, (sz.height - 1) / 4);
    int ed_h = std::max(5, (sz.height - 1) - term_h) - 2;

    if (ev.key == Key::CtrlChar) {
        if (ev.ctrl == 'A') {
            editor_.select_all();
            return;
        }
        if (ev.ctrl == 'C') {
            if (editor_.has_selection()) {
                Terminal::clipboard_set(editor_.selected_text());
                status_msg_ = "Copied";
            }
            return;
        }
        if (ev.ctrl == 'X') {
            if (editor_.has_selection()) {
                Terminal::clipboard_set(editor_.selected_text());
                editor_.delete_selection();
                status_msg_ = "Cut";
            }
            return;
        }
        if (ev.ctrl == 'V') {
            std::string clip = Terminal::clipboard_get();
            if (!clip.empty()) {
                editor_.insert_utf8(clip);
                status_msg_ = "Pasted";
            }
            return;
        }
    }

    switch (ev.key) {
        case Key::Up:       editor_.move_up(ev.shift); break;
        case Key::Down:     editor_.move_down(ev.shift); break;
        case Key::Left:     editor_.move_left(ev.shift); break;
        case Key::Right:    editor_.move_right(ev.shift); break;
        case Key::Home:     editor_.move_home(ev.shift); break;
        case Key::End:      editor_.move_end(ev.shift); break;
        case Key::PageUp:   editor_.page_up(ed_h, ev.shift); break;
        case Key::PageDown: editor_.page_down(ed_h, ev.shift); break;
        case Key::Tab:      editor_.insert_tab(); break;
        case Key::Enter:    editor_.insert_newline(); break;
        case Key::Backspace:editor_.backspace(); break;
        case Key::Delete:   editor_.del(); break;
        case Key::Char:     editor_.insert_utf8(ev.utf8); break;
        default: break;
    }
}

void Ide::handle_terminal_event(const KeyEvent& ev) {
    if (ev.key == Key::Escape) {
        focus_ = FocusPane::Editor;
        return;
    }
    if (ev.key == Key::Up && term_scroll_ > 0) --term_scroll_;
    if (ev.key == Key::Down && term_scroll_ + 1 < static_cast<int>(term_lines_.size())) ++term_scroll_;
    if (ev.key == Key::PageUp) term_scroll_ = std::max(0, term_scroll_ - 10);
    if (ev.key == Key::PageDown) term_scroll_ = std::min(std::max(0, static_cast<int>(term_lines_.size()) - 1), term_scroll_ + 10);
}

void Ide::render_box(std::string& out, int x, int y, int w, int h, const std::string& title, bool active) {
    if (w < 2 || h < 2) return;
    ColorRGB bc = active ? kBorderAct : kBorderNorm;
    ColorRGB bg = kBgPanel;

    // Top border
    Terminal::append_move(out, y, x);
    Terminal::append_bg(out, bg.r, bg.g, bg.b);
    Terminal::append_fg(out, bc.r, bc.g, bc.b);
    out.append("┌");
    int inner_w = w - 2;
    std::string label = title.empty() ? "" : (" " + title + " ");
    int label_chars = Editor::utf8_char_count(label);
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

    // Sides
    for (int r = 1; r < h - 1; ++r) {
        Terminal::append_move(out, y + r, x);
        out.append("│");
        Terminal::append_move(out, y + r, x + w - 1);
        out.append("│");
    }

    // Bottom border
    Terminal::append_move(out, y + h - 1, x);
    out.append("└");
    for (int i = 0; i < inner_w; ++i) out.append("─");
    out.append("┘");
}

void Ide::render_tree(std::string& out, int x, int y, int w, int h) {
    render_box(out, x, y, w, h, "PROJECT", focus_ == FocusPane::Tree);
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
    int total_lines = editor_.line_count();
    int tmp = total_lines;
    int d = 0;
    while (tmp > 0) { tmp /= 10; ++d; }
    int digits = std::max(3, d);
    return 2 + digits + 2;
}

void Ide::render_editor(std::string& out, int x, int y, int w, int h, int& out_cursor_r, int& out_cursor_c, bool& out_cursor_vis) {
    std::string title = editor_.file_name() + (editor_.is_dirty() ? " *" : "");
    render_box(out, x, y, w, h, title, focus_ == FocusPane::Editor);

    int inner_w = w - 2;
    int inner_h = h - 2;
    if (inner_w <= 6 || inner_h <= 0) return;

    int total_lines = editor_.line_count();
    int gutter_w = editor_gutter_width();
    int digits = gutter_w - 4;
    int code_w = std::max(1, inner_w - gutter_w);

    if (follow_cursor_) {
        editor_.ensure_visible(inner_h, code_w);
    }

    int scroll_r = editor_.scroll_row();
    int scroll_c = editor_.scroll_col();
    const auto& lines = editor_.lines();
    const auto& errors = editor_.line_errors();
    auto ml_states = editor_.compute_multiline_states();

    int sel_r1 = 0, sel_c1 = 0, sel_r2 = 0, sel_c2 = 0;
    bool has_sel = editor_.selection_range(sel_r1, sel_c1, sel_r2, sel_c2);

    std::vector<TokenKind> tokens;

    for (int row = 0; row < inner_h; ++row) {
        int line_idx = scroll_r + row;
        Terminal::append_move(out, y + 1 + row, x + 1);

        if (line_idx < total_lines) {
            bool is_cur = (line_idx == editor_.cursor_row());
            bool has_err = errors.count(line_idx + 1) > 0;
            ColorRGB row_bg = is_cur ? kBgCurLine : kBgMain;

            // Gutter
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

            // Code line with syntax highlighting and selection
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
        int cur_screen_r = y + 1 + (editor_.cursor_row() - scroll_r);
        int cur_screen_c = x + 1 + gutter_w + (editor_.cursor_col_chars() - scroll_c);
        if (cur_screen_r >= y + 1 && cur_screen_r < y + 1 + inner_h &&
            cur_screen_c >= x + 1 + gutter_w && cur_screen_c < x + 1 + inner_w) {
            out_cursor_r = cur_screen_r;
            out_cursor_c = cur_screen_c;
            out_cursor_vis = true;
        }
    }
}

void Ide::render_terminal(std::string& out, int x, int y, int w, int h) {
    std::string title = runner_.is_running() ? "TERMINAL / DIAGNOSTICS [RUNNING]" : "TERMINAL / DIAGNOSTICS";
    render_box(out, x, y, w, h, title, focus_ == FocusPane::Terminal);

    int inner_w = w - 2;
    int inner_h = h - 2;
    if (inner_w <= 0 || inner_h <= 0) return;

    int total = static_cast<int>(term_lines_.size());
    int start = std::max(0, std::min(term_scroll_, std::max(0, total - inner_h)));
    if (term_scroll_ >= total - 1 && total > inner_h) {
        start = total - inner_h;
    }

    for (int row = 0; row < inner_h; ++row) {
        int idx = start + row;
        Terminal::append_move(out, y + 1 + row, x + 1);
        Terminal::append_bg(out, kBgPanel.r, kBgPanel.g, kBgPanel.b);
        if (idx < total) {
            const std::string& ln = term_lines_[idx];
            ColorRGB fg = kFgMain;
            if (ln.rfind("[ERR]", 0) == 0 || ln.find("error") != std::string::npos || ln.find("Error") != std::string::npos) {
                fg = kFgErr;
            } else if (ln.rfind("[OK]", 0) == 0) {
                fg = kFgOk;
            } else if (ln.rfind("$ ", 0) == 0) {
                fg = kFgAccent;
            }
            Terminal::append_fg(out, fg.r, fg.g, fg.b);
            append_utf8_substr_padded(out, ln, 0, inner_w);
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
    std::snprintf(pos_buf, sizeof(pos_buf), "Ln %d, Col %d", editor_.cursor_row() + 1, editor_.cursor_col_chars() + 1);

    std::string left = " " + editor_.file_name() + (editor_.is_dirty() ? "*" : "") + "  |  " + pos_buf + "  |  INDENT: 4 SPACES";
    if (!status_msg_.empty()) {
        left += "  |  " + status_msg_;
    }

    std::string right = "^S Check  F5 Run  F6 Rel  F7 Bench  ^B Tree  F1 Pane  ^Q Quit ";
    int left_chars = Editor::utf8_char_count(left);
    int right_chars = Editor::utf8_char_count(right);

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
    int mw = std::min(56, screen_w - 4);
    int mh = 5;
    int mx = (screen_w - mw) / 2;
    int my = (screen_h - mh) / 2;
    if (mw < 20 || mh < 5) return;

    std::string title;
    std::string prompt;
    bool text_input = false;

    switch (modal_) {
        case ModalKind::ConfirmQuit:
            title = "UNSAVED CHANGES";
            prompt = "Save changes before exit? [Y]es / [N]o / [Esc] Cancel";
            break;
        case ModalKind::ConfirmDelete:
            title = "DELETE";
            prompt = "Delete selected item? [Y]es / [N]o";
            break;
        case ModalKind::CreateFile:
            title = "NEW FILE";
            prompt = "Name: " + modal_input_;
            text_input = true;
            break;
        case ModalKind::RenameFile:
            title = "RENAME";
            prompt = "New name: " + modal_input_;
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
        int col = mx + 2 + Editor::utf8_char_count(prompt);
        if (col < mx + mw - 1) {
            out_cursor_r = my + 2;
            out_cursor_c = col;
            out_cursor_vis = true;
        }
    }
}

void Ide::render() {
    TermSize sz = term_.size();
    int w = sz.width;
    int h = sz.height;
    int work_h = std::max(6, h - 1);

    int tree_w = show_tree_ ? std::max(18, w / 5) : 0;
    int right_x = tree_w;
    int right_w = w - tree_w;

    int term_h = std::max(5, work_h / 4);
    int ed_h = std::max(4, work_h - term_h);

    std::string frame;
    frame.reserve(static_cast<size_t>(w * h * 8));
    frame.append("\x1b[?25l"); // Hide cursor during redraw

    int cur_r = 0;
    int cur_c = 0;
    bool cur_vis = false;

    if (show_tree_) {
        render_tree(frame, 0, 0, tree_w, work_h);
    }
    render_editor(frame, right_x, 0, right_w, ed_h, cur_r, cur_c, cur_vis);
    render_terminal(frame, right_x, ed_h, right_w, term_h);
    render_status_bar(frame, h - 1, w);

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
