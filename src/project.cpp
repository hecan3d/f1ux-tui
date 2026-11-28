#include "project.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace f1ux_tui {

namespace {

std::string trim(const std::string& s) {
    size_t b = 0;
    while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    size_t e = s.size();
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

std::string strip_comment(const std::string& line) {
    bool in_double = false;
    bool in_single = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (c == '\\' && (in_double || in_single) && i + 1 < line.size()) {
            ++i;
            continue;
        }
        if (c == '"' && !in_single) in_double = !in_double;
        else if (c == '\'' && !in_double) in_single = !in_single;
        else if (c == '#' && !in_double && !in_single) return line.substr(0, i);
    }
    return line;
}

std::string unquote(const std::string& val) {
    std::string t = trim(val);
    if (t.size() >= 2 &&
        ((t.front() == '"' && t.back() == '"') || (t.front() == '\'' && t.back() == '\''))) {
        return t.substr(1, t.size() - 2);
    }
    return t;
}

std::string to_lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

bool load_f1xproj(const std::string& path, ProjectConfig& out_cfg, std::string& err_msg) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) {
        err_msg = "Cannot open project file: " + path;
        return false;
    }

    out_cfg = ProjectConfig{};
    std::error_code ec;
    fs::path p = fs::weakly_canonical(fs::path(path), ec);
    if (ec) p = fs::path(path);
    out_cfg.root_dir = p.has_parent_path() ? p.parent_path().string() : ".";
    if (out_cfg.root_dir.empty()) out_cfg.root_dir = ".";

    std::string raw_line;
    std::string section;
    while (std::getline(ifs, raw_line)) {
        std::string line = trim(strip_comment(raw_line));
        if (line.empty()) continue;
        if (line.front() == '[' && line.back() == ']') {
            section = to_lower(trim(line.substr(1, line.size() - 2)));
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = to_lower(trim(line.substr(0, eq)));
        std::string val = unquote(line.substr(eq + 1));

        if (section.empty() || section == "project" || section == "build") {
            if (key == "name" && !val.empty()) out_cfg.name = val;
            else if (key == "entry" && !val.empty()) out_cfg.entry = val;
        }
    }

    out_cfg.loaded = true;
    return true;
}

bool create_f1ux_project(const std::string& dir_path, const std::string& name, std::string& out_entry, std::string& err_msg) {
    if (dir_path.empty()) {
        err_msg = "Project path cannot be empty";
        return false;
    }
    std::error_code ec;
    fs::path root(dir_path);
    fs::create_directories(root / "src", ec);
    if (ec) {
        err_msg = "Failed to create directory: " + ec.message();
        return false;
    }

    std::string proj_name = name.empty() ? root.filename().string() : name;
    if (proj_name.empty()) proj_name = "f1ux_app";

    fs::path proj_file = root / "project.f1xproj";
    if (!fs::exists(proj_file, ec)) {
        std::ofstream pfs(proj_file, std::ios::binary);
        if (!pfs.is_open()) {
            err_msg = "Cannot write project.f1xproj";
            return false;
        }
        pfs << "[project]\n"
            << "name = \"" << proj_name << "\"\n"
            << "entry = \"src/main.f1x\"\n"
            << "opt_level = 2\n";
    }

    fs::path entry_file = root / "src" / "main.f1x";
    if (!fs::exists(entry_file, ec)) {
        std::ofstream mfs(entry_file, std::ios::binary);
        if (!mfs.is_open()) {
            err_msg = "Cannot write src/main.f1x";
            return false;
        }
        mfs << "fn main() -> i32:\n"
            << "    print(\"Hello from " << proj_name << "!\")\n"
            << "    return 0\n";
    }

    out_entry = entry_file.string();
    return true;
}

std::string RecentProjects::config_dir() {
    const char* home = nullptr;
#ifdef _WIN32
    home = std::getenv("USERPROFILE");
    if (!home) home = std::getenv("HOMEPATH");
#else
    home = std::getenv("HOME");
#endif
    fs::path base = home ? fs::path(home) : fs::path(".");
    return (base / ".f1ux-tui").string();
}

std::vector<std::string> RecentProjects::load() {
    std::vector<std::string> list;
    fs::path file = fs::path(config_dir()) / "recent.txt";
    std::ifstream ifs(file);
    if (!ifs.is_open()) return list;

    std::string line;
    std::error_code ec;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (fs::exists(line, ec) && std::find(list.begin(), list.end(), line) == list.end()) {
            list.push_back(line);
        }
        if (list.size() >= 8) break;
    }
    return list;
}

void RecentProjects::add(const std::string& path) {
    if (path.empty()) return;
    std::error_code ec;
    fs::path canon = fs::weakly_canonical(fs::path(path), ec);
    std::string clean = ec ? path : canon.string();

    auto list = load();
    list.erase(std::remove(list.begin(), list.end(), clean), list.end());
    list.insert(list.begin(), clean);
    if (list.size() > 8) list.resize(8);

    fs::path dir(config_dir());
    fs::create_directories(dir, ec);
    std::ofstream ofs(dir / "recent.txt", std::ios::trunc);
    if (!ofs.is_open()) return;
    for (const auto& item : list) {
        ofs << item << "\n";
    }
}

} // namespace f1ux_tui
