# Security

## Reporting a vulnerability

Please report security issues privately through GitHub's
[private vulnerability reporting](https://github.com/SAIFontop/911-Drover/security/advisories/new)
(Security tab → Report a vulnerability). Include reproduction steps and the affected version.

## Scope

- 911 Drover is user-mode only. It does not install drivers or modify system files.
- The injected DLL only targets Discord Phoenix processes and only handles the first UDP voice
  handshake.
- The installer does not request administrator rights.
- Releases are built from source by GitHub Actions and code-signed through SignPath Foundation.

## Supported versions

Only the latest release is supported.
