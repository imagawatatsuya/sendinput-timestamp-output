# Read-only inspection. Never executes the inspected executable.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$ExePath,
    [Parameter(Mandatory = $true)][string]$ObjdumpPath
)

$ErrorActionPreference = 'Stop'
if ($ObjdumpPath -notmatch '^[A-Za-z]:[\\/]') {
    throw 'Specify the absolute path to a trusted objdump.exe.'
}
$tool = Get-Item -LiteralPath $ObjdumpPath
if ($tool.PSIsContainer -or $tool.Name -ine 'objdump.exe') {
    throw 'Expected objdump.exe from the trusted toolchain.'
}
$exe = Get-Item -LiteralPath $ExePath
if ($exe.PSIsContainer -or $exe.Extension -ine '.exe') {
    throw 'Expected a PE executable.'
}

$report = @(& $tool.FullName -p $exe.FullName)
if ($LASTEXITCODE -ne 0) { throw 'objdump inspection failed.' }

$format = @($report | Where-Object { $_ -match 'file format\s+pei-' })
$dynamicBase = @($report | Where-Object { $_ -match '^\s*DYNAMIC_BASE\s*$' }).Count -gt 0
$nx = @($report | Where-Object { $_ -match '^\s*NX_COMPAT\s*$' }).Count -gt 0
$reloc = @($report | Where-Object {
    $_ -match '^\s*Entry\s+5\s+[0-9a-fA-F]+\s+[0-9a-fA-F]+\s+Base Relocation Directory' -and
    $_ -notmatch '^\s*Entry\s+5\s+(?:0+\s+[0-9a-fA-F]+|[0-9a-fA-F]+\s+0+)\s+'
}).Count -gt 0
$imports = @($report | ForEach-Object {
    if ($_ -match '^\s*DLL Name:\s*(.+?)\s*$') { $Matches[1] }
} | Sort-Object -Unique)

[pscustomobject]@{
    File = $exe.FullName
    Bytes = $exe.Length
    SHA256 = (Get-FileHash -LiteralPath $exe.FullName -Algorithm SHA256).Hash
    Format = $format -join '; '
    DynamicBase = $dynamicBase
    NxCompat = $nx
    Relocations = $reloc
    ImportedDlls = $imports -join ', '
} | Format-List

if ($format.Count -eq 0 -or -not $dynamicBase -or -not $nx -or -not $reloc -or $imports.Count -eq 0) {
    throw 'PE checks failed or output format was not recognized. Do not release until reviewed.'
}
Write-Host 'PASS: PE flags and relocation directory. Review imported DLLs manually.'
