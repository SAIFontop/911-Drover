# Contributing

Thanks for taking the time to help.

- Open an issue before starting large changes.
- Keep pull requests focused and describe what was tested (Windows version, Discord Phoenix version).
- All changes are reviewed by a team member before merge.
- Do not add telemetry, background network activity, or anything that modifies system files.
- By contributing, you agree that your contributions are licensed under the MIT License.

## Development

```powershell
.\build.ps1
dotnet publish src/mini -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true -o out/app
```

Run the control panel debug build from `src/mini`, click **Activate**, then open Discord Phoenix to
test voice. Logs are written to `%LOCALAPPDATA%\911Drover`.
