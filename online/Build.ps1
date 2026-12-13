param([Parameter(Mandatory=$true)][string]$OutputDir)
$ErrorActionPreference = 'Stop'
$folder=Join-Path $OutputDir 'online'
New-Item -ItemType Directory -Path $folder -Force | Out-Null
$vendor=Join-Path $PSScriptRoot 'vendor'
Copy-Item "$vendor\*.dll","$vendor\*.txt" -Destination $folder -Force
$csc=Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
& $csc /nologo /optimize+ /target:exe /platform:x64 /codepage:65001 /r:System.Drawing.dll /r:System.Windows.Forms.dll "/r:$vendor\Microsoft.Web.WebView2.Core.dll" "/r:$vendor\Microsoft.Web.WebView2.WinForms.dll" "/resource:$vendor\peerjs.min.js,peer.js" "/resource:$PSScriptRoot\Bridge.js,bridge.js" "/out:$folder\RevlineLink.exe" "$PSScriptRoot\Bridge.cs"
if ($LASTEXITCODE -ne 0) { throw 'Online transport compilation failed.' }
