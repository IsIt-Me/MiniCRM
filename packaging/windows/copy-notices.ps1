param(
    [Parameter(Mandatory)] [string] $Payload,
    [Parameter(Mandatory)] [string] $QtRoot,
    [Parameter(Mandatory)] [string] $PostgreSqlBin
)
$ErrorActionPreference = 'Stop'
$folder = Join-Path $Payload 'licenses'
New-Item -ItemType Directory -Force -Path $folder | Out-Null
$pg = Split-Path -Parent $PostgreSqlBin
foreach ($notice in @(
    @('server_license.txt', 'postgresql-license.txt'),
    @('commandlinetools_3rd_party_licenses.txt', 'postgresql-client-notices.txt')
)) {
    $source = Join-Path $pg $notice[0]
    if (Test-Path -LiteralPath $source -PathType Leaf) {
        Copy-Item -LiteralPath $source -Destination (Join-Path $folder $notice[1]) -Force
    }
}
foreach ($component in @('qtbase', 'qtsvg', 'qttranslations')) {
    Get-ChildItem -LiteralPath (Join-Path $QtRoot 'sbom') -Filter "$component-*.spdx" -File -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match '^qt(?:base|svg|translations)-[0-9.]+\.spdx$' } |
        Copy-Item -Destination $folder -Force
}