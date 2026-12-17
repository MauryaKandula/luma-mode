$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$srcDir = Join-Path $root "src"
$distDir = Join-Path $root "dist"
$assetsDir = Join-Path $root "assets"
$launchersDir = Join-Path $root "launchers"
$manifest = Join-Path $root "app.manifest"
$icon = Join-Path $assetsDir "LumaMode.ico"
$version = "2.0.0"

if (-not (Test-Path $distDir)) {
    New-Item -ItemType Directory -Path $distDir -Force | Out-Null
}

# Resolve C# compiler (built-in .NET Framework 4.x)
$csc = "C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if (-not (Test-Path $csc)) {
    $csc = "C:\Windows\Microsoft.NET\Framework\v4.0.30319\csc.exe"
}
if (-not (Test-Path $csc)) {
    throw "C# compiler (csc.exe v4.0.30319) not found."
}

$sources = Get-ChildItem -Path $srcDir -Filter "*.cs" | Sort-Object Name | ForEach-Object { $_.FullName }
if ($sources.Count -eq 0) {
    throw "No C# source files found under $srcDir"
}

$exe = Join-Path $distDir "LumaMode.exe"
$scr = Join-Path $distDir "LumaMode.scr"
$relExe = Join-Path $distDir ("LumaMode-v{0}-win-x64.exe" -f $version)
$relScr = Join-Path $distDir ("LumaMode-v{0}-win-x64.scr" -f $version)
$zipPath = Join-Path $distDir ("LumaMode-v{0}-win-x64-portable.zip" -f $version)
$sumsPath = Join-Path $distDir "SHA256SUMS.txt"

$cscArgs = @(
    "/nologo",
    "/target:winexe",
    "/optimize+",
    "/platform:anycpu",
    "/win32manifest:$manifest",
    "/win32icon:$icon",
    "/r:System.dll",
    "/r:System.Core.dll",
    "/r:System.Drawing.dll",
    "/r:System.Windows.Forms.dll",
    "/r:System.Runtime.Serialization.dll",
    "/r:System.Management.dll",
    "/out:$exe"
) + $sources

& $csc @cscArgs
if ($LASTEXITCODE -ne 0) {
    throw "csc.exe compilation failed with exit code $LASTEXITCODE"
}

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
