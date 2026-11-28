#include "editor.hpp"
#include "syntax.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace f1ux_tui {

Editor::Editor() {
    lines_.push_back("");
}

void Editor::new_file(const std::string& path) {
    file_path_ = path;
    lines_.clear();
    lines_.push_back("");
    cursor_row_ = 0;
    cursor_col_ = 0;
    scroll_row_ = 0;
    scroll_col_ = 0;
    dirty_ = false;
    sel_active_ = false;
    line_errors_.clear();
}

bool Editor::load_file(const std::string& path, std::string& err_msg) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open()) {
        err_msg = "Cannot open file: " + path;
        return false;
    }

    std::vector<std::string> loaded;
    std::string line;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        // Convert tabs to 4 spaces on load? Keep file faithful, or expand?
        // F1ux forbids tabs, keep exact content so user sees it as-is.
        loaded.push_back(std::move(line));
    }
    if (loaded.empty()) {
        loaded.push_back("");
    }

    file_path_ = path;
    lines_ = std::move(loaded);
    cursor_row_ = 0;
    cursor_col_ = 0;
    scroll_row_ = 0;
    scroll_col_ = 0;
    dirty_ = false;
    sel_active_ = false;
    line_errors_.clear();
    return true;
}

bool Editor::save_file(std::string& err_msg) {
    if (file_path_.empty()) {
        err_msg = "No file path set";
        return false;
    }

    std::ofstream ofs(file_path_, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        err_msg = "Cannot write file: " + file_path_;
        return false;
    }

    for (size_t i = 0; i < lines_.size(); ++i) {
        ofs.write(lines_[i].data(), static_cast<std::streamsize>(lines_[i].size()));
        if (i + 1 < lines_.size()) {
            ofs.put('\n');
        }
    }
    ofs.flush();
    if (!ofs.good()) {
        err_msg = "Write error saving: " + file_path_;
        return false;
    }

    dirty_ = false;
    return true;
}

std::string Editor::file_name() const {
    if (file_path_.empty()) return "[untitled]";
    return std::filesystem::path(file_path_).filename().string();
}

int Editor::utf8_char_count(const std::string& s, size_t max_bytes) {
    size_t limit = std::min(s.size(), max_bytes);
    int count = 0;
    for (size_t i = 0; i < limit; ++i) {
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) {
            ++count;
        }
    }
    return count;
}

size_t Editor::utf8_byte_offset(const std::string& s, int char_idx) {
    if (char_idx <= 0) return 0;
    int count = 0;
    size_t i = 0;
    while (i < s.size()) {
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) {
            if (count == char_idx) return i;
            ++count;
        }
        ++i;
    }
    return s.size();
}

int Editor::cursor_col_chars() const {
    return utf8_char_count(lines_[cursor_row_], static_cast<size_t>(cursor_col_));
}

void Editor::clamp_cursor_col() {
    const std::string& ln = lines_[cursor_row_];
    if (cursor_col_ > static_cast<int>(ln.size())) {
        cursor_col_ = static_cast<int>(ln.size());
    }
    if (cursor_col_ < 0) cursor_col_ = 0;
    // Align to UTF-8 codepoint boundary
    while (cursor_col_ > 0 &&
           cursor_col_ < static_cast<int>(ln.size()) &&
           (static_cast<unsigned char>(ln[cursor_col_]) & 0xC0) == 0x80) {
        --cursor_col_;
    }
}

void Editor::begin_or_update_selection(bool extend_sel) {
    if (extend_sel) {
        if (!sel_active_) {
            sel_active_ = true;
            sel_anchor_row_ = cursor_row_;
            sel_anchor_col_ = cursor_col_;
        }
    } else {
        sel_active_ = false;
    }
}

void Editor::clear_selection() {
    sel_active_ = false;
}

bool Editor::has_selection() const {
    return sel_active_ && (sel_anchor_row_ != cursor_row_ || sel_anchor_col_ != cursor_col_);
}

void Editor::select_all() {
    sel_active_ = true;
    sel_anchor_row_ = 0;
    sel_anchor_col_ = 0;
    cursor_row_ = static_cast<int>(lines_.size()) - 1;
    cursor_col_ = static_cast<int>(lines_.back().size());
}

