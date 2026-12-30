@echo off
REM build.bat — compila o ProjetoSpace C++/DirectX com o w64devkit vendored
REM Arquitetura: src/sim/* (física) · src/gfx/* (render) · src/ui/* (interface) · src/main.cpp (app)
set PATH=%~dp0..\vendor\w64devkit\bin;%PATH%
cd /d %~dp0
set INC=-Isrc -Isrc\sim -Isrc\gfx -Isrc\ui -Isrc\app

echo [1/3] simtest.exe (harness console)...
g++ -std=c++17 -O2 %INC% -o simtest.exe src\sim\*.cpp src\simtest.cpp || goto :err

echo [2/3] icone (windres)...
windres space.rc -O coff -o space_res.o || goto :err

echo [3/3] space.exe (janela Direct3D 11)...
g++ -std=c++17 -O2 -mwindows %INC% -o space.exe src\main.cpp src\app\*.cpp src\sim\*.cpp src\gfx\*.cpp src\ui\*.cpp space_res.o -ld3d11 -ldxgi -ld3dcompiler -ld2d1 -ldwrite -lwindowscodecs -lole32 -luuid -lmfplay -lmfplat || goto :err

echo OK — space.exe e simtest.exe gerados.
goto :eof
:err
echo FALHOU o build.
exit /b 1
