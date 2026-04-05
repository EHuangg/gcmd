# Graphics Command Prompt

This repo now contains a standalone Windows terminal host called `ASCIITerminal`.

## Targets

- `ASCIITerminal.exe`: the main GPU-rendered terminal host.
- `gcmd.exe`: a small launcher alias for surfacing the app under `gcmd`.

## MVP Architecture

- Win32 overlapped window
- ConPTY / pseudoconsole backend
- `cmd.exe` launched inside the pseudoconsole by default
- dedicated read and write threads for ConPTY I/O
- UTF-8 + VT parser into a terminal screen buffer
- D3D11 + Direct2D/DirectWrite renderer for terminal cells
- keyboard forwarding, cursor rendering, and pseudoconsole resize support

## Build

Configure from a Visual Studio developer shell or a machine with the Visual Studio C++ toolchain installed:

```powershell
cmake -S . -B out/build -G "Visual Studio 17 2022" -A x64
cmake --build out/build --config Release
```

## Register `gcmd` For Windows Search

After building, you can register the launcher and a Start Menu shortcut so typing `gcmd` in Windows search surfaces Graphics Command Prompt:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\Register-GCmd.ps1 -BuildDir .\out\build\Release
```

The script registers:

- `HKCU\Software\Microsoft\Windows\CurrentVersion\App Paths\gcmd.exe`
- a Start Menu shortcut named `gcmd.lnk`
