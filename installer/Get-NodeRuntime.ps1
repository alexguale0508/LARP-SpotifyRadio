# SPDX-License-Identifier: GPL-3.0-or-later
# Private build dependency. No global Node installation or PATH changes.
function Resolve-VerifiedNodeRuntime {
    param(
        [Parameter(Mandatory=$true)][string]$InstallerRoot,
        [string]$RequestedNode
    )
    $record = (Get-Content -LiteralPath (Join-Path $InstallerRoot 'third-party/Node-runtime.txt') -Raw).Trim() -split '\s+'
    if ($record.Count -ne 2 -or $record[0] -notmatch '^v\d+\.\d+\.\d+$' -or $record[1] -notmatch '^[a-fA-F0-9]{64}$') {
        throw 'Invalid pinned Node.js runtime identity.'
    }
    $version = $record[0]
    $expected = $record[1]
    function Assert-VerifiedNode([string]$File) {
        if (!(Test-Path -LiteralPath $File -PathType Leaf)) {
            throw "Node.js runtime not found: $File"
        }
        if ((Get-FileHash -LiteralPath $File -Algorithm SHA256).Hash -ne $expected) {
            throw "Node.js runtime SHA-256 mismatch: $File"
        }
        $signature = Get-AuthenticodeSignature -FilePath $File
        if ($signature.Status -ne 'Valid' -or $null -eq $signature.SignerCertificate -or
            $signature.SignerCertificate.Subject -notmatch '(^|,\s*)CN=OpenJS Foundation(,|$)') {
            throw "Node.js runtime must have a valid OpenJS Foundation signature: $File"
        }
    }

    if (![string]::IsNullOrWhiteSpace($RequestedNode)) {
        $explicit = (Resolve-Path -LiteralPath $RequestedNode -ErrorAction Stop).Path
        Assert-VerifiedNode $explicit
        Write-Host "Using verified Node.js $version (explicit path)."
        return $explicit
    }

    $runtimeDir = Join-Path $InstallerRoot 'third-party/runtime'
    $cache = Join-Path $runtimeDir 'node.exe'
    $null = New-Item -ItemType Directory -Path $runtimeDir -Force
    if (Test-Path -LiteralPath $cache -PathType Leaf) {
        try {
            Assert-VerifiedNode $cache
            Write-Host "Using bundled/cached Node.js $version."
            return $cache
        } catch {
            Write-Warning 'Cached Node.js runtime did not pass verification; a verified replacement is required.'
        }
    }

    # Reuse an existing download, but never run a mismatched or unsigned binary.
    $candidates = @((Join-Path $InstallerRoot 'third-party/node.exe'))
    if ($env:USERPROFILE) { $candidates += Join-Path $env:USERPROFILE 'Downloads/node.exe' }
    $installed = Get-Command node.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($installed) { $candidates += $installed.Source }
    $source = $null
    foreach ($candidate in ($candidates | Select-Object -Unique)) {
        if (!(Test-Path -LiteralPath $candidate -PathType Leaf)) { continue }
        try {
            Assert-VerifiedNode $candidate
            $source = $candidate
            break
        } catch {
            Write-Host "Skipping nonmatching Node.js runtime: $candidate"
        }
    }

    $temporary = Join-Path $runtimeDir ('node-' + [Guid]::NewGuid().ToString('N') + '.tmp.exe')
    try {
        if ($source) {
            Write-Host "Caching verified Node.js $version from your existing download."
            Copy-Item -LiteralPath $source -Destination $temporary
        } else {
            $url = "https://nodejs.org/dist/$version/win-x64/node.exe"
            Write-Host "Downloading official Node.js $version (Windows x64)..."
            $oldProtocol = [Net.ServicePointManager]::SecurityProtocol
            $oldProgress = $ProgressPreference
            try {
                [Net.ServicePointManager]::SecurityProtocol = $oldProtocol -bor [Net.SecurityProtocolType]::Tls12
                $ProgressPreference = 'SilentlyContinue'
                Invoke-WebRequest -Uri $url -UseBasicParsing -OutFile $temporary -TimeoutSec 300 -ErrorAction Stop
            } finally {
                [Net.ServicePointManager]::SecurityProtocol = $oldProtocol
                $ProgressPreference = $oldProgress
            }
        }
        Assert-VerifiedNode $temporary
        Move-Item -LiteralPath $temporary -Destination $cache -Force
        Assert-VerifiedNode $cache
        Write-Host "Node.js $version verified and cached."
        return $cache
    } catch {
        throw ("Unable to prepare the pinned Node.js runtime. No unverified binary will be used. " +
            "Connect to the Internet and retry, or place the official $version Windows x64 node.exe in '$runtimeDir'. " +
            $_.Exception.Message)
    } finally {
        if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Force }
    }
}
