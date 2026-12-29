$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing
foreach ($name in "Revline","RevlineManager") {
    $exe = (Resolve-Path "Revline/$name.exe").Path
    $icon = [System.Drawing.Icon]::ExtractAssociatedIcon($exe)
    $expected = [System.Drawing.Icon]::new((Resolve-Path "../assets/$name.ico").Path, $icon.Size)
    try {
        $a = $icon.ToBitmap()
        $b = $expected.ToBitmap()
        for ($y=0; $y -lt $a.Height; $y++) {
            for ($x=0; $x -lt $a.Width; $x++) {
                if ($a.GetPixel($x,$y).ToArgb() -ne $b.GetPixel($x,$y).ToArgb()) {
                    throw "Wrong icon for $name"
                }
            }
        }
        Write-Output "$name icon matches"
    } finally {
        $icon.Dispose()
        $expected.Dispose()
    }
}
