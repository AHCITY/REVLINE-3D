$ErrorActionPreference = "Stop"
# Read RT_GROUP_ICON and each RT_ICON directly. The shell can rescale icons
# depending on the desktop DPI and display depth of the CI runner.
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class IconResources {
    [DllImport("kernel32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr LoadLibraryEx(string path, IntPtr file, uint flags);
    [DllImport("kernel32.dll")] public static extern bool FreeLibrary(IntPtr module);
    [DllImport("kernel32.dll")] static extern IntPtr FindResource(IntPtr module, IntPtr name, IntPtr type);
    [DllImport("kernel32.dll")] static extern uint SizeofResource(IntPtr module, IntPtr info);
    [DllImport("kernel32.dll")] static extern IntPtr LoadResource(IntPtr module, IntPtr info);
    [DllImport("kernel32.dll")] static extern IntPtr LockResource(IntPtr handle);
    public static byte[] Read(IntPtr module, int type, int id) {
        var info = FindResource(module, (IntPtr)id, (IntPtr)type);
        if (info == IntPtr.Zero) throw new Exception("Missing icon resource " + id);
        var data = new byte[SizeofResource(module, info)];
        Marshal.Copy(LockResource(LoadResource(module, info)), data, 0, data.Length);
        return data;
    }
}
"@
foreach ($name in "Revline","RevlineManager") {
    $exe = (Resolve-Path "Revline/$name.exe").Path
    $source = [IO.File]::ReadAllBytes((Resolve-Path "../assets/$name.ico").Path)
    $module = [IconResources]::LoadLibraryEx($exe, [IntPtr]::Zero, 2)
    if ($module -eq [IntPtr]::Zero) { throw "Cannot open $name" }
    try {
        $group = [IconResources]::Read($module,14,1)
        if ([BitConverter]::ToUInt16($group,4) -ne 8) { throw "Incomplete icon group for $name" }
        for ($i=0; $i -lt 8; $i++) {
            $id = [BitConverter]::ToUInt16($group,18+14*$i)
            $png = [IconResources]::Read($module,3,$id)
            $size = [BitConverter]::ToInt32($source,14+16*$i)
            $offset = [BitConverter]::ToInt32($source,18+16*$i)
            if ([Convert]::ToBase64String($png) -cne [Convert]::ToBase64String($source,$offset,$size)) {
                throw "Wrong icon for $name at index $i"
            }
        }
        Write-Output "$name matches all eight source icons"
    } finally {
        [void][IconResources]::FreeLibrary($module)
    }
}
