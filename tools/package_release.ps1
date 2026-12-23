# Names and signs the installer from a finished build: mdpp-vN-setup.exe and its
# .sig. The updater refuses a release without both.
param([string]$Build = (Join-Path $PSScriptRoot "..\build\Release"), [string]$Out = (Join-Path $PSScriptRoot "..\out"),
      [string]$KeyFile = "$env:USERPROFILE\.mdpp-signing\mdpp_release.pfx", [securestring]$Password)
$ErrorActionPreference = "Stop"
$root = Join-Path $PSScriptRoot ".."
if (-not (Test-Path $KeyFile)) { throw "No signing key at $KeyFile. Run tools\make_signing_key.ps1 once." }
if (-not $Password) { $Password = Read-Host "Password of the signing key" -AsSecureString }

$setup = Join-Path $Build "mdpp-setup.exe"
$version = [System.Diagnostics.FileVersionInfo]::GetVersionInfo((Resolve-Path $setup)).FileMajorPart
$tag = "v$version"
New-Item -ItemType Directory -Force $Out | Out-Null
$file = Join-Path (Resolve-Path $Out) "mdpp-$tag-setup.exe"
Remove-Item "$file.sig" -ErrorAction SilentlyContinue
Copy-Item -Force $setup $file

$certificate = [System.Security.Cryptography.X509Certificates.X509Certificate2]::new([string](Resolve-Path $KeyFile), $Password)
$key = [System.Security.Cryptography.X509Certificates.ECDsaCertificateExtensions]::GetECDsaPrivateKey($certificate)
$signature = $key.SignData([System.IO.File]::ReadAllBytes($file), [System.Security.Cryptography.HashAlgorithmName]::SHA256)
[System.IO.File]::WriteAllBytes("$file.sig", $signature)
Write-Host "Make a GitHub release with the tag $tag and attach both files:"
Write-Host $file
Write-Host "$file.sig"
