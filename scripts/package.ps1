#Requires -Version 5.1
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$root = Split-Path -Parent $PSScriptRoot
$version = '1.0.0'
$helper = 'bin/YasbDesktopGlass.exe'
$exe = Get-Item -LiteralPath (Join-Path $root $helper)
if ($exe.VersionInfo.ProductName -ne 'LucentYASB' -or $exe.VersionInfo.FileVersion -ne $version) {
    throw "Run build.ps1 to build LucentYASB $version before packaging."
}

# Only ship the runtime, the two themes and their documentation.
$files = @(
    $helper
    'Install-RU.cmd', 'Install-EN.cmd', 'Restore.cmd'
    'Install.ps1', 'Restore.ps1', 'Setup.Common.ps1'
    'README.md', 'README.en.md', 'CHANGELOG.md'
    'docs/windhawk/README.md', 'docs/windhawk/README.en.md', 'docs/windhawk/LiquidGlass2.json'
    "docs/releases/$version.md"
    'logo/LucentYASB.png', 'logo/icons/256.png', 'logo/icons/512.png'
    foreach ($language in 'ru', 'en') {
        "themes/$language/config.yaml"
        "themes/$language/styles.css"
        foreach ($view in 'hero', 'day', 'processor') {
            "docs/images/pearl/$language-$view.png"
        }
    }
)
foreach ($name in $files) {
    $item = Get-Item -LiteralPath (Join-Path $root $name)
    if ($item.PSIsContainer -or !$item.Length -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Expected a non-empty regular file at $name."
    }
}

$dist = New-Item -ItemType Directory -Path (Join-Path $root 'dist') -Force
$filename = "LucentYASB-$version-windows-x64.zip"
$zip = Join-Path $dist.FullName $filename
$temp = Join-Path $dist.FullName ([IO.Path]::GetRandomFileName())
try {
    $archive = [IO.Compression.ZipFile]::Open($temp, [IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($name in $files) {
            $entry = $archive.CreateEntry($name, [IO.Compression.CompressionLevel]::Optimal)
            # Keep local file times out of the release and make repeated builds stable.
            $entry.LastWriteTime = [DateTimeOffset]::new(1980, 1, 1, 0, 0, 0, [TimeSpan]::Zero)
            $source = [IO.File]::OpenRead((Join-Path $root $name))
            try {
                $target = $entry.Open()
                try { $source.CopyTo($target) } finally { $target.Dispose() }
            } finally { $source.Dispose() }
        }
    } finally { $archive.Dispose() }
    $hash = (Get-FileHash -LiteralPath $temp -Algorithm SHA256).Hash.ToLowerInvariant()
    Move-Item -LiteralPath $temp -Destination $zip -Force
    Set-Content -LiteralPath "$zip.sha256" -Value "$hash  $filename" -Encoding Ascii
    Get-Item -LiteralPath $zip, "$zip.sha256"
} finally {
    if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp }
}
