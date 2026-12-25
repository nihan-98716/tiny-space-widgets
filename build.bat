@echo off
setlocal
where clang >nul 2>nul && (
    clang -O2 -s -mwindows tiny_widgets.c -o tiny_widgets.exe -luser32 -lgdi32 -lshell32
    clang -O2 -s -mwindows tiny_pet.c -o tiny_pet.exe -luser32 -lgdi32
    clang -O2 -s -mwindows tiny_stars.c -o tiny_stars.exe -luser32 -lgdi32
    clang -O2 -s -mwindows tiny_time.c -o tiny_time.exe -luser32 -lgdi32
    clang -O2 -s -mwindows tiny_cal.c -o tiny_cal.exe -luser32 -lgdi32
    clang -O2 -s -mwindows tiny_viz.c -o tiny_viz.exe -luser32 -lgdi32 -lole32
    clang -O2 -s -mwindows tiny_metrics.c -o tiny_metrics.exe -luser32 -lgdi32
    echo Build complete!
    exit /b 0
)
echo clang not found in PATH.
exit /b 1
