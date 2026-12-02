param([ValidateSet('base','arr','fast')] [string]$Mode='base')
$ErrorActionPreference = "Stop"
Set-Location -LiteralPath $PSScriptRoot
$openocd = Get-ChildItem -LiteralPath 'C:\ST' -Filter openocd.exe -Recurse | Select-Object -First 1
if (-not $openocd) { throw 'OpenOCD not found under C:\ST' }
$tools = Split-Path (Split-Path $openocd.FullName -Parent) -Parent
$firmware = if ($Mode -eq 'base') { 'Debug/实验三.elf' } else { "Variants/$Mode/实验三.elf" }
& $openocd.FullName -s (Join-Path $tools 'share/openocd/scripts') -f './实验三.cfg' -c "program {$firmware} verify reset exit"
if ($LASTEXITCODE -ne 0) { throw 'Flash programming failed' }
