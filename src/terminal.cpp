#include "terminal.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#include <poll.h>
#endif

namespace f1ux_tui {

#ifndef _WIN32
namespace {
volatile sig_atomic_t g_resized = 0;
void handle_sigwinch(int) {
    g_resized = 1;
}
} // namespace

struct Terminal::TermiosState {
    struct termios state{};
};
#endif

Terminal::Terminal() = default;

Terminal::~Terminal() {
    shutdown();
}

bool Terminal::init() {
    if (initialized_) return true;

#ifdef _WIN32
    h_in_ = GetStdHandle(STD_INPUT_HANDLE);
    h_out_ = GetStdHandle(STD_OUTPUT_HANDLE);
    if (h_in_ == INVALID_HANDLE_VALUE || h_out_ == INVALID_HANDLE_VALUE) {
        return false;
    }

    orig_out_cp_ = GetConsoleOutputCP();
    orig_in_cp_ = GetConsoleCP();
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    DWORD in_mode = 0;
    DWORD out_mode = 0;
    if (GetConsoleMode(h_in_, &in_mode)) {
        orig_in_mode_ = in_mode;
        // Use ReadConsoleInputW with raw input; disable QuickEdit & Echo/LineInput, enable mouse
        in_mode &= ~(ENABLE_ECHO_INPUT | ENABLE_LINE_INPUT | ENABLE_PROCESSED_INPUT | ENABLE_QUICK_EDIT_MODE);
        in_mode |= ENABLE_WINDOW_INPUT | ENABLE_MOUSE_INPUT | ENABLE_EXTENDED_FLAGS;
        SetConsoleMode(h_in_, in_mode);
    }
    if (GetConsoleMode(h_out_, &out_mode)) {
        orig_out_mode_ = out_mode;
        out_mode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING | DISABLE_NEWLINE_AUTO_RETURN;
        SetConsoleMode(h_out_, out_mode);
    }
#else
    orig_termios_ = new TermiosState();
    if (tcgetattr(STDIN_FILENO, &orig_termios_->state) == -1) {
        delete orig_termios_;
        orig_termios_ = nullptr;
        return false;
    }
    struct termios raw = orig_termios_->state;
    raw.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    raw.c_oflag &= ~(OPOST);
    raw.c_cflag |= (CS8);
    raw.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == -1) {
        delete orig_termios_;
        orig_termios_ = nullptr;
        return false;
    }
    struct sigaction sa{};
    sa.sa_handler = handle_sigwinch;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGWINCH, &sa, nullptr);
#endif

    // Enter alternate screen buffer, enable SGR mouse tracking, hide cursor
#ifdef _WIN32
    write_frame("\x1b[?1049h\x1b[?25l\x1b[2J\x1b[H");
#else
    write_frame("\x1b[?1049h\x1b[?1000h\x1b[?1002h\x1b[?1006h\x1b[?25l\x1b[2J\x1b[H");
#endif
    initialized_ = true;
    return true;
}

void Terminal::shutdown() {
    if (!initialized_) return;
#ifdef _WIN32
    write_frame("\x1b[0m\x1b[?25h\x1b[?1049l");
#else
    write_frame("\x1b[0m\x1b[?1006l\x1b[?1002l\x1b[?1000l\x1b[?25h\x1b[?1049l");
#endif

#ifdef _WIN32
    if (h_in_ && h_in_ != INVALID_HANDLE_VALUE) {
        SetConsoleMode(h_in_, orig_in_mode_);
    }
    if (h_out_ && h_out_ != INVALID_HANDLE_VALUE) {
        SetConsoleMode(h_out_, orig_out_mode_);
    }
    if (orig_out_cp_) SetConsoleOutputCP(orig_out_cp_);
    if (orig_in_cp_) SetConsoleCP(orig_in_cp_);
#else
    if (orig_termios_) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios_->state);
        delete orig_termios_;
        orig_termios_ = nullptr;
    }
#endif
    initialized_ = false;
}

TermSize Terminal::size() const {
    TermSize s;
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO csbi{};
    if (h_out_ && GetConsoleScreenBufferInfo(h_out_, &csbi)) {
        s.width = csbi.srWindow.Right - csbi.srWindow.Left + 1;
        s.height = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
    }
#else
    struct winsize ws{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
        s.width = ws.ws_col;
        s.height = ws.ws_row;
    }
#endif
    if (s.width < 20) s.width = 20;
    if (s.height < 10) s.height = 10;
    return s;
}

