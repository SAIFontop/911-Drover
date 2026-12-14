<p align="center">
  <img src="docs/banner.png" alt="911 Drover" width="760">
</p>

<h1 align="center">911 Drover</h1>

<p align="center"><strong>Voice for Discord Phoenix.</strong></p>

<p align="center">
  <a href="LICENSE"><img alt="License" src="https://img.shields.io/badge/license-MIT-24C595"></a>
  <img alt="Platform" src="https://img.shields.io/badge/platform-Windows%2010%20%7C%2011%20x64-24C595">
  <img alt="Runtime" src="https://img.shields.io/badge/.NET-10-24C595">
  <a href="CODE_SIGNING.md"><img alt="Code signing" src="https://img.shields.io/badge/code%20signing-SignPath%20Foundation-24C595"></a>
</p>

<p align="center">
  <img src="docs/screenshot.png" alt="911 Drover window" width="380">
</p>

## Overview

911 Drover is a small Windows utility that fixes voice connections in **Discord Phoenix**, the official Rust-based Discord client.

A lightweight user-mode DLL is injected into Discord Phoenix. On the first 74-byte UDP voice packet it sends a short pre-handshake sequence (the Drover method) before passing the real packet through, so voice servers accept the session. Everything else runs normally.

- One button: **Activate**
- A tray helper injects automatically on every Discord launch
- No kernel driver, no system files touched, no telemetry
- Self-contained build: no .NET installation required on the target machine

## Download & install

1. Download `911Drover-vX.Y.Z.zip` from the [Releases](https://github.com/SAIFontop/911-Drover/releases/latest) page.
2. Extract the archive anywhere.
3. Run **911Drover.exe** and click **Activate**.
4. Open Discord Phoenix and join a voice channel.

Release builds are code-signed through the SignPath Foundation program:
free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

**Uninstall:** open **911Drover.exe** and click **Uninstall**. It removes the startup entry and the local data folder.

## Requirements

| | |
|---|---|
| OS | Windows 10 or 11, 64-bit |
| Client | Discord Phoenix (official) |
| Runtime | none (self-contained) |

## How it works

| Component | Role |
|---|---|
| `911Drover.exe` (`src/mini`) | Control panel. In `--agent` mode it stays in the tray and injects the DLL when Discord Phoenix starts. |
| `src/core` (`911drover.dll`) | Injected DLL. Hooks `sendto` / `WSASendTo` in `ws2_32.dll` and handles the first UDP voice handshake. |
| `src/launcher` | Manual injector used during development (not shipped). |

Local data lives in `%LOCALAPPDATA%\911Drover` (config, logs, runtime files) and the startup entry
`HKCU\...\Run\911Drover` points to `911Drover.exe --agent`.

## Build from source

Requirements:

- Visual Studio 2022 Build Tools with the x64 C++ toolset
- .NET SDK 10

```powershell
# native DLL + manual launcher
.\build.ps1 -Version 1.0.0

# control panel (self-contained, single file)
dotnet publish src/mini -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true -p:Version=1.0.0 -p:FileVersion=1.0.0.0 -o out/app
```

Release archives also need the packet file:

```
out/app/911Drover.exe          -> 911Drover.exe
out/app/*_cor3.dll             -> same folder
bin/911drover.dll              -> bin/
resources/911drover-packet.bin -> bin/
```

## Project layout

```
.github/workflows/   build + signed release pipelines
docs/                images and SignPath notes
resources/           handshake packet data
signing/             SignPath artifact configuration
src/core/            injected DLL
src/launcher/        manual injector (development)
src/mini/            WPF control panel and background injector
build.ps1            native build script
```

## Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

- Committers and reviewers: [@SAIFontop](https://github.com/SAIFontop)
- Approvers: [@SAIFontop](https://github.com/SAIFontop)
- Privacy policy: [PRIVACY.md](PRIVACY.md)

All release binaries are built by GitHub Actions from this repository and signed through the
SignPath Foundation open-source program. See [CODE_SIGNING.md](CODE_SIGNING.md) for details.

## Privacy

See [PRIVACY.md](PRIVACY.md). Short version: local-only, no telemetry, no network access of its own.

## Security

See [SECURITY.md](SECURITY.md).

## License

[MIT](LICENSE) © 2026 911 Drover contributors

## Acknowledgements

- Voice handshake packet sequence based on the original Drover tool.
- Icons and banner by the 911 Drover team.
