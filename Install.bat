@echo off
setlocal
set "DIR=%~dp0"

if exist "%DIR%assets\wallpaper.jpg" (
    powershell -NoProfile -Command "Add-Type -TypeDefinition 'using System; using System.Runtime.InteropServices; public class W { [DllImport(\"user32.dll\", CharSet=CharSet.Auto)] public static extern int SystemParametersInfo(int uAction, int uParam, string lpvParam, int fuWinIni); }'; [W]::SystemParametersInfo(20, 0, '%DIR%assets\wallpaper.jpg', 3) | Out-Null"
)

powershell -NoProfile -Command "$ws = New-Object -ComObject WScript.Shell; $lnk = $ws.CreateShortcut([Environment]::GetFolderPath('Startup') + '\TinyWidgets.lnk'); $lnk.TargetPath = 'wscript.exe'; $lnk.Arguments = '\"%DIR%launch_widgets.vbs\"'; $lnk.WorkingDirectory = '%DIR%'; $lnk.Save()"
start "" wscript.exe "%DIR%launch_widgets.vbs"
echo Installed wallpaper and launched Tiny Space Widgets! Auto-start on login is enabled.
timeout /t 2 >nul
