@echo off
taskkill /F /IM tiny_widgets.exe /IM tiny_pet.exe /IM tiny_stars.exe /IM tiny_time.exe /IM tiny_cal.exe /IM tiny_viz.exe /IM tiny_metrics.exe >nul 2>nul
del /F /Q "%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup\TinyWidgets.lnk" >nul 2>nul
echo Tiny Space Widgets stopped and auto-start removed.
timeout /t 2 >nul
