#pragma once

#include <string>
#include <unordered_set>
#include <vector>

namespace f1ux_tui {

struct TreeEntry {
    std::string name;
    std::string full_path;
    int depth = 0;
    bool is_dir = false;
    bool expanded = false;
    bool is_f1ux_file = false; // .f1x, .f1xh, project.f1xproj
};

class FileTree {
public:
    void set_root(const std::string& root_dir);
    const std::string& root() const { return root_dir_; }

    void refresh();
    const std::vector<TreeEntry>& entries() const { return entries_; }

    int selected() const { return selected_; }
    int scroll() const { return scroll_; }

    void move_up();
    void move_down();
    void select_index(int idx);
    void ensure_visible(int visible_rows);

    const TreeEntry* current_entry() const;
    void toggle_expand_selected();

    // Directory where new files should be created (selected dir or parent of selected file)
    std::string target_dir_for_create() const;

    bool create_file(const std::string& name, std::string& out_path, std::string& err_msg);
    bool rename_selected(const std::string& new_name, std::string& out_path, std::string& err_msg);
    bool delete_selected(std::string& err_msg);

    static bool is_f1ux_filename(const std::string& name);

private:
    std::string root_dir_;
    std::vector<TreeEntry> entries_;
    std::unordered_set<std::string> expanded_dirs_;
    int selected_ = 0;
    int scroll_ = 0;

    void scan_dir(const std::string& dir, int depth);
};

} // namespace f1ux_tui
