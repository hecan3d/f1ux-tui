#include "toolchain.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace f1ux_tui {

namespace {

bool run_silent_check(const std::string& cmd) {
#ifdef _WIN32
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::string line = "cmd.exe /C " + cmd + " >NUL 2>&1";
    if (!CreateProcessA(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        return false;
    }
    WaitForSingleObject(pi.hProcess, 5000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return code == 0;
#else
    std::string full = cmd + " >/dev/null 2>&1";
    return std::system(full.c_str()) == 0;
#endif
}

std::string run_capture(const std::string& cmd) {
    std::string out;
#ifdef _WIN32
    FILE* p = _popen(cmd.c_str(), "r");
#else
    FILE* p = popen(cmd.c_str(), "r");
#endif
    if (!p) return out;
    char buf[1024];
    while (size_t n = std::fread(buf, 1, sizeof(buf), p)) {
        out.append(buf, n);
    }
#ifdef _WIN32
    _pclose(p);
#else
    pclose(p);
#endif
    return out;
}

int compare_semver(std::string a, std::string b) {
    if (!a.empty() && (a[0] == 'v' || a[0] == 'V')) a.erase(0, 1);
    if (!b.empty() && (b[0] == 'v' || b[0] == 'V')) b.erase(0, 1);
    auto parse = [](const std::string& s) {
        int parts[3] = {0, 0, 0};
        std::sscanf(s.c_str(), "%d.%d.%d", &parts[0], &parts[1], &parts[2]);
        return parts[0] * 1000000 + parts[1] * 1000 + parts[2];
    };
    int va = parse(a);
    int vb = parse(b);
    if (va < vb) return -1;
    if (va > vb) return 1;
    return 0;
}

} // namespace

std::string Toolchain::f1ux_home_dir() {
    const char* home = nullptr;
#ifdef _WIN32
    home = std::getenv("USERPROFILE");
    if (!home) home = std::getenv("HOMEPATH");
#else
    home = std::getenv("HOME");
#endif
    fs::path base = home ? fs::path(home) : fs::path(".");
    return (base / ".f1ux").string();
}

std::string Toolchain::find_f1ux_binary() {
#ifdef _WIN32
    if (run_silent_check("where f1ux")) {
        return "f1ux";
    }
    const char* exe = "f1ux.exe";
#else
    if (run_silent_check("command -v f1ux")) {
        return "f1ux";
    }
    const char* exe = "f1ux";
#endif

    fs::path root(f1ux_home_dir());
    std::error_code ec;
    fs::path candidates[] = {
        root / "bin" / exe,
        root / "src" / "build" / "bin" / "Release" / exe,
        root / "src" / "build" / "bin" / exe,
        root / "src" / "build" / "Release" / exe,
        root / "src" / "build" / exe
    };
    for (const auto& c : candidates) {
        if (fs::exists(c, ec) && fs::is_regular_file(c, ec)) {
            return c.string();
        }
    }
    return {};
}

std::string Toolchain::build_install_command() {
    fs::path root(f1ux_home_dir());
    fs::path src_dir = root / "src";
    fs::path build_dir = src_dir / "build";

#ifdef _WIN32
    std::string s_dir = src_dir.string();
    std::string b_dir = build_dir.string();
    return "(if exist \"" + s_dir + "\\.git\" (git -C \"" + s_dir + "\" pull) else (git clone --depth 1 https://github.com/hecan3d/f1ux.git \"" + s_dir + "\")) && "
           "cmake -S \"" + s_dir + "\" -B \"" + b_dir + "\" -DCMAKE_BUILD_TYPE=Release && "
           "cmake --build \"" + b_dir + "\" --config Release";
#else
    std::string s_dir = src_dir.string();
    std::string b_dir = build_dir.string();
    return "mkdir -p \"" + root.string() + "\" && "
           "(if [ -d \"" + s_dir + "/.git\" ]; then git -C \"" + s_dir + "\" pull; else git clone --depth 1 https://github.com/hecan3d/f1ux.git \"" + s_dir + "\"; fi) && "
           "cmake -S \"" + s_dir + "\" -B \"" + b_dir + "\" -DCMAKE_BUILD_TYPE=Release && "
           "cmake --build \"" + b_dir + "\" --config Release -j4";
#endif
}

UpdateInfo Toolchain::check_for_updates() {
    UpdateInfo info;
    info.checked = true;

#ifdef _WIN32
    std::string cmd = "curl.exe -fsSL -m 5 -H \"User-Agent: f1ux-tui\" https://api.github.com/repos/hecan3d/f1ux-tui/releases/latest 2>NUL";
#else
    std::string cmd = "curl -fsSL -m 5 -H \"User-Agent: f1ux-tui\" https://api.github.com/repos/hecan3d/f1ux-tui/releases/latest 2>/dev/null";
#endif
    std::string body = run_capture(cmd);
    if (body.empty()) {
        info.ok = false;
        info.message = "Update check failed (offline or GitHub unreachable)";
        return info;
    }

    size_t pos = body.find("\"tag_name\"");
    if (pos == std::string::npos) {
        info.ok = false;
        info.message = "Update check: no release tag found";
        return info;
    }
    size_t colon = body.find(':', pos);
    size_t q1 = body.find('"', colon + 1);
    size_t q2 = (q1 != std::string::npos) ? body.find('"', q1 + 1) : std::string::npos;
    if (q1 == std::string::npos || q2 == std::string::npos) {
        info.ok = false;
        info.message = "Update check: invalid response";
        return info;
    }

    info.ok = true;
    info.latest_tag = body.substr(q1 + 1, q2 - q1 - 1);
    if (compare_semver(kAppVersion, info.latest_tag) < 0) {
        info.update_available = true;
        info.message = "Update available: " + info.latest_tag + " (current v" + std::string(kAppVersion) + ")";
    } else {
        info.update_available = false;
        info.message = "Up to date (v" + std::string(kAppVersion) + ")";
    }
    return info;
}

} // namespace f1ux_tui
