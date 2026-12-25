@echo off
setlocal
where clang >nul 2>nul && (
    clang -O2 -s -mwindows tiny_widgets.c -o tiny_widgets.exe -luser32 -lgdi32 -lshell32
    clang -O2 -s -mwindows tiny_pet.c -o tiny_pet.exe -luser32 -lgdi32
    clang -O2 -s -mwindows tiny_stars.c -o tiny_stars.exe -luser32 -lgdi32
    echo Build complete!
    exit /b 0
)
where gcc >nul 2>nul && (
    gcc -O2 -s -mwindows tiny_widgets.c -o tiny_widgets.exe -luser32 -lgdi32 -lshell32
    gcc -O2 -s -mwindows tiny_pet.c -o tiny_pet.exe -luser32 -lgdi32
    gcc -O2 -s -mwindows tiny_stars.c -o tiny_stars.exe -luser32 -lgdi32
    echo Build complete!
    exit /b 0
)
echo No clang or gcc found in PATH.
exit /b 1
