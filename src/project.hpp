#pragma once

#include <string>
#include <vector>

namespace f1ux_tui {

struct ProjectConfig {
    std::string name = "f1ux_app";
    std::string entry = "src/main.f1x";
    std::string root_dir;
    bool loaded = false;
};

// Parses a .f1xproj file (name, entry, etc.)
bool load_f1xproj(const std::string& path, ProjectConfig& out_cfg, std::string& err_msg);

// Creates a new F1ux project (project.f1xproj + src/main.f1x)
bool create_f1ux_project(const std::string& dir_path, const std::string& name, std::string& out_entry, std::string& err_msg);

// Recent projects persistence (~/.f1ux-tui/recent.txt)
class RecentProjects {
public:
    static std::string config_dir();
    static std::vector<std::string> load();
    static void add(const std::string& path);
};

} // namespace f1ux_tui
