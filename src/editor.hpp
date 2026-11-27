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

    void move_up();
    void move_down();
    void move_left();
    void move_right();
    void move_home();
    void move_end();
    void page_up(int visible_rows);
    void page_down(int visible_rows);

    void insert_utf8(const std::string& utf8);
    void insert_tab();
    void insert_newline();
    void backspace();
    void del();

    void ensure_visible(int visible_rows, int visible_cols);
    void goto_line(int one_based_line);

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
    std::unordered_map<int, std::string> line_errors_; // 1-based line -> error

    void clamp_cursor_col();
};

} // namespace f1ux_tui