bool Editor::selection_range(int& r1, int& c1, int& r2, int& c2) const {
    if (!has_selection()) return false;
    if (sel_anchor_row_ < cursor_row_ ||
        (sel_anchor_row_ == cursor_row_ && sel_anchor_col_ <= cursor_col_)) {
        r1 = sel_anchor_row_;
        c1 = sel_anchor_col_;
        r2 = cursor_row_;
        c2 = cursor_col_;
    } else {
        r1 = cursor_row_;
        c1 = cursor_col_;
        r2 = sel_anchor_row_;
        c2 = sel_anchor_col_;
    }
    return true;
}

std::string Editor::selected_text() const {
    int r1, c1, r2, c2;
    if (!selection_range(r1, c1, r2, c2)) return {};
    if (r1 == r2) {
        return lines_[r1].substr(static_cast<size_t>(c1), static_cast<size_t>(c2 - c1));
    }
    std::string out = lines_[r1].substr(static_cast<size_t>(c1));
    for (int r = r1 + 1; r < r2; ++r) {
        out.push_back('\n');
        out += lines_[r];
    }
    out.push_back('\n');
    out += lines_[r2].substr(0, static_cast<size_t>(c2));
    return out;
}

void Editor::delete_selection() {
    int r1, c1, r2, c2;
    if (!selection_range(r1, c1, r2, c2)) {
        sel_active_ = false;
        return;
    }
    if (r1 == r2) {
        lines_[r1].erase(static_cast<size_t>(c1), static_cast<size_t>(c2 - c1));
    } else {
        std::string tail = lines_[r2].substr(static_cast<size_t>(c2));
        lines_[r1].erase(static_cast<size_t>(c1));
        lines_[r1] += tail;
        lines_.erase(lines_.begin() + r1 + 1, lines_.begin() + r2 + 1);
    }
    cursor_row_ = r1;
    cursor_col_ = c1;
    sel_active_ = false;
    dirty_ = true;
}

void Editor::set_cursor_pos(int row, int char_col, bool extend_sel) {
    begin_or_update_selection(extend_sel);
    if (lines_.empty()) return;
    cursor_row_ = std::clamp(row, 0, static_cast<int>(lines_.size()) - 1);
    cursor_col_ = static_cast<int>(utf8_byte_offset(lines_[cursor_row_], std::max(0, char_col)));
}

void Editor::scroll_by(int delta_rows) {
    int max_scroll = std::max(0, static_cast<int>(lines_.size()) - 1);
    scroll_row_ = std::clamp(scroll_row_ + delta_rows, 0, max_scroll);
}

void Editor::move_up(bool extend_sel) {
    begin_or_update_selection(extend_sel);
    if (cursor_row_ > 0) {
        int target_char = cursor_col_chars();
        --cursor_row_;
        cursor_col_ = static_cast<int>(utf8_byte_offset(lines_[cursor_row_], target_char));
    }
}

void Editor::move_down(bool extend_sel) {
    begin_or_update_selection(extend_sel);
    if (cursor_row_ + 1 < static_cast<int>(lines_.size())) {
        int target_char = cursor_col_chars();
        ++cursor_row_;
        cursor_col_ = static_cast<int>(utf8_byte_offset(lines_[cursor_row_], target_char));
    }
}

void Editor::move_left(bool extend_sel) {
    begin_or_update_selection(extend_sel);
    if (cursor_col_ > 0) {
        --cursor_col_;
        const std::string& ln = lines_[cursor_row_];
        while (cursor_col_ > 0 && (static_cast<unsigned char>(ln[cursor_col_]) & 0xC0) == 0x80) {
            --cursor_col_;
        }
    } else if (cursor_row_ > 0) {
        --cursor_row_;
        cursor_col_ = static_cast<int>(lines_[cursor_row_].size());
    }
}

void Editor::move_right(bool extend_sel) {
    begin_or_update_selection(extend_sel);
    const std::string& ln = lines_[cursor_row_];
    if (cursor_col_ < static_cast<int>(ln.size())) {
        ++cursor_col_;
        while (cursor_col_ < static_cast<int>(ln.size()) &&
               (static_cast<unsigned char>(ln[cursor_col_]) & 0xC0) == 0x80) {
            ++cursor_col_;
        }
    } else if (cursor_row_ + 1 < static_cast<int>(lines_.size())) {
        ++cursor_row_;
        cursor_col_ = 0;
    }
}

