#pragma once

#include <Windows.h>

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <queue>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "TerminalTypes.h"

namespace ascii_term {

class ConPtySession {
public:
    using OutputCallback = std::function<void(const std::uint8_t*, std::size_t)>;
    using ExitCallback = std::function<void(DWORD)>;

    ConPtySession();
    ~ConPtySession();

    bool Start(const GridDimensions& dimensions, OutputCallback outputCallback, ExitCallback exitCallback);
    void QueueInput(std::string_view inputBytes);
    bool Resize(const GridDimensions& dimensions);
    void Close();

private:
    bool CreatePipes();
    bool CreatePseudoConsoleHandle(const GridDimensions& dimensions);
    bool LaunchShellProcess();
    std::wstring ResolveCommandProcessor() const;
    void ReaderLoop();
    void WriterLoop();
    void WaitLoop();
    void CloseHandleIfValid(HANDLE* handle);

    std::atomic<bool> running_{false};
    HANDLE pseudoConsoleInputWrite_ = INVALID_HANDLE_VALUE;
    HANDLE pseudoConsoleOutputRead_ = INVALID_HANDLE_VALUE;
    HANDLE pseudoConsoleInputRead_ = INVALID_HANDLE_VALUE;
    HANDLE pseudoConsoleOutputWrite_ = INVALID_HANDLE_VALUE;
    HPCON pseudoConsole_ = nullptr;
    PROCESS_INFORMATION processInformation_{};

    std::mutex writeMutex_;
    std::condition_variable writeCv_;
    std::queue<std::string> writeQueue_;
    std::thread readerThread_;
    std::thread writerThread_;
    std::thread waitThread_;

    OutputCallback outputCallback_;
    ExitCallback exitCallback_;
};

}  // namespace ascii_term
