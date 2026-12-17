$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$srcDir = Join-Path $root "src"
$distDir = Join-Path $root "dist"
$objDir = Join-Path $distDir "_obj"
$launchersDir = Join-Path $root "launchers"
$version = "2.1.0"

if (-not (Test-Path $distDir)) { New-Item -ItemType Directory -Path $distDir -Force | Out-Null }
if (Test-Path $objDir) { Remove-Item -Path $objDir -Recurse -Force }
New-Item -ItemType Directory -Path $objDir -Force | Out-Null

# Locate MSVC vcvars64.bat via vswhere.exe
$vcvars = $null
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (Test-Path $vswhere) {
    $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
    if ($vsPath) {
        $cand = Join-Path $vsPath "VC\Auxiliary\Build\vcvars64.bat"
        if (Test-Path $cand) { $vcvars = $cand }
    }
}
if (-not $vcvars) {
    foreach ($ed in @("Community", "Professional", "Enterprise", "BuildTools")) {
        $cand = "C:\Program Files\Microsoft Visual Studio\2022\$ed\VC\Auxiliary\Build\vcvars64.bat"
        if (Test-Path $cand) { $vcvars = $cand; break }
    }
}
if (-not $vcvars) {
    throw "Visual Studio C++ x64 build tools (vcvars64.bat) not found."
}

$exe = Join-Path $distDir "LumaMode.exe"
$scr = Join-Path $distDir "LumaMode.scr"
$relExe = Join-Path $distDir ("LumaMode-v{0}-win-x64.exe" -f $version)
$relScr = Join-Path $distDir ("LumaMode-v{0}-win-x64.scr" -f $version)
$zipPath = Join-Path $distDir ("LumaMode-v{0}-win-x64-portable.zip" -f $version)
$sumsPath = Join-Path $distDir "SHA256SUMS.txt"

$resFile = Join-Path $objDir "LumaMode.res"
$rcFile = Join-Path $srcDir "LumaMode.rc"
$manifest = Join-Path $root "app.manifest"

$cmd = "`"$vcvars`" >nul && " +
       "rc.exe /nologo /fo `"$resFile`" `"$rcFile`" && " +
       "cl.exe /nologo /utf-8 /std:c++17 /O1 /Os /GL /Gy /GF /GR- /EHsc /MT /W3 /DUNICODE /D_UNICODE " +
       "/Fo:`"$objDir\\`" " +
       "`"$srcDir\DisplayEngine.cpp`" `"$srcDir\UiWindows.cpp`" `"$srcDir\TrayAndMain.cpp`" `"$resFile`" " +
       "/link /NOLOGO /LTCG /OPT:REF /OPT:ICF /SUBSYSTEM:WINDOWS " +
       "/MANIFEST:EMBED /MANIFESTINPUT:`"$manifest`" /OUT:`"$exe`" " +
       "kernel32.lib user32.lib gdi32.lib shell32.lib advapi32.lib dxva2.lib ole32.lib psapi.lib"

cmd.exe /c $cmd
if ($LASTEXITCODE -ne 0) {
    throw "MSVC build failed with exit code $LASTEXITCODE"
}

Remove-Item -Path $objDir -Recurse -Force -ErrorAction SilentlyContinue

Copy-Item -Path $exe -Destination $scr -Force
Copy-Item -Path $exe -Destination $relExe -Force
Copy-Item -Path $scr -Destination $relScr -Force

# Build portable ZIP bundle
$stageDir = Join-Path $distDir "_portable_stage"
if (Test-Path $stageDir) { Remove-Item -Path $stageDir -Recurse -Force }
New-Item -ItemType Directory -Path $stageDir -Force | Out-Null

Copy-Item -Path $exe -Destination (Join-Path $stageDir "LumaMode.exe") -Force
Copy-Item -Path $scr -Destination (Join-Path $stageDir "LumaMode.scr") -Force

if (Test-Path $launchersDir) {
    $stageLaunchers = Join-Path $stageDir "launchers"
    New-Item -ItemType Directory -Path $stageLaunchers -Force | Out-Null
    Copy-Item -Path (Join-Path $launchersDir "*.cmd") -Destination $stageLaunchers -Force
}

foreach ($doc in @("README.md", "LICENSE", "DISCLAIMER.md", "CHANGELOG.md")) {
    $docPath = Join-Path $root $doc
    if (Test-Path $docPath) {
        Copy-Item -Path $docPath -Destination (Join-Path $stageDir $doc) -Force
    }
}

if (Test-Path $zipPath) { Remove-Item -Path $zipPath -Force }
Compress-Archive -Path (Join-Path $stageDir "*") -DestinationPath $zipPath -CompressionLevel Optimal
Remove-Item -Path $stageDir -Recurse -Force

# Write SHA256SUMS.txt
$hashLines = @()
foreach ($artifact in @($relExe, $relScr, $zipPath)) {
    $h = (Get-FileHash -Path $artifact -Algorithm SHA256).Hash.ToLowerInvariant()
    $name = Split-Path -Leaf $artifact
    $hashLines += ("{0}  {1}" -f $h, $name)
}
Set-Content -Path $sumsPath -Value $hashLines -Encoding ASCII

foreach ($p in @($exe, $scr, $relExe, $relScr, $zipPath, $sumsPath)) {
    $item = Get-Item $p
    $hash = (Get-FileHash -Path $p -Algorithm SHA256).Hash
    Write-Output ("BUILT: {0} ({1} bytes) SHA256={2}" -f $item.Name, $item.Length, $hash)
}