void Editor::move_home(bool extend_sel) {
    begin_or_update_selection(extend_sel);
    const std::string& ln = lines_[cursor_row_];
    int first_non_space = 0;
    while (first_non_space < static_cast<int>(ln.size()) && ln[first_non_space] == ' ') {
        ++first_non_space;
    }
    if (cursor_col_ == first_non_space || first_non_space == static_cast<int>(ln.size())) {
        cursor_col_ = 0;
    } else {
        cursor_col_ = first_non_space;
    }
}

void Editor::move_end(bool extend_sel) {
    begin_or_update_selection(extend_sel);
    cursor_col_ = static_cast<int>(lines_[cursor_row_].size());
}

void Editor::page_up(int visible_rows, bool extend_sel) {
    begin_or_update_selection(extend_sel);
    int target_char = cursor_col_chars();
    cursor_row_ = std::max(0, cursor_row_ - std::max(1, visible_rows - 1));
    cursor_col_ = static_cast<int>(utf8_byte_offset(lines_[cursor_row_], target_char));
}

void Editor::page_down(int visible_rows, bool extend_sel) {
    begin_or_update_selection(extend_sel);
    int target_char = cursor_col_chars();
    cursor_row_ = std::min(static_cast<int>(lines_.size()) - 1, cursor_row_ + std::max(1, visible_rows - 1));
    cursor_col_ = static_cast<int>(utf8_byte_offset(lines_[cursor_row_], target_char));
}

void Editor::insert_utf8(const std::string& utf8) {
    if (utf8.empty()) return;
    if (has_selection()) {
        delete_selection();
    } else {
        sel_active_ = false;
    }
    for (size_t i = 0; i < utf8.size();) {
        if (utf8[i] == '\r') {
            ++i;
            continue;
        }
        if (utf8[i] == '\n') {
            insert_newline();
            ++i;
            continue;
        }
        size_t nl = utf8.find_first_of("\r\n", i);
        std::string chunk = (nl == std::string::npos) ? utf8.substr(i) : utf8.substr(i, nl - i);
        lines_[cursor_row_].insert(static_cast<size_t>(cursor_col_), chunk);
        cursor_col_ += static_cast<int>(chunk.size());
        dirty_ = true;
        if (nl == std::string::npos) break;
        i = nl;
    }
}

void Editor::insert_tab() {
    insert_utf8("    ");
}

void Editor::insert_newline() {
    if (has_selection()) {
        delete_selection();
    } else {
        sel_active_ = false;
    }
    std::string& cur = lines_[cursor_row_];
    std::string before = cur.substr(0, static_cast<size_t>(cursor_col_));
    std::string after = cur.substr(static_cast<size_t>(cursor_col_));

    // Calculate current leading spaces
    int indent = 0;
    while (indent < static_cast<int>(before.size()) && before[indent] == ' ') {
        ++indent;
    }

    // Check if trimmed 'before' ends with ':'
    size_t end_non_ws = before.find_last_not_of(" \t");
    if (end_non_ws != std::string::npos && before[end_non_ws] == ':') {
        indent += 4;
    }

    cur = std::move(before);
    std::string new_line(static_cast<size_t>(indent), ' ');
    new_line += after;

    lines_.insert(lines_.begin() + cursor_row_ + 1, std::move(new_line));
    ++cursor_row_;
    cursor_col_ = indent;
    dirty_ = true;
}

void Editor::backspace() {
    if (has_selection()) {
        delete_selection();
        return;
    }
    sel_active_ = false;
    if (cursor_col_ > 0) {
        std::string& ln = lines_[cursor_row_];
        // Smart 4-space dedent: if all characters left of cursor are spaces
        bool only_spaces_left = true;
        for (int i = 0; i < cursor_col_; ++i) {
            if (ln[i] != ' ') {
                only_spaces_left = false;
                break;
            }
        }
        if (only_spaces_left && cursor_col_ >= 4) {
            int remove_count = cursor_col_ % 4;
            if (remove_count == 0) remove_count = 4;
            ln.erase(static_cast<size_t>(cursor_col_ - remove_count), static_cast<size_t>(remove_count));
            cursor_col_ -= remove_count;
            dirty_ = true;
            return;
        }

        int prev = cursor_col_ - 1;
        while (prev > 0 && (static_cast<unsigned char>(ln[prev]) & 0xC0) == 0x80) {
            --prev;
        }
        ln.erase(static_cast<size_t>(prev), static_cast<size_t>(cursor_col_ - prev));
        cursor_col_ = prev;
        dirty_ = true;
    } else if (cursor_row_ > 0) {
        std::string tail = std::move(lines_[cursor_row_]);
        lines_.erase(lines_.begin() + cursor_row_);
        --cursor_row_;
        cursor_col_ = static_cast<int>(lines_[cursor_row_].size());
        lines_[cursor_row_] += tail;
        dirty_ = true;
    }
}

