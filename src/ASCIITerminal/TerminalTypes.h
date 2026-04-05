#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace ascii_term {

struct Color {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;
};

constexpr bool operator==(const Color& lhs, const Color& rhs) {
    return lhs.r == rhs.r && lhs.g == rhs.g && lhs.b == rhs.b && lhs.a == rhs.a;
}

constexpr bool operator!=(const Color& lhs, const Color& rhs) {
    return !(lhs == rhs);
}

constexpr Color MakeColor(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    return Color{r, g, b, 255};
}

inline constexpr std::array<Color, 16> kConsolePalette = {
    MakeColor(0x0C, 0x0C, 0x0C),
    MakeColor(0x00, 0x37, 0xDA),
    MakeColor(0x13, 0xA1, 0x0E),
    MakeColor(0x3A, 0x96, 0xDD),
    MakeColor(0xC5, 0x0F, 0x1F),
    MakeColor(0x88, 0x17, 0x98),
    MakeColor(0xC1, 0x9C, 0x00),
    MakeColor(0xCC, 0xCC, 0xCC),
    MakeColor(0x76, 0x76, 0x76),
    MakeColor(0x3B, 0x78, 0xFF),
    MakeColor(0x16, 0xC6, 0x0C),
    MakeColor(0x61, 0xD6, 0xD6),
    MakeColor(0xE7, 0x48, 0x56),
    MakeColor(0xB4, 0x00, 0x9E),
    MakeColor(0xF9, 0xF1, 0xA5),
    MakeColor(0xF2, 0xF2, 0xF2),
};

constexpr Color DefaultForeground() {
    return kConsolePalette[7];
}

constexpr Color DefaultBackground() {
    return kConsolePalette[0];
}

struct TextAttributes {
    Color foreground = DefaultForeground();
    Color background = DefaultBackground();
};

struct Cell {
    char32_t glyph = U' ';
    Color foreground = DefaultForeground();
    Color background = DefaultBackground();
};

struct CursorState {
    int column = 0;
    int row = 0;
    bool visible = true;
};

struct GridDimensions {
    short columns = 80;
    short rows = 25;
};

struct TerminalSnapshot {
    int columns = 0;
    int rows = 0;
    std::vector<Cell> cells;
    CursorState cursor;
};

inline Color IndexedColor(int index) {
    const auto clamped = std::clamp(index, 0, static_cast<int>(kConsolePalette.size() - 1));
    return kConsolePalette[clamped];
}

inline Color Xterm256Color(int index) {
    if (index < 0) {
        return DefaultForeground();
    }

    if (index < 16) {
        return IndexedColor(index);
    }

    if (index >= 232 && index <= 255) {
        const auto value = static_cast<std::uint8_t>(8 + ((index - 232) * 10));
        return MakeColor(value, value, value);
    }

    if (index >= 16 && index <= 231) {
        const auto paletteIndex = index - 16;
        const int redIndex = paletteIndex / 36;
        const int greenIndex = (paletteIndex / 6) % 6;
        const int blueIndex = paletteIndex % 6;

        const auto channel = [](int component) -> std::uint8_t {
            return component == 0 ? 0 : static_cast<std::uint8_t>(55 + (component * 40));
        };

        return MakeColor(channel(redIndex), channel(greenIndex), channel(blueIndex));
    }

    return DefaultForeground();
}

std::wstring CodePointToWide(char32_t codePoint);

}  // namespace ascii_term
