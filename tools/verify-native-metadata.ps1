param(
    [string]$Executable = 'C:\Users\alexg\Downloads\gta6alex\game_scarlett_master.exe'
)
$ErrorActionPreference = 'Stop'
$expectedHash = 'E95020B2FA4A721DB3DF59FDECF75621730AC559D8835252F6C3B658D5A08993'
$hash = (Get-FileHash -LiteralPath $Executable -Algorithm SHA256).Hash
if ($hash -ne $expectedHash) { throw "Unverified game executable SHA-256: $hash" }
$data = [IO.File]::ReadAllBytes($Executable)
function U16([int]$offset) { [BitConverter]::ToUInt16($data, $offset) }
function U32([int]$offset) { [BitConverter]::ToUInt32($data, $offset) }
if ((U16 0) -ne 0x5a4d) { throw 'Missing MZ header.' }
$pe = [int](U32 0x3c)
if ((U32 $pe) -ne 0x00004550) { throw 'Missing PE signature.' }
$coff = $pe + 4
$sectionCount = U16 ($coff + 2)
$optionalSize = U16 ($coff + 16)
$optional = $coff + 20
if ((U16 $optional) -ne 0x20b) { throw 'Executable is not PE32+.' }
$imageBase = [BitConverter]::ToUInt64($data, $optional + 24)
$imageSize = U32 ($optional + 56)
if ($imageBase -ne 0x140000000 -or $imageSize -ne 0x0b06d000) { throw 'Unexpected image base or image size.' }
$sections = @()
$sectionOffset = $optional + $optionalSize
for ($i = 0; $i -lt $sectionCount; $i++) {
    $s = $sectionOffset + 40 * $i
    $sections += [pscustomobject]@{
        VA = U32 ($s + 12); VirtualSize = U32 ($s + 8)
        RawSize = U32 ($s + 16); RawPointer = U32 ($s + 20)
    }
}
function FileOffset([uint32]$rva) {
    foreach ($section in $sections) {
        $span = [Math]::Max([double]$section.VirtualSize, [double]$section.RawSize)
        if ($rva -ge $section.VA -and [double]$rva -lt ([double]$section.VA + $span)) {
            $delta = [uint64]$rva - [uint64]$section.VA
            if ($delta -ge $section.RawSize) { throw ('RVA 0x{0:X} has no file-backed bytes.' -f $rva) }
            return [int]([uint64]$section.RawPointer + $delta)
        }
    }
    throw ('RVA 0x{0:X} is outside PE sections.' -f $rva)
}
function CheckBytes([uint32]$rva, [string]$hex) {
    $wanted = @($hex -split ' ' | ForEach-Object { [Convert]::ToByte($_, 16) })
    $offset = FileOffset $rva
    for ($i = 0; $i -lt $wanted.Length; $i++) {
        if ($data[$offset + $i] -ne $wanted[$i]) { throw ('Signature mismatch at RVA 0x{0:X}.' -f ($rva + $i)) }
    }
}
CheckBytes 0x4c0bbd0 '56 48 83 ec 50 48 8b 01 48 8b 49 08 48 89 44 24 28'
CheckBytes 0x4c0bd00 '56 48 83 ec 50 48 8b 01 48 8b 49 08 48 89 44 24 28'
CheckBytes 0x4ffe10 '56 48 83 ec 20 89 c8 f7 d0 a9 ff ff 3f 00'
CheckBytes 0x22b8850 '56 48 83 ec 30 8b 02 3d 31 ca 44 68'
CheckBytes 0xb84d20 '56 48 83 ec 20 48 89 ce e8 23 03 00 00'
CheckBytes 0x2a22394 'ff 90 68 01 00 00'
CheckBytes 0x669f9b '48 89 ce 8b 89 2c 01 00 00'
CheckBytes 0x530d5e0 '56 57 53 48 83 ec 20 8b'
CheckBytes 0x530d3f2 '48 89 f1 e8 e6 01 00 00'
CheckBytes 0x530d61d '48 8b 86 e8 12 00 00 48 8b 0c f8'
$callers = @(
    @{ Caller=[uint32]0x4bf3a10; Target=[uint32]0x4c0bbd0 },
    @{ Caller=[uint32]0x4bf39b0; Target=[uint32]0x4c0bd00 }
)
foreach ($entry in $callers) {
    $call = [uint32]($entry.Caller + 0x2e)
    CheckBytes ([uint32]($call - 16)) '48 8b 06 48 8d 4c 24 20 c5 f8 10 00 c5 f8 29 01'
    CheckBytes ([uint32]($call + 5)) '48 8b 4e 08 48 98 48 89 01'
    $callOffset = FileOffset $call
    if ($data[$callOffset] -ne 0xe8) { throw ('Expected relative call at RVA 0x{0:X}.' -f $call) }
    $displacement = [BitConverter]::ToInt32($data, $callOffset + 1)
    $actual = [int64]$call + 5 + $displacement
    if ($actual -ne $entry.Target) { throw ('Call at RVA 0x{0:X} targets 0x{1:X}.' -f $call, $actual) }
}
Write-Output "Native metadata ABI signatures PASS for $Executable (SHA-256 $hash)."
