@echo off
setlocal
where clang >nul 2>nul && (
    clang -O2 -s -mwindows src\tiny_widgets.c -o bin\tiny_widgets.exe -luser32 -lgdi32 -lshell32
    clang -O2 -s -mwindows src\tiny_pet.c -o bin\tiny_pet.exe -luser32 -lgdi32
    clang -O2 -s -mwindows src\tiny_stars.c -o bin\tiny_stars.exe -luser32 -lgdi32
    clang -O2 -s -mwindows src\tiny_time.c -o bin\tiny_time.exe -luser32 -lgdi32
    clang -O2 -s -mwindows src\tiny_cal.c -o bin\tiny_cal.exe -luser32 -lgdi32
    clang -O2 -s -mwindows src\tiny_viz.c -o bin\tiny_viz.exe -luser32 -lgdi32 -lole32
    clang -O2 -s -mwindows src\tiny_metrics.c -o bin\tiny_metrics.exe -luser32 -lgdi32
    clang -O2 -s -mwindows src\tiny_caps.c -o bin\tiny_caps.exe -luser32 -lgdi32
    clang -O2 -s -mwindows src\tiny_saver.c -o bin\tiny_saver.exe -luser32 -lgdi32
    echo Build complete!
    exit /b 0
)
echo clang not found in PATH.
exit /b 1
