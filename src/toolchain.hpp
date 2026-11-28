#pragma once

#include <string>

namespace f1ux_tui {

inline constexpr const char* kAppVersion = "0.2.3";

struct UpdateInfo {
    bool checked = false;
    bool ok = false;
    bool update_available = false;
    std::string latest_tag;
    std::string message;
};

class Toolchain {
public:
    static std::string f1ux_home_dir();

    // Returns path or "f1ux" if found in PATH or ~/.f1ux; empty string if missing.
    static std::string find_f1ux_binary();

    // Shell command to clone & build https://github.com/hecan3d/f1ux.git
    static std::string build_install_command();

    // Synchronous check (intended to be called from a background thread)
    static UpdateInfo check_for_updates();
};

} // namespace f1ux_tui
