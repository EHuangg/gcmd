#include "VtParser.h"

#include <algorithm>
#include <cctype>

namespace ascii_term {

namespace {

int AsOneBasedOrDefault(int value, int defaultValue) {
    return value <= 0 ? defaultValue : value;
}

}  // namespace

VtParser::VtParser(TerminalBuffer& buffer) : buffer_(buffer) {}

void VtParser::Consume(const std::uint8_t* data, std::size_t size) {
    if (data == nullptr) {
        return;
    }

    for (std::size_t index = 0; index < size; ++index) {
        const auto byte = data[index];

        switch (state_) {
        case State::Ground: {
            if (byte == 0x1B) {
                utf8Decoder_.Reset();
                state_ = State::Escape;
                break;
            }

            if (byte < 0x20 || byte == 0x7F) {
                HandleControl(byte);
                break;
            }

            char32_t codePoint = 0;
            if (utf8Decoder_.PushByte(byte, &codePoint)) {
                buffer_.PutCodePoint(codePoint);
            }
            break;
        }
        case State::Escape:
            HandleEscapeFinal(static_cast<char>(byte));
            break;
        case State::Csi:
            if (byte >= 0x30 && byte <= 0x3F) {
                if ((byte == '?' || byte == '>') && csiParameters_.empty()) {
                    csiPrivateMarker_ = static_cast<char>(byte);
                } else {
                    csiParameters_.push_back(static_cast<char>(byte));
                }
                break;
            }

            if (byte >= 0x20 && byte <= 0x2F) {
                break;
            }

            if (byte >= 0x40 && byte <= 0x7E) {
                HandleCsiFinal(static_cast<char>(byte));
                ResetCsiState();
            } else {
                ResetCsiState();
            }
            break;
        case State::Osc:
            if (byte == 0x07) {
                state_ = State::Ground;
            } else if (byte == 0x1B) {
                state_ = State::OscEscape;
            }
            break;
        case State::OscEscape:
            state_ = State::Ground;
            break;
        }
    }
}

void VtParser::HandleControl(std::uint8_t byte) {
    switch (byte) {
    case '\b':
        buffer_.Backspace();
        break;
    case '\t':
        buffer_.Tab();
        break;
    case '\n':
    case '\v':
    case '\f':
        buffer_.LineFeed();
        break;
    case '\r':
        buffer_.CarriageReturn();
        break;
    default:
        break;
    }
}

void VtParser::HandleEscapeFinal(char finalByte) {
    switch (finalByte) {
    case '[':
        ResetCsiState();
        state_ = State::Csi;
        break;
    case ']':
        state_ = State::Osc;
        break;
    case '7':
        buffer_.SaveCursor();
        state_ = State::Ground;
        break;
    case '8':
        buffer_.RestoreCursor();
        state_ = State::Ground;
        break;
    case 'D':
        buffer_.LineFeed();
        state_ = State::Ground;
        break;
    case 'E':
        buffer_.CarriageReturn();
        buffer_.LineFeed();
        state_ = State::Ground;
        break;
    case 'c':
        buffer_.EraseDisplay(2);
        buffer_.ResetAttributes();
        state_ = State::Ground;
        break;
    default:
        state_ = State::Ground;
        break;
    }
}

void VtParser::HandleCsiFinal(char finalByte) {
    const auto parameters = ParseParameters();

    switch (finalByte) {
    case 'A':
        buffer_.MoveCursorRelative(0, -AsOneBasedOrDefault(ParameterOrDefault(parameters, 0, 1), 1));
        break;
    case 'B':
        buffer_.MoveCursorRelative(0, AsOneBasedOrDefault(ParameterOrDefault(parameters, 0, 1), 1));
        break;
    case 'C':
        buffer_.MoveCursorRelative(AsOneBasedOrDefault(ParameterOrDefault(parameters, 0, 1), 1), 0);
        break;
    case 'D':
        buffer_.MoveCursorRelative(-AsOneBasedOrDefault(ParameterOrDefault(parameters, 0, 1), 1), 0);
        break;
    case 'H':
    case 'f': {
        const int row = AsOneBasedOrDefault(ParameterOrDefault(parameters, 0, 1), 1) - 1;
        const int column = AsOneBasedOrDefault(ParameterOrDefault(parameters, 1, 1), 1) - 1;
        buffer_.MoveCursorAbsolute(column, row);
        break;
    }
    case 'J':
        buffer_.EraseDisplay(ParameterOrDefault(parameters, 0, 0));
        break;
    case 'K':
        buffer_.EraseLine(ParameterOrDefault(parameters, 0, 0));
        break;
    case 'P':
        buffer_.DeleteCharacters(AsOneBasedOrDefault(ParameterOrDefault(parameters, 0, 1), 1));
        break;
    case 'X':
        buffer_.EraseCharacters(AsOneBasedOrDefault(ParameterOrDefault(parameters, 0, 1), 1));
        break;
    case '@':
        buffer_.InsertBlankCharacters(AsOneBasedOrDefault(ParameterOrDefault(parameters, 0, 1), 1));
        break;
    case 'm':
        HandleSgr(parameters);
        break;
    case 's':
        buffer_.SaveCursor();
        break;
    case 'u':
        buffer_.RestoreCursor();
        break;
    case 'h':
        if (csiPrivateMarker_ == '?' && ParameterOrDefault(parameters, 0, 0) == 25) {
            buffer_.SetCursorVisible(true);
        }
        break;
    case 'l':
        if (csiPrivateMarker_ == '?' && ParameterOrDefault(parameters, 0, 0) == 25) {
            buffer_.SetCursorVisible(false);
        }
        break;
    default:
        break;
    }
}

void VtParser::HandleSgr(const std::vector<int>& parameters) {
    if (parameters.empty()) {
        buffer_.ResetAttributes();
        return;
    }

    for (std::size_t index = 0; index < parameters.size(); ++index) {
        const int parameter = parameters[index];

        if (parameter == 0) {
            buffer_.ResetAttributes();
            continue;
        }

        if (parameter == 39) {
            buffer_.SetForeground(DefaultForeground());
            continue;
        }

        if (parameter == 49) {
            buffer_.SetBackground(DefaultBackground());
            continue;
        }

        if (parameter >= 30 && parameter <= 37) {
            buffer_.SetForeground(IndexedColor(parameter - 30));
            continue;
        }

        if (parameter >= 40 && parameter <= 47) {
            buffer_.SetBackground(IndexedColor(parameter - 40));
            continue;
        }

        if (parameter >= 90 && parameter <= 97) {
            buffer_.SetForeground(IndexedColor(parameter - 90 + 8));
            continue;
        }

        if (parameter >= 100 && parameter <= 107) {
            buffer_.SetBackground(IndexedColor(parameter - 100 + 8));
            continue;
        }

        if (parameter == 38 || parameter == 48) {
            if (TryConsumeSgrColor(parameters, &index, parameter == 38)) {
                continue;
            }
        }
    }
}

void VtParser::ResetCsiState() {
    csiParameters_.clear();
    csiPrivateMarker_ = '\0';
    state_ = State::Ground;
}

std::vector<int> VtParser::ParseParameters() const {
    if (csiParameters_.empty()) {
        return {};
    }

    std::vector<int> parameters;
    std::string current;

    for (char ch : csiParameters_) {
        if (ch == ';') {
            parameters.push_back(current.empty() ? 0 : std::stoi(current));
            current.clear();
        } else if (std::isdigit(static_cast<unsigned char>(ch))) {
            current.push_back(ch);
        }
    }

    if (!current.empty() || !csiParameters_.empty()) {
        parameters.push_back(current.empty() ? 0 : std::stoi(current));
    }

    return parameters;
}

int VtParser::ParameterOrDefault(const std::vector<int>& parameters, std::size_t index, int defaultValue) const {
    if (index >= parameters.size() || parameters[index] == 0) {
        return defaultValue;
    }

    return parameters[index];
}

bool VtParser::TryConsumeSgrColor(const std::vector<int>& parameters, std::size_t* index, bool foreground) {
    if (index == nullptr) {
        return false;
    }

    const std::size_t baseIndex = *index;
    if (baseIndex + 1 >= parameters.size()) {
        return false;
    }

    const int colorMode = parameters[baseIndex + 1];

    if (colorMode == 5) {
        if (baseIndex + 2 >= parameters.size()) {
            return false;
        }

        const auto color = Xterm256Color(parameters[baseIndex + 2]);
        if (foreground) {
            buffer_.SetForeground(color);
        } else {
            buffer_.SetBackground(color);
        }

        *index = baseIndex + 2;
        return true;
    }

    if (colorMode == 2) {
        if (baseIndex + 4 >= parameters.size()) {
            return false;
        }

        const auto color = MakeColor(
            static_cast<std::uint8_t>(std::clamp(parameters[baseIndex + 2], 0, 255)),
            static_cast<std::uint8_t>(std::clamp(parameters[baseIndex + 3], 0, 255)),
            static_cast<std::uint8_t>(std::clamp(parameters[baseIndex + 4], 0, 255)));

        if (foreground) {
            buffer_.SetForeground(color);
        } else {
            buffer_.SetBackground(color);
        }

        *index = baseIndex + 4;
        return true;
    }

    return false;
}

}  // namespace ascii_term