#ifdef _WIN32
static std::string codepoint_to_utf8(uint32_t cp) {
    std::string out;
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
        out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    return out;
}
#endif

bool Terminal::poll_event(KeyEvent& ev, int timeout_ms) {
    ev = KeyEvent{};

#ifdef _WIN32
    DWORD wait_res = WaitForSingleObject(h_in_, static_cast<DWORD>(timeout_ms));
    if (wait_res != WAIT_OBJECT_0) {
        return false;
    }

    INPUT_RECORD rec{};
    DWORD read_count = 0;
    while (PeekConsoleInputW(h_in_, &rec, 1, &read_count) && read_count > 0) {
        if (!ReadConsoleInputW(h_in_, &rec, 1, &read_count)) break;

        if (rec.EventType == WINDOW_BUFFER_SIZE_EVENT) {
            ev.key = Key::Resize;
            return true;
        }
        if (rec.EventType == MOUSE_EVENT) {
            const MOUSE_EVENT_RECORD& me = rec.Event.MouseEvent;
            ev.mouse_x = me.dwMousePosition.X;
            ev.mouse_y = me.dwMousePosition.Y;
            ev.shift = (me.dwControlKeyState & SHIFT_PRESSED) != 0;

            if (me.dwEventFlags & MOUSE_WHEELED) {
                int16_t delta = static_cast<int16_t>(HIWORD(me.dwButtonState));
                ev.key = (delta > 0) ? Key::MouseWheelUp : Key::MouseWheelDown;
                return true;
            }
            bool now_left = (me.dwButtonState & FROM_LEFT_1ST_BUTTON_PRESSED) != 0;
            if (me.dwEventFlags == 0) {
                if (now_left && !left_btn_down_) {
                    left_btn_down_ = true;
                    ev.key = Key::MouseDown;
                    ev.mouse_btn = 0;
                    return true;
                }
                if (!now_left && left_btn_down_) {
                    left_btn_down_ = false;
                    ev.key = Key::MouseUp;
                    ev.mouse_btn = 0;
                    return true;
                }
            } else if ((me.dwEventFlags & MOUSE_MOVED) && now_left) {
                ev.key = Key::MouseDrag;
                ev.mouse_btn = 0;
                return true;
            }
            continue;
        }
        if (rec.EventType != KEY_EVENT || !rec.Event.KeyEvent.bKeyDown) {
            continue;
        }

        const KEY_EVENT_RECORD& ke = rec.Event.KeyEvent;
        DWORD mods = ke.dwControlKeyState;
        bool ctrl = (mods & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) != 0;
        bool alt = (mods & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED)) != 0;
        bool shift = (mods & SHIFT_PRESSED) != 0;
        ev.shift = shift;
        ev.alt = alt;

        WORD vk = ke.wVirtualKeyCode;
        WCHAR ch = ke.uChar.UnicodeChar;

        // AltGr on European keyboards sets Ctrl+Alt; allow printable char if ch >= 32
        bool pure_ctrl = ctrl && !alt;

        if (pure_ctrl && vk >= 'A' && vk <= 'Z') {
            ev.key = Key::CtrlChar;
            ev.ctrl = static_cast<char>(vk);
            return true;
        }

        switch (vk) {
            case VK_RETURN: ev.key = Key::Enter; return true;
            case VK_BACK: ev.key = Key::Backspace; return true;
            case VK_DELETE: ev.key = Key::Delete; return true;
            case VK_TAB: ev.key = Key::Tab; return true;
            case VK_ESCAPE: ev.key = Key::Escape; return true;
            case VK_UP: ev.key = Key::Up; return true;
            case VK_DOWN: ev.key = Key::Down; return true;
            case VK_LEFT: ev.key = Key::Left; return true;
            case VK_RIGHT: ev.key = Key::Right; return true;
            case VK_HOME: ev.key = Key::Home; return true;
            case VK_END: ev.key = Key::End; return true;
            case VK_PRIOR: ev.key = Key::PageUp; return true;
            case VK_NEXT: ev.key = Key::PageDown; return true;
            case VK_F1: ev.key = Key::F1; return true;
            case VK_F2: ev.key = Key::F2; return true;
            case VK_F3: ev.key = Key::F3; return true;
            case VK_F4: ev.key = Key::F4; return true;
            case VK_F5: ev.key = Key::F5; return true;
            case VK_F6: ev.key = Key::F6; return true;
            case VK_F7: ev.key = Key::F7; return true;
            case VK_F8: ev.key = Key::F8; return true;
            case VK_F9: ev.key = Key::F9; return true;
            case VK_F10: ev.key = Key::F10; return true;
            case VK_F11: ev.key = Key::F11; return true;
            case VK_F12: ev.key = Key::F12; return true;
            default: break;
        }

        if (ch >= 0xD800 && ch <= 0xDBFF) {
            high_surrogate_ = ch;
            continue;
        }
        if (ch >= 0xDC00 && ch <= 0xDFFF && high_surrogate_ != 0) {
            uint32_t cp = 0x10000 + (((static_cast<uint32_t>(high_surrogate_) - 0xD800) << 10) |
                                     (static_cast<uint32_t>(ch) - 0xDC00));
            high_surrogate_ = 0;
            ev.key = Key::Char;
            ev.utf8 = codepoint_to_utf8(cp);
            return true;
        }
        high_surrogate_ = 0;

        if (ch >= 32) {
            ev.key = Key::Char;
            ev.utf8 = codepoint_to_utf8(ch);
            return true;
        }
    }
    return false;
