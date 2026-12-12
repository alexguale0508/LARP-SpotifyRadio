param(
    [string]$StableSource = "$PSScriptRoot/..",
    [string]$Node = (Get-Command node.exe).Source,
    [string]$TestTempRoot = $PSScriptRoot,
    [ValidatePattern('^[a-zA-Z0-9][a-zA-Z0-9._-]*\.exe$')]
    [string]$OutputName = 'SpotifyRadioSetup.exe',
    [switch]$VerifyAudio
)
$ErrorActionPreference = 'Stop'
$record = (Get-Content -LiteralPath "$PSScriptRoot/third-party/Node-runtime.txt" -Raw).Trim() -split ' '
if ((Get-FileHash -LiteralPath $Node).Hash -ne $record[1]) { throw 'Node binary does not match the verified runtime.' }
$build = Join-Path $PSScriptRoot ('build-' + [Guid]::NewGuid().ToString('N'))
$payload = Join-Path $build 'payload'
$null = New-Item -ItemType Directory -Path "$payload/engine","$PSScriptRoot/dist" -Force
$sourceRoot = (Resolve-Path -LiteralPath $StableSource).Path
Push-Location $sourceRoot
try {
    if ($VerifyAudio) { & cmd.exe /d /c build.cmd --verify-audio }
    else { & cmd.exe /d /c build.cmd }
    if ($LASTEXITCODE -ne 0) { throw 'Could not build Spotify Radio.' }
} finally { Pop-Location }
foreach ($item in 'Install.mjs','README.txt','INSTALL.txt','CREDITS.md','LICENSE') {
    Copy-Item -LiteralPath (Join-Path $sourceRoot $item) -Destination "$payload/engine"
}
$null = New-Item -ItemType Directory -Path "$payload/engine/tools"
foreach ($item in 'setup-transaction.mjs','prepare-wktt-logo.mjs','reencode-chunk.mjs') {
    Copy-Item -LiteralPath (Join-Path $sourceRoot "tools/$item") -Destination "$payload/engine/tools"
}
$assets = Join-Path $sourceRoot 'assets'
$null = New-Item -ItemType Directory -Path "$payload/engine/assets"
Copy-Item -LiteralPath (Join-Path $assets 'SpotifyRadio.rgb') -Destination "$payload/engine/assets"
$null = New-Item -ItemType Directory -Path "$payload/engine/mods"
foreach ($item in 'zSpotifyRadioTrial.dll','SpotifyRadioVise.asi','SpotifySpatialAudio.exe','SpotifyRadioMetadata.exe','SpotifyRadio.ini') {
    Copy-Item -LiteralPath (Join-Path $sourceRoot "build/mods/$item") -Destination "$payload/engine/mods"
}
Copy-Item -LiteralPath $Node -Destination "$payload/node.exe"
Copy-Item -LiteralPath "$PSScriptRoot/third-party/NODE-LICENSE.txt" -Destination "$payload/NODE-LICENSE.txt"
Copy-Item -LiteralPath "$PSScriptRoot/src/audio-setup.mjs" -Destination "$payload/engine/audio-setup.mjs"
$include = (Resolve-Path -LiteralPath "$StableSource/src/spatial-radio").Path
$build = (Resolve-Path -LiteralPath $build).Path
$check = [IO.Path]::Combine($build, 'payload', 'engine', 'audio-check.exe')
& "$PSScriptRoot/src/Build-AudioCheck.cmd" $include $build $check (Join-Path $sourceRoot 'build/SpotifyRadio.res')
if ($LASTEXITCODE -ne 0) { throw 'Could not compile the standalone audio check.' }
Copy-Item -LiteralPath "$sourceRoot/src/vise-sdk/LICENSE" -Destination "$payload/VISE-LICENSE.txt"
$zip = "$build/payload.zip"
Compress-Archive -Path "$payload/*" -DestinationPath $zip
$csc = "$env:WINDIR/Microsoft.NET/Framework64/v4.0.30319/csc.exe"
$exe = [IO.Path]::Combine($PSScriptRoot, 'dist', $OutputName)
$zip = (Resolve-Path -LiteralPath $zip).Path
$source = (Resolve-Path -LiteralPath "$PSScriptRoot/src/Setup.cs").Path
$manifest = (Resolve-Path -LiteralPath "$PSScriptRoot/src/Setup.manifest").Path
$icon = Join-Path $assets 'SpotifyRadio.ico'
$artwork = Join-Path $assets 'SpotifyRadio.png'
& $csc /nologo /warnaserror /optimize+ /target:winexe /platform:x64 /codepage:65001 "/out:$exe" "/win32manifest:$manifest" "/win32icon:$icon" "/resource:$artwork,SpotifyRadio.BrandArtwork" "/resource:$zip,SpotifyRadio.Payload" /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:System.IO.Compression.dll /r:System.IO.Compression.FileSystem.dll /r:System.Web.Extensions.dll $source (Join-Path $sourceRoot 'src\common\RunnerIdentity.cs') (Join-Path $sourceRoot 'src\common\Brand.cs')
if ($LASTEXITCODE -ne 0) { throw 'Could not compile the GUI.' }
$temp = Join-Path $TestTempRoot ('sr-' + [Guid]::NewGuid().ToString('N').Substring(0,12))
$null = New-Item -ItemType Directory -Path $temp
$originalTemp = $env:TEMP
$originalTmp = $env:TMP
try {
    $env:TEMP = $env:TMP = $temp
    $testError = Join-Path $build 'self-test.error'
    $test = Start-Process -FilePath $exe -ArgumentList '--self-test' -WindowStyle Hidden -Wait -PassThru -RedirectStandardError $testError
    if ($test.ExitCode -ne 0) { throw "Installer self-test failed: $($test.ExitCode) $(Get-Content -LiteralPath $testError -Raw)" }
} finally {
    $env:TEMP = $originalTemp
    $env:TMP = $originalTmp
    [IO.Directory]::Delete($temp, $false)
}
Get-FileHash -LiteralPath $exe