void Editor::del() {
    if (has_selection()) {
        delete_selection();
        return;
    }
    sel_active_ = false;
    std::string& ln = lines_[cursor_row_];
    if (cursor_col_ < static_cast<int>(ln.size())) {
        int next = cursor_col_ + 1;
        while (next < static_cast<int>(ln.size()) &&
               (static_cast<unsigned char>(ln[next]) & 0xC0) == 0x80) {
            ++next;
        }
        ln.erase(static_cast<size_t>(cursor_col_), static_cast<size_t>(next - cursor_col_));
        dirty_ = true;
    } else if (cursor_row_ + 1 < static_cast<int>(lines_.size())) {
        ln += lines_[cursor_row_ + 1];
        lines_.erase(lines_.begin() + cursor_row_ + 1);
        dirty_ = true;
    }
}

void Editor::ensure_visible(int visible_rows, int visible_cols) {
    if (visible_rows < 1) visible_rows = 1;
    if (visible_cols < 1) visible_cols = 1;

    if (cursor_row_ < scroll_row_) {
        scroll_row_ = cursor_row_;
    } else if (cursor_row_ >= scroll_row_ + visible_rows) {
        scroll_row_ = cursor_row_ - visible_rows + 1;
    }

    int col_chars = cursor_col_chars();
    if (col_chars < scroll_col_) {
        scroll_col_ = col_chars;
    } else if (col_chars >= scroll_col_ + visible_cols) {
        scroll_col_ = col_chars - visible_cols + 1;
    }
}

void Editor::goto_line(int one_based_line) {
    if (lines_.empty()) return;
    int idx = std::clamp(one_based_line - 1, 0, static_cast<int>(lines_.size()) - 1);
    cursor_row_ = idx;
    cursor_col_ = 0;
    sel_active_ = false;
}

bool Editor::find_next(const std::string& query, bool from_cursor_next) {
    if (query.empty() || lines_.empty()) return false;
    int start_row = cursor_row_;
    int start_col = cursor_col_ + (from_cursor_next ? 1 : 0);

    for (int pass = 0; pass < 2; ++pass) {
        int r_begin = (pass == 0) ? start_row : 0;
        int r_end = (pass == 0) ? static_cast<int>(lines_.size()) : start_row + 1;
        for (int r = r_begin; r < r_end; ++r) {
            size_t search_from = 0;
            if (pass == 0 && r == start_row) {
                search_from = static_cast<size_t>(std::min(start_col, static_cast<int>(lines_[r].size())));
            }
            size_t pos = lines_[r].find(query, search_from);
            if (pos != std::string::npos) {
                sel_active_ = true;
                sel_anchor_row_ = r;
                sel_anchor_col_ = static_cast<int>(pos);
                cursor_row_ = r;
                cursor_col_ = static_cast<int>(pos + query.size());
                return true;
            }
        }
    }
    return false;
}

void Editor::clear_errors() {
    line_errors_.clear();
}

void Editor::set_line_error(int one_based_line, const std::string& msg) {
    if (one_based_line >= 1) {
        line_errors_[one_based_line] = msg;
    }
}

std::vector<bool> Editor::compute_multiline_states() const {
    std::vector<bool> states(lines_.size(), false);
    std::vector<TokenKind> tmp;
    bool in_str = false;
    for (size_t i = 0; i < lines_.size(); ++i) {
        states[i] = in_str;
        in_str = highlight_f1ux_line(lines_[i], in_str, tmp);
    }
    return states;
}

} // namespace f1ux_tui
