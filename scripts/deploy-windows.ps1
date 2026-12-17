param(
    [Parameter(Mandatory)]
    [string] $Executable,

    [string] $Destination = (Join-Path $PSScriptRoot '../dist/windows'),

    [string] $PostgreSqlBin = $env:POSTGRESQL_BIN
)

$ErrorActionPreference = 'Stop'
$source = Get-Item -LiteralPath $Executable
if ($source.PSIsContainer -or $source.Extension -ne '.exe') {
    throw 'Укажите путь к собранному EXE.'
}
if (!$PostgreSqlBin) {
    $PostgreSqlBin = Split-Path -Parent (Get-Command psql.exe -ErrorAction Stop).Source
}
$clientLibraries = @('libpq.dll', 'libssl-3-x64.dll', 'libcrypto-3-x64.dll',
    'libintl-9.dll', 'libiconv-2.dll', 'libwinpthread-1.dll')
foreach ($library in $clientLibraries) {
    if (!(Test-Path -LiteralPath (Join-Path $PostgreSqlBin $library) -PathType Leaf)) {
        throw "Библиотека PostgreSQL не найдена: $library"
    }
}
$deploy = Get-Command windeployqt.exe -ErrorAction Stop
$directory = New-Item -ItemType Directory -Force -Path $Destination
$target = Join-Path $directory.FullName $source.Name
if ($source.FullName -ne $target) {
    Copy-Item -LiteralPath $source.FullName -Destination $target -Force
}
& $deploy.Source --release --compiler-runtime --include-plugins qsqlpsql `
    --exclude-plugins qsqlite,qsqlibase,qsqlmimer,qsqloci,qsqlodbc --dir $directory.FullName $target
if ($LASTEXITCODE -ne 0) {
    throw "windeployqt завершился с кодом $LASTEXITCODE."
}
foreach ($library in $clientLibraries) {
    Copy-Item -LiteralPath (Join-Path $PostgreSqlBin $library) -Destination $directory.FullName -Force
}
if (!(Test-Path -LiteralPath (Join-Path $directory.FullName 'sqldrivers/qsqlpsql.dll'))) {
    throw 'Плагин Qt QPSQL не попал в дистрибутив.'
}
Write-Output $target