#else
    if (g_resized) {
        g_resized = 0;
        ev.key = Key::Resize;
        return true;
    }

    struct pollfd pfd{};
    pfd.fd = STDIN_FILENO;
    pfd.events = POLLIN;
    int pr = poll(&pfd, 1, timeout_ms);
    if (pr <= 0) {
        if (g_resized) {
            g_resized = 0;
            ev.key = Key::Resize;
            return true;
        }
        return false;
    }

    unsigned char c = 0;
    if (read(STDIN_FILENO, &c, 1) != 1) return false;

    if (c == '\r' || c == '\n') { ev.key = Key::Enter; return true; }
    if (c == 127 || c == 8) { ev.key = Key::Backspace; return true; }
    if (c == '\t') { ev.key = Key::Tab; return true; }
    if (c >= 1 && c <= 26) {
        ev.key = Key::CtrlChar;
        ev.ctrl = static_cast<char>('A' + c - 1);
        return true;
    }

    if (c == 27) {
        struct pollfd esc_pfd{STDIN_FILENO, POLLIN, 0};
        if (poll(&esc_pfd, 1, 20) <= 0) {
            ev.key = Key::Escape;
            return true;
        }
        char seq[32]{};
        ssize_t n = read(STDIN_FILENO, seq, sizeof(seq) - 1);
        if (n <= 0) {
            ev.key = Key::Escape;
            return true;
        }
        if (seq[0] == '[') {
            if (seq[1] == '<') {
                // SGR mouse: [<b;x;yM or [<b;x;ym
                int b = 0, x = 0, y = 0;
                char term_ch = 0;
                if (std::sscanf(seq + 2, "%d;%d;%d%c", &b, &x, &y, &term_ch) == 4) {
                    ev.mouse_x = (x > 0) ? (x - 1) : 0;
                    ev.mouse_y = (y > 0) ? (y - 1) : 0;
                    ev.shift = (b & 4) != 0;
                    if (b == 64) { ev.key = Key::MouseWheelUp; return true; }
                    if (b == 65) { ev.key = Key::MouseWheelDown; return true; }
                    if ((b & 32) && (b & 3) == 0) { ev.key = Key::MouseDrag; ev.mouse_btn = 0; return true; }
                    if (term_ch == 'M' && (b & 3) == 0) { ev.key = Key::MouseDown; ev.mouse_btn = 0; return true; }
                    if (term_ch == 'm' && (b & 3) == 0) { ev.key = Key::MouseUp; ev.mouse_btn = 0; return true; }
                }
                return false;
            }
            if (seq[1] == '1' && seq[2] == ';' && seq[3] == '2') {
                ev.shift = true;
                if (seq[4] == 'A') { ev.key = Key::Up; return true; }
                if (seq[4] == 'B') { ev.key = Key::Down; return true; }
                if (seq[4] == 'C') { ev.key = Key::Right; return true; }
                if (seq[4] == 'D') { ev.key = Key::Left; return true; }
                if (seq[4] == 'H') { ev.key = Key::Home; return true; }
                if (seq[4] == 'F') { ev.key = Key::End; return true; }
            }
            if (seq[1] == 'A') { ev.key = Key::Up; return true; }
            if (seq[1] == 'B') { ev.key = Key::Down; return true; }
            if (seq[1] == 'C') { ev.key = Key::Right; return true; }
            if (seq[1] == 'D') { ev.key = Key::Left; return true; }
            if (seq[1] == 'H') { ev.key = Key::Home; return true; }
            if (seq[1] == 'F') { ev.key = Key::End; return true; }
            if (seq[1] == '3' && seq[2] == '~') { ev.key = Key::Delete; return true; }
            if (seq[1] == '5' && seq[2] == '~') { ev.key = Key::PageUp; return true; }
            if (seq[1] == '6' && seq[2] == '~') { ev.key = Key::PageDown; return true; }
            if (seq[1] == '1' && seq[2] == '5' && seq[3] == '~') { ev.key = Key::F5; return true; }
            if (seq[1] == '1' && seq[2] == '7' && seq[3] == '~') { ev.key = Key::F6; return true; }
            if (seq[1] == '1' && seq[2] == '8' && seq[3] == '~') { ev.key = Key::F7; return true; }
        } else if (seq[0] == 'O') {
            if (seq[1] == 'P') { ev.key = Key::F1; return true; }
            if (seq[1] == 'Q') { ev.key = Key::F2; return true; }
            if (seq[1] == 'R') { ev.key = Key::F3; return true; }
            if (seq[1] == 'S') { ev.key = Key::F4; return true; }
        }
        ev.key = Key::Escape;
        return true;
    }

    if (c >= 32) {
        ev.key = Key::Char;
        ev.utf8.push_back(static_cast<char>(c));
        int extra = 0;
        if ((c & 0xE0) == 0xC0) extra = 1;
        else if ((c & 0xF0) == 0xE0) extra = 2;
        else if ((c & 0xF8) == 0xF0) extra = 3;
        for (int i = 0; i < extra; ++i) {
            unsigned char b = 0;
            if (read(STDIN_FILENO, &b, 1) == 1) {
                ev.utf8.push_back(static_cast<char>(b));
            }
        }
        return true;
    }
    return false;
