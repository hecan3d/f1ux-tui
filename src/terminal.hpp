#pragma once

#include <cstdint>
#include <string>

namespace f1ux_tui {

enum class Key {
    None = 0,
    Char,
    Enter,
    Backspace,
    Delete,
    Tab,
    Escape,
    Up,
    Down,
    Left,
    Right,
    Home,
    End,
    PageUp,
    PageDown,
    F1,
    F2,
    F3,
    F4,
    F5,
    F6,
    F7,
    F8,
    F9,
    F10,
    F11,
    F12,
    CtrlChar,
    Resize,
    MouseDown,
    MouseDrag,
    MouseUp,
    MouseWheelUp,
    MouseWheelDown
};

struct KeyEvent {
    Key key = Key::None;
    std::string utf8; // Valid when key == Key::Char
    char ctrl = 0;    // Uppercase letter 'A'..'Z' when key == Key::CtrlChar
    bool shift = false;
    bool alt = false;
    int mouse_x = 0;
    int mouse_y = 0;
    int mouse_btn = 0;
};

struct TermSize {
    int width = 80;
    int height = 24;
};

class Terminal {
public:
    Terminal();
    ~Terminal();

    Terminal(const Terminal&) = delete;
    Terminal& operator=(const Terminal&) = delete;

    bool init();
    void shutdown();

    TermSize size() const;
    bool poll_event(KeyEvent& ev, int timeout_ms);
    void write_frame(const std::string& data);

    static void append_move(std::string& out, int row, int col); // 0-based
    static void append_fg(std::string& out, uint8_t r, uint8_t g, uint8_t b);
    static void append_bg(std::string& out, uint8_t r, uint8_t g, uint8_t b);
    static void append_reset(std::string& out);
    static void append_bold(std::string& out);
    static bool supports_truecolor();

    static void clipboard_set(const std::string& text);
    static std::string clipboard_get();

private:
    bool initialized_ = false;
#ifdef _WIN32
    void* h_in_ = nullptr;
    void* h_out_ = nullptr;
    uint32_t orig_in_mode_ = 0;
    uint32_t orig_out_mode_ = 0;
    uint32_t orig_out_cp_ = 0;
    uint32_t orig_in_cp_ = 0;
    uint16_t high_surrogate_ = 0;
    bool left_btn_down_ = false;
#else
    struct TermiosState;
    TermiosState* orig_termios_ = nullptr;
#endif
};

} // namespace f1ux_tui
