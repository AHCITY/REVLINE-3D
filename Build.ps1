param(
    [string]$Compiler = $env:REVLINE_CXX,
    [switch]$Package,
    [switch]$Stage
)

$ErrorActionPreference = 'Stop'
$project = $PSScriptRoot
if (-not $Compiler) {
    $command = Get-Command g++.exe -ErrorAction SilentlyContinue
    if ($command) { $Compiler = $command.Source }
}
if (-not $Compiler) { throw 'A 64-bit MinGW-w64 C++ compiler is required. Pass -Compiler with the path to g++.exe.' }

$release = Join-Path $project 'dist'
if ($Stage) { $release = Join-Path $project '.qa\rev\staging' }
$windows = Join-Path $release 'Windows-x64-1.7.1'
New-Item -ItemType Directory -Path $windows -Force | Out-Null
$binary = Join-Path $windows 'Revline.exe'
$sources = @(Get-ChildItem -LiteralPath (Join-Path $project 'src') -Filter '*.cpp' | ForEach-Object FullName)
$asset = Join-Path $project 'assets\Revline.rc'
if (Test-Path -LiteralPath $asset) {
    $compilerPath = (Get-Command $Compiler -ErrorAction Stop).Source
    $windres = Join-Path (Split-Path $compilerPath) 'windres.exe'
    if (-not (Test-Path -LiteralPath $windres)) { throw 'The toolchain windres.exe is required to embed the icon and version.' }
    $objects = Join-Path $project '.qa'
    New-Item -ItemType Directory -Path $objects -Force | Out-Null
    $resource = Join-Path $objects 'Revline.res.o'
    $assetDir = Split-Path $asset
    & $windres '-I' $assetDir '-i' $asset '-o' $resource '-O' 'coff'
    if ($LASTEXITCODE -ne 0) { throw 'Revline resource compilation failed.' }
    $sources += $resource
}
$options = @('-std=c++17','-O2','-DNOMINMAX','-DUNICODE','-D_UNICODE','-Wall','-Wextra','-Wpedantic',
    '-static','-static-libgcc','-static-libstdc++','-municode','-mwindows')
& $Compiler @options @sources '-o' $binary '-lopengl32' '-lglu32' '-lgdi32' '-luser32' '-lwinmm' '-lshell32' '-lws2_32' '-liphlpapi' '-lbcrypt'
if ($LASTEXITCODE -ne 0) { throw 'Revline C++ build failed.' }

$mods=Join-Path $project 'mods'
$target=Join-Path $windows 'mods'
# Keep local load order and installed packages intact on repeat builds.
if (!(Test-Path -LiteralPath $target)) { Copy-Item -LiteralPath $mods -Destination $target -Recurse }
$manager=Join-Path $windows 'RevlineManager.exe'
$cs=Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$managerFiles=Get-ChildItem -LiteralPath (Join-Path $project 'manager') -Filter '*.cs' | ForEach-Object FullName
& $cs /nologo /optimize+ /target:winexe /platform:x64 /codepage:65001 "/win32icon:$project\assets\RevlineManager.ico" "/out:$manager" /r:System.Drawing.dll /r:System.Windows.Forms.dll /r:System.IO.Compression.dll /r:System.IO.Compression.FileSystem.dll @managerFiles
if ($LASTEXITCODE -ne 0) {throw 'Content Manager compilation failed.'}
& (Join-Path $project 'online\Build.ps1') -OutputDir $windows
if ($Package) {
    $archive = Join-Path $release 'Revline-1.7.1-Windows-x64.zip'
    $bundle=Join-Path $release ('bundle-'+[guid]::NewGuid().ToString('N')+'\mods')
    New-Item -ItemType Directory -Path $bundle | Out-Null
    foreach($id in 'amber.dials','lightweight','sprint.gt'){
        $out=New-Item -ItemType Directory -Path (Join-Path $bundle $id)
        Copy-Item -LiteralPath (Join-Path $mods "$id\mod.ini") -Destination $out.FullName
        if($id -eq 'sprint.gt'){Copy-Item -LiteralPath (Join-Path $mods "$id\sprint.obj") -Destination $out.FullName}
    }
    $documents = @((Join-Path $project 'README.md'),(Join-Path $project 'Credits.md'),(Join-Path $project 'Release-1.5.md'),(Join-Path $project 'Modding.md'),(Join-Path $project 'LICENSE.txt'),$bundle)
    Compress-Archive -LiteralPath (@($binary,$manager,(Join-Path $windows 'online'),(Join-Path $project 'Multiplayer.md'))+$documents) -DestinationPath $archive -Force
}
Get-Item -LiteralPath $binary | Select-Object FullName, Length
