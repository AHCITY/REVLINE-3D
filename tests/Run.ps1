param([string]$Compiler=$env:REVLINE_CXX)
$ErrorActionPreference='Stop'
if(!$Compiler){$Compiler='g++.exe'}
Push-Location (Split-Path $PSScriptRoot)
try {
    $out=New-Item -ItemType Directory -Force .qa/network-tests
    $common=@('-std=c++17','-O2','-DNOMINMAX','-DUNICODE','-D_UNICODE','-Isrc','-static')
    foreach($unit in 'Snapshot','Team','Simulation','Route','Content','Lan','Profile','Room','Internet') {
        & $Compiler @common -c "src/$unit.cpp" -o "$out/$unit.o"
        if($LASTEXITCODE){throw "Failed to compile $unit"}
    }
    $objects=(Get-ChildItem "$out/*.o").FullName
    foreach($test in 'LanTest','Rooms','SnapshotTest','Refresh'){
        & $Compiler @common "tests/$test.cpp" @objects -lws2_32 -liphlpapi -lbcrypt -o "$out/$test.exe"
        if($LASTEXITCODE){throw "Failed to link $test"}
        & "$out/$test.exe"
        if($LASTEXITCODE){throw "$test failed"}
    }
} finally { Pop-Location }

