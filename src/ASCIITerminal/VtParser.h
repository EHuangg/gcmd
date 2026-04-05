#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "TerminalBuffer.h"
#include "Utf8.h"

namespace ascii_term {

class VtParser {
public:
    explicit VtParser(TerminalBuffer& buffer);

    void Consume(const std::uint8_t* data, std::size_t size);

private:
    enum class State {
        Ground,
        Escape,
        Csi,
        Osc,
        OscEscape,
    };

    void HandleControl(std::uint8_t byte);
    void HandleEscapeFinal(char finalByte);
    void HandleCsiFinal(char finalByte);
    void HandleSgr(const std::vector<int>& parameters);
    void ResetCsiState();
    std::vector<int> ParseParameters() const;
    int ParameterOrDefault(const std::vector<int>& parameters, std::size_t index, int defaultValue) const;

    bool TryConsumeSgrColor(const std::vector<int>& parameters, std::size_t* index, bool foreground);

    TerminalBuffer& buffer_;
    Utf8Decoder utf8Decoder_;
    State state_ = State::Ground;
    std::string csiParameters_;
    char csiPrivateMarker_ = '\0';
};

}  // namespace ascii_term
