#include "syntax.hpp"

#include <cctype>
#include <string_view>
#include <unordered_set>

namespace f1ux_tui {

namespace {

const std::unordered_set<std::string_view>& keywords() {
    static const std::unordered_set<std::string_view> kw = {
        "let", "const", "fn", "struct", "enum", "match", "defer", "asm",
        "import", "as", "extern", "inline", "if", "elif", "else", "for",
        "in", "step", "while", "break", "continue", "pass", "return",
        "and", "or", "not", "true", "false", "null"
    };
    return kw;
}

const std::unordered_set<std::string_view>& types() {
    static const std::unordered_set<std::string_view> ty = {
        "i8", "i16", "i32", "i64",
        "u8", "u16", "u32", "u64",
        "f32", "f64", "bool", "str",
        "ptr", "arr", "slice",
        "vec2", "vec3", "vec4", "mat4", "tensor"
    };
    return ty;
}

const std::unordered_set<std::string_view>& builtins() {
    static const std::unordered_set<std::string_view> bi = {
        "gfx", "ml", "math", "mem", "input", "audio",
        "thread", "io", "net", "strings", "os",
        "print", "print_raw", "syscall", "sizeof", "alignof",
        "atomic_load", "atomic_store", "atomic_add", "atomic_cas"
    };
    return bi;
}

bool is_ident_start(unsigned char c) {
    return std::isalpha(c) || c == '_';
}

bool is_ident_char(unsigned char c) {
    return std::isalnum(c) || c == '_';
}

bool is_digit(unsigned char c) {
    return std::isdigit(c) != 0;
}

bool is_hex_digit(unsigned char c) {
    return std::isxdigit(c) != 0;
}

} // namespace

bool highlight_f1ux_line(
    const std::string& line,
    bool in_multiline_str,
    std::vector<TokenKind>& out_tokens
) {
    const size_t n = line.size();
    out_tokens.assign(n, TokenKind::Normal);

    size_t i = 0;
    auto fill = [&](size_t start, size_t end, TokenKind kind) {
        for (size_t k = start; k < end && k < n; ++k) {
            out_tokens[k] = kind;
        }
    };

    if (in_multiline_str) {
        while (i < n) {
            if (i + 2 < n && line[i] == '"' && line[i + 1] == '"' && line[i + 2] == '"') {
                fill(0, i + 3, TokenKind::String);
                i += 3;
                in_multiline_str = false;
                break;
            }
            if (line[i] == '\\' && i + 1 < n) {
                i += 2;
                continue;
            }
            ++i;
        }
        if (in_multiline_str) {
            fill(0, n, TokenKind::String);
            return true;
        }
    }

    while (i < n) {
        unsigned char c = static_cast<unsigned char>(line[i]);

        // Comment
        if (c == '#') {
            fill(i, n, TokenKind::Comment);
            break;
        }

        // Triple-quoted string
        if (i + 2 < n && line[i] == '"' && line[i + 1] == '"' && line[i + 2] == '"') {
            size_t start = i;
            i += 3;
            bool closed = false;
            while (i < n) {
                if (i + 2 < n && line[i] == '"' && line[i + 1] == '"' && line[i + 2] == '"') {
                    i += 3;
                    closed = true;
                    break;
                }
                if (line[i] == '\\' && i + 1 < n) {
                    i += 2;
                    continue;
                }
                ++i;
            }
            fill(start, i, TokenKind::String);
            if (!closed) {
                return true;
            }
            continue;
        }

        // Single-line string
        if (c == '"') {
            size_t start = i++;
            while (i < n) {
                if (line[i] == '\\' && i + 1 < n) {
                    i += 2;
                    continue;
                }
                if (line[i] == '"') {
                    ++i;
                    break;
                }
                ++i;
            }
            fill(start, i, TokenKind::String);
            continue;
        }

        // Attributes like @align, @packed, @export
        if (c == '@' && i + 1 < n && is_ident_start(static_cast<unsigned char>(line[i + 1]))) {
            size_t start = i++;
            while (i < n && is_ident_char(static_cast<unsigned char>(line[i]))) {
                ++i;
            }
            fill(start, i, TokenKind::Attribute);
            continue;
        }

        // Numbers and suffixes (_u8, _i32, _u64, etc.)
        if (is_digit(c)) {
            size_t start = i;
            if (c == '0' && i + 1 < n && (line[i + 1] == 'x' || line[i + 1] == 'X')) {
                i += 2;
                while (i < n && (is_hex_digit(static_cast<unsigned char>(line[i])) || line[i] == '_')) {
                    if (line[i] == '_' && i + 1 < n && (line[i + 1] == 'u' || line[i + 1] == 'i' || line[i + 1] == 'f')) {
                        // Type suffix starts
                        while (i < n && is_ident_char(static_cast<unsigned char>(line[i]))) ++i;
                        break;
                    }
                    ++i;
                }
            } else if (c == '0' && i + 1 < n && (line[i + 1] == 'b' || line[i + 1] == 'B')) {
                i += 2;
                while (i < n && (line[i] == '0' || line[i] == '1' || line[i] == '_')) {
                    if (line[i] == '_' && i + 1 < n && (line[i + 1] == 'u' || line[i + 1] == 'i' || line[i + 1] == 'f')) {
                        while (i < n && is_ident_char(static_cast<unsigned char>(line[i]))) ++i;
                        break;
                    }
                    ++i;
                }
            } else {
                while (i < n && (is_digit(static_cast<unsigned char>(line[i])) || line[i] == '_')) {
                    if (line[i] == '_' && i + 1 < n && (line[i + 1] == 'u' || line[i + 1] == 'i' || line[i + 1] == 'f')) {
                        while (i < n && is_ident_char(static_cast<unsigned char>(line[i]))) ++i;
                        break;
                    }
                    ++i;
                }
                if (i < n && line[i] == '.' && i + 1 < n && is_digit(static_cast<unsigned char>(line[i + 1]))) {
                    ++i;
                    while (i < n && (is_digit(static_cast<unsigned char>(line[i])) || line[i] == '_')) {
                        if (line[i] == '_' && i + 1 < n && (line[i + 1] == 'u' || line[i + 1] == 'i' || line[i + 1] == 'f')) {
                            while (i < n && is_ident_char(static_cast<unsigned char>(line[i]))) ++i;
                            break;
                        }
                        ++i;
                    }
                }
            }
            // Catch trailing type suffix if not consumed yet
            if (i < n && line[i] == '_' && i + 1 < n && (line[i + 1] == 'u' || line[i + 1] == 'i' || line[i + 1] == 'f')) {
                while (i < n && is_ident_char(static_cast<unsigned char>(line[i]))) ++i;
            }
            fill(start, i, TokenKind::Number);
            continue;
        }

        // Identifiers / keywords / types / builtins
        if (is_ident_start(c)) {
            size_t start = i++;
            while (i < n && is_ident_char(static_cast<unsigned char>(line[i]))) {
                ++i;
            }
            std::string_view word(line.data() + start, i - start);
            if (keywords().count(word)) {
                fill(start, i, TokenKind::Keyword);
            } else if (types().count(word)) {
                fill(start, i, TokenKind::Type);
            } else if (builtins().count(word)) {
                fill(start, i, TokenKind::Builtin);
            }
            continue;
        }

        // Operators & punctuation
        if (std::ispunct(c)) {
            out_tokens[i] = TokenKind::Operator;
        }
        ++i;
    }

    return false;
}

ColorRGB token_color(TokenKind kind) {
    switch (kind) {
        case TokenKind::Keyword:   return {255, 123, 114}; // Industrial coral/red-orange
        case TokenKind::Type:      return {121, 192, 255}; // Steel cyan-blue
        case TokenKind::Builtin:   return {210, 168, 255}; // Soft violet
        case TokenKind::String:    return {152, 195, 121}; // Muted olive-green
        case TokenKind::Number:    return {242, 204,  96}; // Amber gold
        case TokenKind::Comment:   return {110, 118, 129}; // Slate gray
        case TokenKind::Attribute: return {255, 166,  87}; // Copper orange
        case TokenKind::Operator:  return {139, 148, 158}; // Cool gray
        case TokenKind::Normal:
        default:                   return {216, 222, 233}; // Crisp off-white
    }
}

} // namespace f1ux_tui
