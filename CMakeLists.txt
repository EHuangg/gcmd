cmake_minimum_required(VERSION 3.24)

project(GraphicsCommandPrompt LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(ASCIITerminalCore STATIC
    src/ASCIITerminal/App.cpp
    src/ASCIITerminal/ConPtySession.cpp
    src/ASCIITerminal/Renderer.cpp
    src/ASCIITerminal/TerminalBuffer.cpp
    src/ASCIITerminal/Utf8.cpp
    src/ASCIITerminal/VtParser.cpp
)

target_include_directories(ASCIITerminalCore
    PRIVATE
        src/ASCIITerminal
)

target_compile_definitions(ASCIITerminalCore
    PRIVATE
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _WIN32_WINNT=0x0A00
)

target_link_libraries(ASCIITerminalCore
    PRIVATE
        advapi32
        d2d1
        d3d11
        dwrite
        dxgi
        gdi32
        ole32
        shell32
        user32
)

add_executable(ASCIITerminal WIN32
    resources/ASCIITerminal.rc
    src/ASCIITerminal/WinMain.cpp
)

target_link_libraries(ASCIITerminal
    PRIVATE
        ASCIITerminalCore
)

target_compile_definitions(ASCIITerminal
    PRIVATE
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _WIN32_WINNT=0x0A00
)

set_target_properties(ASCIITerminal PROPERTIES OUTPUT_NAME "ASCIITerminal")

add_executable(gcmd WIN32
    resources/GCmdLauncher.rc
    src/GCmdLauncher/WinMain.cpp
)

target_compile_definitions(gcmd
    PRIVATE
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _WIN32_WINNT=0x0A00
)

target_link_libraries(gcmd
    PRIVATE
        shell32
        shlwapi
        user32
)

set_target_properties(gcmd PROPERTIES OUTPUT_NAME "gcmd")
