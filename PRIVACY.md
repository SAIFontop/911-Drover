# Privacy policy

911 Drover runs entirely on your device.

## What it does

- It does not include telemetry, analytics, or crash reporting.
- It does not open network connections of its own.
- It does not read, store, or transmit your Discord account, messages, or voice data.
- Network traffic seen by the injected DLL is the voice traffic your Discord client already sends.
  The DLL only rewrites the first UDP voice handshake described in the README.

## Changes made to your system

Activating 911 Drover makes these changes:

- Copies `911drover.dll` and `911drover-packet.bin` to `%LOCALAPPDATA%\911Drover\bin`.
- Writes `%LOCALAPPDATA%\911Drover\config.ini`.
- Adds the startup entry `911Drover` under
  `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`:
  `"<path to 911Drover.exe>" --agent`.
- Writes local log files in `%LOCALAPPDATA%\911Drover` and `%LOCALAPPDATA%\911Drover\logs`.

Clicking **Uninstall** removes the startup entry and deletes `%LOCALAPPDATA%\911Drover`.

## Third-party components

The self-contained distribution includes Microsoft .NET runtime files. Their handling of data is
described by Microsoft's own privacy statement; 911 Drover does not add any data collection on top.

This program will not transfer any information to other networked systems unless specifically
requested by the user or the person installing or operating it.
