param(
    [Parameter(Mandatory)] [string] $Payload,
    [Parameter(Mandatory)] [string] $MakeNsis,
    [string] $OutputDir = (Join-Path $PSScriptRoot '../../build/installers'),
    [switch] $Smoke
)
$ErrorActionPreference = 'Stop'
$Payload = (Resolve-Path -LiteralPath $Payload).Path
$MakeNsis = (Resolve-Path -LiteralPath $MakeNsis).Path
$out = (New-Item -ItemType Directory -Force -Path $OutputDir).FullName
$stage = (New-Item -ItemType Directory -Path (Join-Path $out ('nsis-' + [Guid]::NewGuid().ToString('N')))).FullName
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'MiniCRM.nsi') -Destination $stage
Copy-Item -LiteralPath (Join-Path $PSScriptRoot '../../assets/MiniCRM.ico') -Destination $stage
foreach ($required in @('MiniCRM.exe','Qt6Core.dll','platforms\qwindows.dll','sqldrivers\qsqlpsql.dll','libpq.dll')) {
    if (!(Test-Path -LiteralPath (Join-Path $Payload $required) -PathType Leaf)) { throw "Missing $required" }
}
$install = @()
$remove = @()
$dirs = @()
foreach ($item in (Get-ChildItem -LiteralPath $Payload -Recurse -File | Sort-Object FullName)) {
    $relative = $item.FullName.Substring($Payload.Length + 1)
    $isNotice = $relative -match '^licenses\\(?:postgresql-license\.txt|postgresql-client-notices\.txt|qt(?:base|svg|translations)-[0-9.]+\.spdx)$'
    if ($relative -ne 'MiniCRM.exe' -and ($item.Extension -notin @('.dll','.qm','.manifest')) -and !$isNotice) { continue }
    if ($relative -notmatch '^[A-Za-z0-9._\\-]+$') { throw "Unexpected payload name: $relative" }
    if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Unexpected reparse point: $relative" }
    $dir = Split-Path -Parent $relative
    $dest = if ($dir) { '$INSTDIR\' + $dir } else { '$INSTDIR' }
    $copy = Join-Path (Join-Path $stage 'payload') $relative
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $copy) | Out-Null
    Copy-Item -LiteralPath $item.FullName -Destination $copy
    $install += '  SetOutPath "' + $dest + '"'
    $install += '  File "payload\' + $relative + '"'
    $remove += '  Delete "$INSTDIR\' + $relative + '"'
    if ($dir) { $dirs += $dir }
}
$remove += $dirs | Sort-Object -Unique -Descending | ForEach-Object { '  RMDir "$INSTDIR\' + $_ + '"' }
Set-Content -LiteralPath (Join-Path $stage 'payload-install.nsh') -Encoding ascii -Value $install
Set-Content -LiteralPath (Join-Path $stage 'payload-uninstall.nsh') -Encoding ascii -Value $remove
Push-Location $stage
try {
    $options = if ($Smoke) { @('/DSMOKE') } else { @() }
    if ($Smoke) { & $MakeNsis /V2 /DSMOKE=1 MiniCRM.nsi } else { & $MakeNsis /V2 MiniCRM.nsi }
    if ($LASTEXITCODE -ne 0) { throw 'NSIS compilation failed.' }
    $name = if ($Smoke) {'MiniCRM-Setup-smoke.exe'} else {'MiniCRM-Setup-x64.exe'}
    Copy-Item -LiteralPath 'MiniCRM-Setup-x64.exe' -Destination (Join-Path $out $name) -Force
    Get-Item -LiteralPath (Join-Path $out $name)
} finally { Pop-Location }