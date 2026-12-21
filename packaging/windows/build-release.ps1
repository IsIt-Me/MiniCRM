param(
    [Parameter(Mandatory)] [string] $MakeNsis,
    [Parameter(Mandatory)] [string] $QtRoot,
    [Parameter(Mandatory)] [string] $PostgreSqlBin
)
$ErrorActionPreference = 'Stop'
if (!$env:VCToolsRedistDir) { throw 'Run this script from an x64 Visual Studio Developer PowerShell.' }
$MakeNsis = (Resolve-Path -LiteralPath $MakeNsis).Path
$QtRoot = (Resolve-Path -LiteralPath $QtRoot).Path
$PostgreSqlBin = (Resolve-Path -LiteralPath $PostgreSqlBin).Path
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$output = Join-Path $root 'build/installers'
$work = (New-Item -ItemType Directory -Force -Path (Join-Path $output ('win-release-' + [Guid]::NewGuid().ToString('N')))).FullName
$stage = Join-Path $work 'source'
$build = Join-Path $work 'obj'
$payload = Join-Path $work 'payload'
$files = @(git -C $root ls-files -c -o --exclude-standard -- CMakeLists.txt src assets docs/user-guide.md models scripts/deploy-windows.ps1 | Sort-Object -Unique)
if ($LASTEXITCODE -ne 0 -or !$files) { throw 'Could not enumerate the application sources.' }
foreach ($path in $files) {
    if ($path -match '(^|/)localpostgresconfig\.h$') { continue }
    $origin = Join-Path $root $path
    $dest = Join-Path $stage $path
    if (!(Test-Path -LiteralPath $origin -PathType Leaf)) { continue }
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $dest) | Out-Null
    Copy-Item -LiteralPath $origin -Destination $dest
}
$env:PATH = "$(Join-Path $QtRoot 'bin');$env:PATH"
& cmake -S $stage -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF "-DCMAKE_PREFIX_PATH=$QtRoot"
if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed.' }
& cmake --build $build --parallel 4
if ($LASTEXITCODE -ne 0) { throw 'CMake build failed.' }
& (Join-Path $stage 'scripts/deploy-windows.ps1') -Executable (Join-Path $build 'MiniCRM.exe') -Destination $payload -PostgreSqlBin $PostgreSqlBin
$crt = Get-ChildItem -LiteralPath (Join-Path $env:VCToolsRedistDir x64) -Directory -Filter 'Microsoft.VC*.CRT' | Select-Object -First 1
if (!$crt) { throw 'The redistributable x64 MSVC CRT is not installed with Visual Studio.' }
Get-ChildItem -LiteralPath $crt.FullName -Filter '*.dll' -File | Copy-Item -Destination $payload
& (Join-Path $PSScriptRoot 'copy-notices.ps1') -Payload $payload -QtRoot $QtRoot -PostgreSqlBin $PostgreSqlBin
& (Join-Path $PSScriptRoot 'build-installer.ps1') -Payload $payload -MakeNsis $MakeNsis -OutputDir $output