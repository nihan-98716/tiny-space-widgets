@echo off
taskkill /F /IM tiny_widgets.exe /IM tiny_pet.exe /IM tiny_stars.exe >nul 2>nul
del /F /Q "%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup\TinyWidgets.lnk" >nul 2>nul
echo Tiny Widgets stopped and auto-start removed.
timeout /t 2 >nul
