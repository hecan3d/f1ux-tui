#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace f1ux_tui {

enum class TokenKind : uint8_t {
    Normal = 0,
    Keyword,
    Type,
    Builtin,
    String,
    Number,
    Comment,
    Attribute,
    Operator
};

struct ColorRGB {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

// Returns true if the line ends inside a """...""" multiline string.
bool highlight_f1ux_line(
    const std::string& line,
    bool in_multiline_str,
    std::vector<TokenKind>& out_tokens
);

ColorRGB token_color(TokenKind kind);

} // namespace f1ux_tui
