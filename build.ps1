param(
    [string]$Version = '1.0.0'
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot

function Find-VsDevCmd {
    $candidates = @(
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\Professional\Common7\Tools\VsDevCmd.bat",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\Enterprise\Common7\Tools\VsDevCmd.bat",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Enterprise\Common7\Tools\VsDevCmd.bat",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Professional\Common7\Tools\VsDevCmd.bat"
    )
    foreach ($candidate in $candidates) {
        if (Test-Path $candidate) {
            return $candidate
        }
    }
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $path = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if ($path) {
            $devCmd = Join-Path $path 'Common7\Tools\VsDevCmd.bat'
            if (Test-Path $devCmd) {
                return $devCmd
            }
        }
    }
    throw 'VsDevCmd.bat not found'
}

$vsdev = Find-VsDevCmd
$bin = Join-Path $root 'bin'
New-Item -ItemType Directory -Force -Path $bin | Out-Null

function Get-VersionPart([string[]]$parts, [int]$index) {
    if ($index -lt $parts.Count -and $parts[$index] -match '^\d+$') {
        return [int]$parts[$index]
    }
    return 0
}

$core = Join-Path $root 'src\core'
$vparts = $Version.Split('.')
$header = @(
    "#define VER_MAJOR $(Get-VersionPart $vparts 0)",
    "#define VER_MINOR $(Get-VersionPart $vparts 1)",
    "#define VER_PATCH $(Get-VersionPart $vparts 2)",
    "#define VER_BUILD $(Get-VersionPart $vparts 3)",
    "#define VER_STRING `"$Version`""
)
Set-Content -Path (Join-Path $core 'version_gen.h') -Value ($header -join "`r`n") -Encoding ASCII

function Build-CL([string]$srcDir, [string]$outPath, [string]$sources, [string]$extraArgs) {
    cmd /c "`"$vsdev`" -arch=x64 -host_arch=x64 >nul && cd /d `"$srcDir`" && cl /nologo /O2 /MT /EHsc /std:c++17 $extraArgs $sources /Fe:`"$outPath`""
    if ($LASTEXITCODE -ne 0) { throw "build failed for $outPath" }
    Write-Host "built: $outPath"
}

cmd /c "`"$vsdev`" -arch=x64 -host_arch=x64 >nul && cd /d `"$core`" && rc /nologo /fo 911drover.res 911drover.rc"
if ($LASTEXITCODE -ne 0) { throw 'resource build failed' }

Build-CL $core (Join-Path $bin '911drover.dll') 'dllmain.cpp logging.cpp 911drover.res' '/LD /guard:cf'
Build-CL (Join-Path $root 'src\launcher') (Join-Path $bin '911-launch.exe') 'main.cpp' ''
Write-Host 'ALL BUILDS OK'
