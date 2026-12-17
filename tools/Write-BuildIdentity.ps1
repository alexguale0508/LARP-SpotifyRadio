# Generate one build ID for all compiled radio components, including both loaders.
# The semantic version comes from Brand.cs, not from a separate editable setting.
param([Parameter(Mandatory=$true)][string]$OutputDirectory)
$ErrorActionPreference = 'Stop'
$brand = Get-Content -LiteralPath (Join-Path $PSScriptRoot '../src/common/Brand.cs') -Raw
$matchesVersion = [regex]::Matches($brand, 'internal\s+const\s+string\s+Version\s*=\s*"([0-9]+\.[0-9]+\.[0-9]+(?:-[0-9A-Za-z.-]+)?(?:\+[0-9A-Za-z.-]+)?)"\s*;')
if ($matchesVersion.Count -ne 1) { throw 'Expected one valid Brand.Version constant.' }
$version = $matchesVersion[0].Groups[1].Value
$id = [Guid]::NewGuid().ToString('N')
$utc = [DateTime]::UtcNow.ToString("yyyy-MM-ddTHH:mm:ssZ", [Globalization.CultureInfo]::InvariantCulture)
$header = @"
#pragma once
#define RADIO_BUILD_VERSION "$version"
#define RADIO_BUILD_ID "$id"
#define RADIO_BUILD_UTC "$utc"
"@
$managed = @"
internal static class RadioBuildIdentity {
    internal const string Version = "$version";
    internal const string Id = "$id";
    internal const string Utc = "$utc";
}
"@
$null = New-Item -ItemType Directory -Path $OutputDirectory -Force
[IO.File]::WriteAllText((Join-Path $OutputDirectory 'RadioBuildIdentity.h'), $header + [Environment]::NewLine, [Text.Encoding]::ASCII)
[IO.File]::WriteAllText((Join-Path $OutputDirectory 'RadioBuildIdentity.cs'), $managed + [Environment]::NewLine, [Text.Encoding]::ASCII)
Write-Host "Radio build: version=$version buildId=$id builtUtc=$utc"
