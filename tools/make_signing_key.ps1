# Makes the key that signs releases, once, and writes its public half to
# src/update/signing_key.h. The private half goes to a password-protected file
# outside the repository. Back that file up: without it, installed copies can
# never be updated again. Whoever has it and its password can publish updates.
param([string]$KeyFile = "$env:USERPROFILE\.mdpp-signing\mdpp_release.pfx", [securestring]$Password, [string]$Header = (Join-Path $PSScriptRoot "..\src\update\signing_key.h"))
$ErrorActionPreference = "Stop"
if (Test-Path $KeyFile) { throw "$KeyFile exists already. Replacing it would cut off every installed copy from updates." }
if (-not $Password) {
    $Password = Read-Host "Choose a password for the key" -AsSecureString
    # A slip here would be found at the next release, when nothing can be done about it.
    $again = Read-Host "The same password again" -AsSecureString
    $plain = { param($secret) [System.Net.NetworkCredential]::new("", $secret).Password }
    if ((& $plain $Password) -cne (& $plain $again)) { throw "Those two were not the same. Nothing was made; run this again." }
}
if ($Password.Length -lt 12) { throw "Use at least 12 characters." }

$curve = [System.Security.Cryptography.ECCurve]::CreateFromFriendlyName("nistP256")
$key = [System.Security.Cryptography.ECDsa]::Create($curve)
$request = [System.Security.Cryptography.X509Certificates.CertificateRequest]::new("CN=MDPlusPlus releases", $key, [System.Security.Cryptography.HashAlgorithmName]::SHA256)
$certificate = $request.CreateSelfSigned([DateTimeOffset]::UtcNow.AddDays(-1), [DateTimeOffset]::UtcNow.AddYears(50))
New-Item -ItemType Directory -Force (Split-Path $KeyFile) | Out-Null
[System.IO.File]::WriteAllBytes($KeyFile, $certificate.Export([System.Security.Cryptography.X509Certificates.X509ContentType]::Pfx, $Password))

# BCRYPT_ECCPUBLIC_BLOB: "ECS1", the size of a number, then x and y.
$point = $key.ExportParameters($false).Q
$bytes = [byte[]](0x45, 0x43, 0x53, 0x31, 32, 0, 0, 0) + $point.X + $point.Y
$text = ($bytes | ForEach-Object { "\x{0:X2}" -f $_ }) -join ""
$source = [System.IO.File]::ReadAllText((Resolve-Path $Header))
$filled = [regex]::Replace($source, 'kSigningKey\{[^}]*\}', { 'kSigningKey{"' + $text + '", 72}' })
[System.IO.File]::WriteAllText((Resolve-Path $Header), $filled)
Write-Host "Private key: $KeyFile (back it up)"
Write-Host "Public key:  $Header (commit it)"