#endif
}

void Terminal::write_frame(const std::string& data) {
    if (data.empty()) return;
#ifdef _WIN32
    DWORD written = 0;
    WriteConsoleA(h_out_, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
#else
    size_t total = 0;
    while (total < data.size()) {
        ssize_t n = write(STDOUT_FILENO, data.data() + total, data.size() - total);
        if (n <= 0) break;
        total += static_cast<size_t>(n);
    }
#endif
}

void Terminal::append_move(std::string& out, int row, int col) {
    char buf[32];
    int n = std::snprintf(buf, sizeof(buf), "\x1b[%d;%dH", row + 1, col + 1);
    if (n > 0) out.append(buf, static_cast<size_t>(n));
}

bool Terminal::supports_truecolor() {
    static const bool cached = []() -> bool {
#ifdef _WIN32
        return true;
#else
        const char* ct = std::getenv("COLORTERM");
        if (ct && (std::strcmp(ct, "truecolor") == 0 || std::strcmp(ct, "24bit") == 0)) {
            return true;
        }
        const char* tp = std::getenv("TERM_PROGRAM");
        if (tp && std::strcmp(tp, "Apple_Terminal") == 0) {
            return false;
        }
#ifdef __APPLE__
        return false;
#else
        return false;
#endif
#endif
    }();
    return cached;
}

static uint8_t rgb_to_xterm256(uint8_t r, uint8_t g, uint8_t b) {
    // Grayscale ramp 232..255 (values 8, 18, ..., 238) or 16 (0,0,0) / 231 (255,255,255)
    int max_c = r > g ? (r > b ? r : b) : (g > b ? g : b);
    int min_c = r < g ? (r < b ? r : b) : (g < b ? g : b);
    if (max_c - min_c <= 12) {
        int avg = (static_cast<int>(r) + g + b) / 3;
        if (avg < 4) return 16;
        if (avg > 246) return 231;
        int idx = (avg - 8 + 5) / 10;
        if (idx < 0) idx = 0;
        if (idx > 23) idx = 23;
        return static_cast<uint8_t>(232 + idx);
    }
    auto to_cube = [](uint8_t v) -> int {
        if (v < 48) return 0;
        if (v < 115) return 1;
        return (v - 35) / 40;
    };
    int ri = to_cube(r);
    int gi = to_cube(g);
    int bi = to_cube(b);
    return static_cast<uint8_t>(16 + 36 * ri + 6 * gi + bi);
}

void Terminal::append_fg(std::string& out, uint8_t r, uint8_t g, uint8_t b) {
    char buf[32];
    int n = 0;
    if (supports_truecolor()) {
        n = std::snprintf(buf, sizeof(buf), "\x1b[38;2;%u;%u;%um", r, g, b);
    } else {
        n = std::snprintf(buf, sizeof(buf), "\x1b[38;5;%um", rgb_to_xterm256(r, g, b));
    }
    if (n > 0) out.append(buf, static_cast<size_t>(n));
}

void Terminal::append_bg(std::string& out, uint8_t r, uint8_t g, uint8_t b) {
    char buf[32];
    int n = 0;
    if (supports_truecolor()) {
        n = std::snprintf(buf, sizeof(buf), "\x1b[48;2;%u;%u;%um", r, g, b);
    } else {
        n = std::snprintf(buf, sizeof(buf), "\x1b[48;5;%um", rgb_to_xterm256(r, g, b));
    }
    if (n > 0) out.append(buf, static_cast<size_t>(n));
}

void Terminal::append_reset(std::string& out) {
    out.append("\x1b[0m");
}

void Terminal::append_bold(std::string& out) {
    out.append("\x1b[1m");
}

namespace {
std::string& internal_clipboard() {
    static std::string buf;
    return buf;
}
} // namespace

void Terminal::clipboard_set(const std::string& text) {
    internal_clipboard() = text;
#ifdef _WIN32
    if (OpenClipboard(nullptr)) {
        EmptyClipboard();
        int wlen = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
        if (wlen > 0) {
            HGLOBAL hmem = GlobalAlloc(GMEM_MOVEABLE, static_cast<size_t>(wlen + 1) * sizeof(wchar_t));
            if (hmem) {
                wchar_t* dst = static_cast<wchar_t*>(GlobalLock(hmem));
                if (dst) {
                    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), dst, wlen);
                    dst[wlen] = L'\0';
                    GlobalUnlock(hmem);
                    SetClipboardData(CF_UNICODETEXT, hmem);
                } else {
                    GlobalFree(hmem);
                }
            }
        }
        CloseClipboard();
    }
