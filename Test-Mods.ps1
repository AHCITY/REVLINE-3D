param([string]$Executable = "$PSScriptRoot\.qa\native\Revline.exe")
$ErrorActionPreference = 'Stop'

# Isolate both the content directory and the preview profile from player data.
$work = Join-Path $PSScriptRoot ('.qa\mods-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work | Out-Null
$game = Join-Path $work 'Revline.exe'
Copy-Item -LiteralPath $Executable -Destination $game
$source = Split-Path $Executable
Copy-Item -LiteralPath (Join-Path $source 'SDL3.dll') -Destination $work
Copy-Item -LiteralPath (Join-Path $source 'assets') -Destination $work -Recurse
$mods = Join-Path $work 'mods'
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'mods') -Destination $mods -Recurse

function Test-RevlineCommand([string]$Arguments, [int]$Expected) {
    $result = Start-Process -FilePath $game -ArgumentList $Arguments -WorkingDirectory $work -WindowStyle Hidden -Wait -PassThru
    if ($result.ExitCode -ne $Expected) {
        throw "Expected $Expected from $Arguments, got $($result.ExitCode). See $work"
    }
}

foreach ($id in 'sprint.gt','northline','amber.dials','lightweight','prism.bay') {
    Test-RevlineCommand "--check-mod mods\$id $id.log" 0
}
$broken = New-Item -ItemType Directory -Path (Join-Path $mods 'broken')
$after = New-Item -ItemType Directory -Path (Join-Path $mods 'after')
@('api=1','id=after','version=1','requires=amber.dials,northline,sprint.gt') |
    Set-Content -LiteralPath (Join-Path $after.FullName 'mod.ini') -Encoding Ascii

$invalid = @('grip=nan','requires=missing','traffic.0=Car,../car.obj,1.92,4.54,0.34,1.38,1.44,0.86,0.55,0.62',
             'route=0,335,0,0','rain=2','x.min_version=1.7','x.min_version=9.0.0')
for ($i=0; $i -lt $invalid.Count; ++$i) {
    @('api=1','id=broken','version=1','power=1.55','accent=ff0055','hide_dial=1',$invalid[$i]) |
        Set-Content -LiteralPath (Join-Path $broken.FullName 'mod.ini') -Encoding Ascii
    Test-RevlineCommand "--check-mod mods\broken bad-$i.log" 3
}
$list = Join-Path $mods 'loadorder.txt'
Copy-Item -LiteralPath (Join-Path $mods 'showcase.txt') -Destination $list -Force
Test-RevlineCommand '--preview-mods reference' 0
Add-Content -LiteralPath $list -Value @('','broken','after') -Encoding Ascii
Test-RevlineCommand '--preview-mods repeat' 3
$log = Get-Content -LiteralPath (Join-Path $work 'repeat\mods.log')
if (!($log -match '^SKIP broken ') -or !($log -match '^OK after ')) { throw 'Dependency or isolation failure' }
foreach ($shot in 'turn','route','garage','stage-0','stage-1','stage-2','stage-3') {
    $a = Get-FileHash -LiteralPath (Join-Path $work "reference\$shot.bmp")
    $b = Get-FileHash -LiteralPath (Join-Path $work "repeat\$shot.bmp")
    if ($a.Hash -ne $b.Hash) { throw "Rejected package changed $shot. Compare images in $work" }
}
"PASS 5 examples, 7 invalid packages, dependency order, rollback and 7 image comparisons. Logs in $work"
