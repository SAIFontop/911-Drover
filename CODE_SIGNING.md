# Code signing policy

**Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).**

## What is signed

Every Windows executable that ships in a release:

| File | Description |
|---|---|
| `911Drover.exe` | Control panel and background injector |
| `bin/911drover.dll` | Injected voice DLL |

The Microsoft runtime DLLs included in the archive are already signed by Microsoft and are not re-signed.

## Team roles

- **Committers and reviewers:** [@SAIFontop](https://github.com/SAIFontop)
- **Approvers:** [@SAIFontop](https://github.com/SAIFontop)

Changes are made through reviewed commits or pull requests. Every signing request is approved manually
by a team member before SignPath signs the build.

## Build and signing process

1. A release tag (`v*`) triggers `.github/workflows/release.yml`.
2. GitHub Actions builds the native DLL and control panel from this repository.
3. The unsigned files are uploaded as a workflow artifact.
4. The artifact is submitted to SignPath for Authenticode signing, using
   `signing/artifact-configuration.xml`.
5. After manual approval in SignPath, the signed files are packaged and attached to the GitHub release.

Metadata restrictions in the artifact configuration enforce the same product name (`911 Drover`) and
product version on every signed binary.

## Privacy policy

See [PRIVACY.md](PRIVACY.md).

This program will not transfer any information to other networked systems unless specifically requested
by the user or the person installing or operating it.

## Verification

After downloading a release, verify the signature in PowerShell:

```powershell
Get-AuthenticodeSignature .\911Drover.exe | Format-List Status, SignerCertificate
```

A valid release shows `Status : Valid` and a certificate issued to **SignPath Foundation**.
