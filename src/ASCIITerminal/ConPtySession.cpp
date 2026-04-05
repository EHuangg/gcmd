#include "ConPtySession.h"

#include <array>
#include <vector>

namespace ascii_term {

namespace {

std::wstring QuoteArgument(const std::wstring& argument) {
    if (argument.find_first_of(L" \t\"") == std::wstring::npos) {
        return argument;
    }

    std::wstring quoted = L"\"";
    for (const wchar_t ch : argument) {
        if (ch == L'"') {
            quoted += L"\\\"";
        } else {
            quoted.push_back(ch);
        }
    }
    quoted += L"\"";
    return quoted;
}

}  // namespace

ConPtySession::ConPtySession() {
    ZeroMemory(&processInformation_, sizeof(processInformation_));
}

ConPtySession::~ConPtySession() {
    Close();
}

bool ConPtySession::Start(
    const GridDimensions& dimensions,
    OutputCallback outputCallback,
    ExitCallback exitCallback) {
    Close();

    outputCallback_ = std::move(outputCallback);
    exitCallback_ = std::move(exitCallback);

    if (!CreatePipes()) {
        return false;
    }

    if (!CreatePseudoConsoleHandle(dimensions)) {
        Close();
        return false;
    }

    if (!LaunchShellProcess()) {
        Close();
        return false;
    }

    running_.store(true);
    readerThread_ = std::thread(&ConPtySession::ReaderLoop, this);
    writerThread_ = std::thread(&ConPtySession::WriterLoop, this);
    waitThread_ = std::thread(&ConPtySession::WaitLoop, this);
    return true;
}

void ConPtySession::QueueInput(std::string_view inputBytes) {
    if (!running_.load() || inputBytes.empty()) {
        return;
    }

    {
        std::scoped_lock lock(writeMutex_);
        writeQueue_.emplace(inputBytes);
    }

    writeCv_.notify_one();
}

bool ConPtySession::Resize(const GridDimensions& dimensions) {
    if (pseudoConsole_ == nullptr) {
        return false;
    }

    const COORD size{
        static_cast<SHORT>(std::max<short>(dimensions.columns, 1)),
        static_cast<SHORT>(std::max<short>(dimensions.rows, 1)),
    };

    return SUCCEEDED(ResizePseudoConsole(pseudoConsole_, size));
}

void ConPtySession::Close() {
    const bool wasRunning = running_.exchange(false);
    if (wasRunning) {
        writeCv_.notify_all();
    }

    CloseHandleIfValid(&pseudoConsoleOutputRead_);
    CloseHandleIfValid(&pseudoConsoleInputWrite_);

    if (readerThread_.joinable()) {
        readerThread_.join();
    }

    if (writerThread_.joinable()) {
        writerThread_.join();
    }

    if (waitThread_.joinable()) {
        waitThread_.join();
    }

    if (processInformation_.hThread != nullptr) {
        CloseHandle(processInformation_.hThread);
        processInformation_.hThread = nullptr;
    }

    if (processInformation_.hProcess != nullptr) {
        CloseHandle(processInformation_.hProcess);
        processInformation_.hProcess = nullptr;
    }

    if (pseudoConsole_ != nullptr) {
        ClosePseudoConsole(pseudoConsole_);
        pseudoConsole_ = nullptr;
    }

    CloseHandleIfValid(&pseudoConsoleInputRead_);
    CloseHandleIfValid(&pseudoConsoleOutputWrite_);

    {
        std::scoped_lock lock(writeMutex_);
        std::queue<std::string> empty;
        std::swap(writeQueue_, empty);
    }
}

bool ConPtySession::CreatePipes() {
    SECURITY_ATTRIBUTES securityAttributes{};
    securityAttributes.nLength = sizeof(securityAttributes);
    securityAttributes.bInheritHandle = TRUE;

    if (!CreatePipe(&pseudoConsoleInputRead_, &pseudoConsoleInputWrite_, &securityAttributes, 0)) {
        return false;
    }

    if (!CreatePipe(&pseudoConsoleOutputRead_, &pseudoConsoleOutputWrite_, &securityAttributes, 0)) {
        return false;
    }

    SetHandleInformation(pseudoConsoleInputWrite_, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(pseudoConsoleOutputRead_, HANDLE_FLAG_INHERIT, 0);
    return true;
}

bool ConPtySession::CreatePseudoConsoleHandle(const GridDimensions& dimensions) {
    const COORD size{
        static_cast<SHORT>(std::max<short>(dimensions.columns, 1)),
        static_cast<SHORT>(std::max<short>(dimensions.rows, 1)),
    };

    const HRESULT result = CreatePseudoConsole(
        size,
        pseudoConsoleInputRead_,
        pseudoConsoleOutputWrite_,
        0,
        &pseudoConsole_);

    CloseHandleIfValid(&pseudoConsoleInputRead_);
    CloseHandleIfValid(&pseudoConsoleOutputWrite_);

    return SUCCEEDED(result);
}

bool ConPtySession::LaunchShellProcess() {
    SIZE_T attributeListSize = 0;
    STARTUPINFOEXW startupInfo{};
    startupInfo.StartupInfo.cb = sizeof(startupInfo);

    InitializeProcThreadAttributeList(nullptr, 1, 0, &attributeListSize);
    std::vector<std::byte> attributeBuffer(attributeListSize);
    startupInfo.lpAttributeList =
        reinterpret_cast<PPROC_THREAD_ATTRIBUTE_LIST>(attributeBuffer.data());

    if (!InitializeProcThreadAttributeList(startupInfo.lpAttributeList, 1, 0, &attributeListSize)) {
        return false;
    }

    if (!UpdateProcThreadAttribute(
            startupInfo.lpAttributeList,
            0,
            PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
            pseudoConsole_,
            sizeof(pseudoConsole_),
            nullptr,
            nullptr)) {
        DeleteProcThreadAttributeList(startupInfo.lpAttributeList);
        return false;
    }

    const std::wstring shellPath = ResolveCommandProcessor();
    std::wstring commandLine = QuoteArgument(shellPath);

    const BOOL created = CreateProcessW(
        shellPath.c_str(),
        commandLine.data(),
        nullptr,
        nullptr,
        FALSE,
        EXTENDED_STARTUPINFO_PRESENT,
        nullptr,
        nullptr,
        &startupInfo.StartupInfo,
        &processInformation_);

    DeleteProcThreadAttributeList(startupInfo.lpAttributeList);
    return created == TRUE;
}

std::wstring ConPtySession::ResolveCommandProcessor() const {
    wchar_t buffer[MAX_PATH];
    const DWORD length = GetEnvironmentVariableW(L"ComSpec", buffer, static_cast<DWORD>(std::size(buffer)));
    if (length > 0 && length < std::size(buffer)) {
        return std::wstring(buffer, length);
    }

    return L"C:\\Windows\\System32\\cmd.exe";
}

void ConPtySession::ReaderLoop() {
    std::array<std::uint8_t, 4096> readBuffer{};

    while (running_.load()) {
        DWORD bytesRead = 0;
        const BOOL succeeded = ReadFile(
            pseudoConsoleOutputRead_,
            readBuffer.data(),
            static_cast<DWORD>(readBuffer.size()),
            &bytesRead,
            nullptr);

        if (!succeeded || bytesRead == 0) {
            break;
        }

        if (outputCallback_) {
            outputCallback_(readBuffer.data(), bytesRead);
        }
    }
}

void ConPtySession::WriterLoop() {
    while (running_.load()) {
        std::string nextWrite;
        {
            std::unique_lock lock(writeMutex_);
            writeCv_.wait(lock, [this]() { return !running_.load() || !writeQueue_.empty(); });

            if (!running_.load() && writeQueue_.empty()) {
                return;
            }

            nextWrite = std::move(writeQueue_.front());
            writeQueue_.pop();
        }

        const char* data = nextWrite.data();
        std::size_t remaining = nextWrite.size();

        while (remaining > 0 && running_.load()) {
            DWORD bytesWritten = 0;
            const BOOL succeeded = WriteFile(
                pseudoConsoleInputWrite_,
                data,
                static_cast<DWORD>(remaining),
                &bytesWritten,
                nullptr);

            if (!succeeded || bytesWritten == 0) {
                return;
            }

            data += bytesWritten;
            remaining -= bytesWritten;
        }
    }
}

void ConPtySession::WaitLoop() {
    if (processInformation_.hProcess == nullptr) {
        return;
    }

    WaitForSingleObject(processInformation_.hProcess, INFINITE);

    DWORD exitCode = 0;
    GetExitCodeProcess(processInformation_.hProcess, &exitCode);

    running_.store(false);
    writeCv_.notify_all();

    if (exitCallback_) {
        exitCallback_(exitCode);
    }
}

void ConPtySession::CloseHandleIfValid(HANDLE* handle) {
    if (handle == nullptr) {
        return;
    }

    if (*handle != nullptr && *handle != INVALID_HANDLE_VALUE) {
        CloseHandle(*handle);
        *handle = INVALID_HANDLE_VALUE;
    }
}

}  // namespace ascii_term
