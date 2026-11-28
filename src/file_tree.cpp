#include "file_tree.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace f1ux_tui {

bool FileTree::is_f1ux_filename(const std::string& name) {
    if (name == "project.f1xproj") return true;
    auto dot = name.rfind('.');
    if (dot == std::string::npos) return false;
    std::string ext = name.substr(dot);
    for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return ext == ".f1x" || ext == ".f1xh" || ext == ".f1xproj";
}

void FileTree::set_root(const std::string& root_dir) {
    std::error_code ec;
    fs::path p = fs::weakly_canonical(fs::path(root_dir), ec);
    root_dir_ = ec ? root_dir : p.string();
    expanded_dirs_.clear();
    expanded_dirs_.insert(root_dir_);
    selected_ = 0;
    scroll_ = 0;
    refresh();
}

void FileTree::refresh() {
    entries_.clear();
    if (root_dir_.empty()) return;
    scan_dir(root_dir_, 0);
    if (entries_.empty()) {
        selected_ = 0;
    } else if (selected_ >= static_cast<int>(entries_.size())) {
        selected_ = static_cast<int>(entries_.size()) - 1;
    }
}

void FileTree::scan_dir(const std::string& dir, int depth) {
    std::error_code ec;
    fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec);
    if (ec) return;

    struct RawItem {
        std::string name;
        std::string path;
        bool is_dir;
    };
    std::vector<RawItem> items;

    for (const auto& de : it) {
        std::string name = de.path().filename().string();
        if (name == "." || name == ".." || name == ".git") continue;
        std::error_code tec;
        bool is_dir = de.is_directory(tec);
        items.push_back({name, de.path().string(), is_dir});
    }

    std::sort(items.begin(), items.end(), [](const RawItem& a, const RawItem& b) {
        if (a.is_dir != b.is_dir) return a.is_dir > b.is_dir;
        bool af = !a.is_dir && is_f1ux_filename(a.name);
        bool bf = !b.is_dir && is_f1ux_filename(b.name);
        if (af != bf) return af > bf;
        return a.name < b.name;
    });

    for (const auto& item : items) {
        bool exp = item.is_dir && expanded_dirs_.count(item.path) > 0;
        entries_.push_back({
            item.name,
            item.path,
            depth,
            item.is_dir,
            exp,
            !item.is_dir && is_f1ux_filename(item.name)
        });
        if (exp && depth < 12) {
            scan_dir(item.path, depth + 1);
        }
    }
}

void FileTree::move_up() {
    if (selected_ > 0) --selected_;
}

void FileTree::move_down() {
    if (selected_ + 1 < static_cast<int>(entries_.size())) ++selected_;
}

void FileTree::select_index(int idx) {
    if (idx >= 0 && idx < static_cast<int>(entries_.size())) {
        selected_ = idx;
    }
}

void FileTree::ensure_visible(int visible_rows) {
    if (visible_rows < 1) visible_rows = 1;
    if (selected_ < scroll_) {
        scroll_ = selected_;
    } else if (selected_ >= scroll_ + visible_rows) {
        scroll_ = selected_ - visible_rows + 1;
    }
}

const TreeEntry* FileTree::current_entry() const {
    if (selected_ < 0 || selected_ >= static_cast<int>(entries_.size())) return nullptr;
    return &entries_[selected_];
}

void FileTree::toggle_expand_selected() {
    const TreeEntry* e = current_entry();
    if (!e || !e->is_dir) return;
    std::string path = e->full_path;
    if (expanded_dirs_.count(path)) {
        expanded_dirs_.erase(path);
    } else {
        expanded_dirs_.insert(path);
    }
    refresh();
}

std::string FileTree::target_dir_for_create() const {
    const TreeEntry* e = current_entry();
    if (!e) return root_dir_;
    if (e->is_dir) return e->full_path;
    return fs::path(e->full_path).parent_path().string();
}

bool FileTree::create_file(const std::string& name, std::string& out_path, std::string& err_msg) {
    if (name.empty()) {
        err_msg = "Filename cannot be empty";
        return false;
    }
    fs::path dir(target_dir_for_create());
    fs::path target = dir / name;
    std::error_code ec;
    if (fs::exists(target, ec)) {
        err_msg = "Already exists: " + name;
        return false;
    }
    if (target.has_parent_path()) {
        fs::create_directories(target.parent_path(), ec);
    }
    std::ofstream ofs(target, std::ios::binary);
    if (!ofs.is_open()) {
        err_msg = "Failed to create file: " + name;
        return false;
    }
    ofs.close();
    out_path = target.string();
    expanded_dirs_.insert(dir.string());
    refresh();
    for (int i = 0; i < static_cast<int>(entries_.size()); ++i) {
        if (entries_[i].full_path == out_path) {
            selected_ = i;
            break;
        }
    }
    return true;
}

bool FileTree::rename_selected(const std::string& new_name, std::string& out_path, std::string& err_msg) {
    const TreeEntry* e = current_entry();
    if (!e) {
        err_msg = "Nothing selected";
        return false;
    }
    if (new_name.empty()) {
        err_msg = "New name cannot be empty";
        return false;
    }
    fs::path old_p(e->full_path);
    fs::path new_p = old_p.parent_path() / new_name;
    std::error_code ec;
    if (fs::exists(new_p, ec)) {
        err_msg = "Target already exists: " + new_name;
        return false;
    }
    fs::rename(old_p, new_p, ec);
    if (ec) {
        err_msg = "Rename failed: " + ec.message();
        return false;
    }
    out_path = new_p.string();
    refresh();
    for (int i = 0; i < static_cast<int>(entries_.size()); ++i) {
        if (entries_[i].full_path == out_path) {
            selected_ = i;
            break;
        }
    }
    return true;
}

bool FileTree::delete_selected(std::string& err_msg) {
    const TreeEntry* e = current_entry();
    if (!e) {
        err_msg = "Nothing selected";
        return false;
    }
    std::error_code ec;
    fs::path target(e->full_path);
    if (e->is_dir) {
        fs::remove_all(target, ec);
    } else {
        fs::remove(target, ec);
    }
    if (ec) {
        err_msg = "Delete failed: " + ec.message();
        return false;
    }
    refresh();
    return true;
}

} // namespace f1ux_tui