#elif defined(__APPLE__)
    FILE* p = popen("pbcopy", "w");
    if (p) {
        fwrite(text.data(), 1, text.size(), p);
        pclose(p);
    }
#else
    FILE* p = popen("xclip -selection clipboard 2>/dev/null || xsel --clipboard --input 2>/dev/null", "w");
    if (p) {
        fwrite(text.data(), 1, text.size(), p);
        pclose(p);
    }
#endif
}

std::string Terminal::clipboard_get() {
#ifdef _WIN32
    if (OpenClipboard(nullptr)) {
        HANDLE hdata = GetClipboardData(CF_UNICODETEXT);
        if (hdata) {
            const wchar_t* src = static_cast<const wchar_t*>(GlobalLock(hdata));
            if (src) {
                int len = WideCharToMultiByte(CP_UTF8, 0, src, -1, nullptr, 0, nullptr, nullptr);
                std::string res;
                if (len > 1) {
                    res.resize(static_cast<size_t>(len - 1));
                    WideCharToMultiByte(CP_UTF8, 0, src, -1, res.data(), len - 1, nullptr, nullptr);
                }
                GlobalUnlock(hdata);
                CloseClipboard();
                return res;
            }
        }
        CloseClipboard();
    }
#elif defined(__APPLE__)
    FILE* p = popen("pbpaste", "r");
    if (p) {
        std::string res;
        char buf[1024];
        while (size_t n = fread(buf, 1, sizeof(buf), p)) {
            res.append(buf, n);
        }
        pclose(p);
        if (!res.empty()) return res;
    }
#else
    FILE* p = popen("xclip -o -selection clipboard 2>/dev/null || xsel --clipboard --output 2>/dev/null", "r");
    if (p) {
        std::string res;
        char buf[1024];
        while (size_t n = fread(buf, 1, sizeof(buf), p)) {
            res.append(buf, n);
        }
        pclose(p);
        if (!res.empty()) return res;
    }
#endif
    return internal_clipboard();
}

} // namespace f1ux_tui
