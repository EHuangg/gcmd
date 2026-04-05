#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace ascii_term {

class Utf8Decoder {
public:
    bool PushByte(std::uint8_t byte, char32_t* outCodePoint);
    void Reset();

private:
    char32_t codePoint_ = 0;
    int continuationCount_ = 0;
};

std::string EncodeUtf8(char32_t codePoint);

}  // namespace ascii_term
