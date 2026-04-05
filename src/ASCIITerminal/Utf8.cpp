#include "Utf8.h"

#include "TerminalTypes.h"

namespace ascii_term {

bool Utf8Decoder::PushByte(std::uint8_t byte, char32_t* outCodePoint) {
    if (outCodePoint == nullptr) {
        return false;
    }

    if (continuationCount_ == 0) {
        if ((byte & 0x80) == 0) {
            *outCodePoint = static_cast<char32_t>(byte);
            return true;
        }

        if ((byte & 0xE0) == 0xC0) {
            codePoint_ = byte & 0x1F;
            continuationCount_ = 1;
            return false;
        }

        if ((byte & 0xF0) == 0xE0) {
            codePoint_ = byte & 0x0F;
            continuationCount_ = 2;
            return false;
        }

        if ((byte & 0xF8) == 0xF0) {
            codePoint_ = byte & 0x07;
            continuationCount_ = 3;
            return false;
        }

        Reset();
        *outCodePoint = U'?';
        return true;
    }

    if ((byte & 0xC0) != 0x80) {
        Reset();
        *outCodePoint = U'?';
        return true;
    }

    codePoint_ = (codePoint_ << 6) | (byte & 0x3F);
    --continuationCount_;

    if (continuationCount_ == 0) {
        *outCodePoint = codePoint_;
        codePoint_ = 0;
        return true;
    }

    return false;
}

void Utf8Decoder::Reset() {
    codePoint_ = 0;
    continuationCount_ = 0;
}

std::string EncodeUtf8(char32_t codePoint) {
    std::string result;

    if (codePoint <= 0x7F) {
        result.push_back(static_cast<char>(codePoint));
        return result;
    }

    if (codePoint <= 0x7FF) {
        result.push_back(static_cast<char>(0xC0 | ((codePoint >> 6) & 0x1F)));
        result.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
        return result;
    }

    if (codePoint <= 0xFFFF) {
        result.push_back(static_cast<char>(0xE0 | ((codePoint >> 12) & 0x0F)));
        result.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
        result.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
        return result;
    }

    result.push_back(static_cast<char>(0xF0 | ((codePoint >> 18) & 0x07)));
    result.push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3F)));
    result.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
    result.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
    return result;
}

std::wstring CodePointToWide(char32_t codePoint) {
    if (codePoint <= 0xFFFF) {
        return std::wstring(1, static_cast<wchar_t>(codePoint));
    }

    codePoint -= 0x10000;
    const wchar_t high = static_cast<wchar_t>(0xD800 + ((codePoint >> 10) & 0x3FF));
    const wchar_t low = static_cast<wchar_t>(0xDC00 + (codePoint & 0x3FF));
    return std::wstring{high, low};
}

}  // namespace ascii_term
