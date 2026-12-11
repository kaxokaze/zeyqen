# Generates controlled TLS test certificates into tests/data/tls.
# Test-only material: never use these keys or certificates outside the test suite.
#
#   .\tools\scripts\gen-test-certs.ps1
#
# Requires OpenSSL 3 (Git for Windows ships one at
# C:\Program Files\Git\usr\bin\openssl.exe).

param(
    [string]$OpenSSL = 'C:\Program Files\Git\usr\bin\openssl.exe',
    [string]$OutDir = (Join-Path $PSScriptRoot '..\..\tests\data\tls')
)

$ErrorActionPreference = 'Stop'
if (-not (Test-Path $OpenSSL)) { throw "openssl not found at $OpenSSL" }
New-Item -ItemType Directory -Force $OutDir | Out-Null

function Stamp([DateTime]$date) { $date.ToUniversalTime().ToString('yyyyMMddHHmmss') + 'Z' }

function Run([string[]]$arguments) {
    & $OpenSSL @arguments
    if ($LASTEXITCODE -ne 0) { throw "openssl failed: $($arguments -join ' ')" }
}

$now = [DateTime]::UtcNow

# CA
Run @('genpkey', '-algorithm', 'RSA', '-pkeyopt', 'rsa_keygen_bits:2048', '-out', "$OutDir\ca.key")
Run @('req', '-x509', '-new', '-key', "$OutDir\ca.key", '-sha256', '-days', '3650',
    '-subj', '/CN=ZEYQEN Test CA/O=ZEYQEN', '-out', "$OutDir\ca.pem")

# Valid server certificate for localhost / 127.0.0.1
Run @('genpkey', '-algorithm', 'RSA', '-pkeyopt', 'rsa_keygen_bits:2048', '-out', "$OutDir\server.key")
Run @('req', '-new', '-key', "$OutDir\server.key", '-subj', '/CN=localhost/O=ZEYQEN',
    '-addext', 'subjectAltName=DNS:localhost,IP:127.0.0.1',
    '-out', "$OutDir\server.csr")
Run @('x509', '-req', '-sha256', '-in', "$OutDir\server.csr", '-CA', "$OutDir\ca.pem",
    '-CAkey', "$OutDir\ca.key", '-CAcreateserial', '-copy_extensions', 'copy',
    '-not_before', (Stamp $now.AddDays(-1)), '-not_after', (Stamp $now.AddYears(2)),
    '-out', "$OutDir\server.pem")

# Expired certificate
Run @('genpkey', '-algorithm', 'RSA', '-pkeyopt', 'rsa_keygen_bits:2048', '-out', "$OutDir\expired.key")
Run @('req', '-new', '-key', "$OutDir\expired.key", '-subj', '/CN=expired.test/O=ZEYQEN',
    '-addext', 'subjectAltName=DNS:expired.test',
    '-out', "$OutDir\expired.csr")
Run @('x509', '-req', '-sha256', '-in', "$OutDir\expired.csr", '-CA', "$OutDir\ca.pem",
    '-CAkey', "$OutDir\ca.key", '-CAcreateserial', '-copy_extensions', 'copy',
    '-not_before', '20200101000000Z', '-not_after', '20210101000000Z',
    '-out', "$OutDir\expired.pem")

# Untrusted self-signed certificate
Run @('req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-keyout', "$OutDir\untrusted.key",
    '-sha256', '-days', '730', '-subj', '/CN=untrusted.test/O=ZEYQEN',
    '-addext', 'subjectAltName=DNS:untrusted.test',
    '-out', "$OutDir\untrusted.pem")

# DER copy of the CA for CryptoAPI stores in tests.
Run @('x509', '-in', "$OutDir\ca.pem", '-outform', 'der', '-out', "$OutDir\ca.der")

Remove-Item "$OutDir\*.csr", "$OutDir\*.srl" -Force -ErrorAction SilentlyContinue
Write-Host "test certificates written to $OutDir"
