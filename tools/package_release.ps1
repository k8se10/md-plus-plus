# Packs and signs a release from a finished build: mdpp-vN-win64.zip and its
# .sig. The updater refuses a release without both.
param([string]$Build = (Join-Path $PSScriptRoot "..\build\Release"), [string]$Out = (Join-Path $PSScriptRoot "..\out"),
      [string]$KeyFile = "$env:USERPROFILE\.mdpp-signing\mdpp_release.pfx", [securestring]$Password)
$ErrorActionPreference = "Stop"
$root = Join-Path $PSScriptRoot ".."
if (-not (Test-Path $KeyFile)) { throw "No signing key at $KeyFile. Run tools\make_signing_key.ps1 once." }
if (-not $Password) { $Password = Read-Host "Password of the signing key" -AsSecureString }

$app = Join-Path $Build "mdpp.exe"
$version = [System.Diagnostics.FileVersionInfo]::GetVersionInfo((Resolve-Path $app)).FileMajorPart
$tag = "v$version"
$stage = Join-Path ([System.IO.Path]::GetTempPath()) ("mdpp-" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Force (Join-Path $stage "licenses") | Out-Null
try {
    foreach ($name in "mdpp.exe", "mdpp-mcp.exe", "mdp2md.exe", "WebView2Loader.dll") { Copy-Item (Join-Path $Build $name) $stage }
    foreach ($name in "LICENSE", "LICENSE-MIT") { Copy-Item (Join-Path $root $name) (Join-Path $stage "$name.txt") }
    $licenses = @{ "cmark-gfm" = "COPYING"; "scintilla" = "License.txt"; "lexilla" = "License.txt"; "webview2" = "LICENSE.txt" }
    foreach ($part in $licenses.Keys) { Copy-Item (Join-Path $root "vendor\$part\$($licenses[$part])") (Join-Path $stage "licenses\$part.txt") }

    New-Item -ItemType Directory -Force $Out | Out-Null
    $zip = Join-Path (Resolve-Path $Out) "mdpp-$tag-win64.zip"
    Remove-Item $zip, "$zip.sig" -ErrorAction SilentlyContinue
    Compress-Archive -Path (Join-Path $stage "*") -DestinationPath $zip

    $certificate = [System.Security.Cryptography.X509Certificates.X509Certificate2]::new([string](Resolve-Path $KeyFile), $Password)
    $key = [System.Security.Cryptography.X509Certificates.ECDsaCertificateExtensions]::GetECDsaPrivateKey($certificate)
    $signature = $key.SignData([System.IO.File]::ReadAllBytes($zip), [System.Security.Cryptography.HashAlgorithmName]::SHA256)
    [System.IO.File]::WriteAllBytes("$zip.sig", $signature)
    Write-Host "Make a GitHub release with the tag $tag and attach both files:"
    Write-Host $zip
    Write-Host "$zip.sig"
} finally {
    Remove-Item -Recurse -Force $stage
}
