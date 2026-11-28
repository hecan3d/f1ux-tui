#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace f1ux_tui {

class Editor {
public:
    Editor();

    bool load_file(const std::string& path, std::string& err_msg);
    bool save_file(std::string& err_msg);
    void new_file(const std::string& path = "");

    const std::string& file_path() const { return file_path_; }
    std::string file_name() const;
    bool is_dirty() const { return dirty_; }

    const std::vector<std::string>& lines() const { return lines_; }
    int line_count() const { return static_cast<int>(lines_.size()); }

    int cursor_row() const { return cursor_row_; }
    int cursor_col_bytes() const { return cursor_col_; }
    int cursor_col_chars() const; // 0-based codepoint column

    int scroll_row() const { return scroll_row_; }
    int scroll_col() const { return scroll_col_; }

    void move_up(bool extend_sel = false);
    void move_down(bool extend_sel = false);
    void move_left(bool extend_sel = false);
    void move_right(bool extend_sel = false);
    void move_home(bool extend_sel = false);
    void move_end(bool extend_sel = false);
    void page_up(int visible_rows, bool extend_sel = false);
    void page_down(int visible_rows, bool extend_sel = false);

    void set_cursor_pos(int row, int char_col, bool extend_sel);
    void scroll_by(int delta_rows);

    bool has_selection() const;
    void clear_selection();
    void select_all();
    bool selection_range(int& r1, int& c1, int& r2, int& c2) const;
    std::string selected_text() const;
    void delete_selection();

    void insert_utf8(const std::string& utf8);
    void insert_tab();
    void insert_newline();
    void backspace();
    void del();

    void ensure_visible(int visible_rows, int visible_cols);
    void goto_line(int one_based_line);
    bool find_next(const std::string& query, bool from_cursor_next = false);

    void clear_errors();
    void set_line_error(int one_based_line, const std::string& msg);
    const std::unordered_map<int, std::string>& line_errors() const { return line_errors_; }

    // Computes multiline string state at start of each line
    std::vector<bool> compute_multiline_states() const;

    static int utf8_char_count(const std::string& s, size_t max_bytes = std::string::npos);
    static size_t utf8_byte_offset(const std::string& s, int char_idx);

private:
    std::string file_path_;
    std::vector<std::string> lines_;
    int cursor_row_ = 0;
    int cursor_col_ = 0; // byte index in lines_[cursor_row_]
    int scroll_row_ = 0;
    int scroll_col_ = 0; // char column offset
    bool dirty_ = false;
    bool sel_active_ = false;
    int sel_anchor_row_ = 0;
    int sel_anchor_col_ = 0; // byte index
    std::unordered_map<int, std::string> line_errors_; // 1-based line -> error

    void begin_or_update_selection(bool extend_sel);
    void clamp_cursor_col();
};

} // namespace f1ux_tui
