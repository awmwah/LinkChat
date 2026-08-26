@echo off
chcp 65001 >nul
title LinkChat

echo ======================
echo   LinkChat 编译工具
echo ======================
echo.

set PATH=%~dp0mingw\bin;%PATH%

echo 正在检查编译器喵...
g++ --version >nul 2>&1
if errorlevel 1 (
    echo [错误] 未找到 g++ 编译器喵!
    echo 请确保 mingw\bin 目录存在
    pause
    exit /b 1
)
echo [成功] 编译器已就绪喵!
echo.

echo 正在编译资源文件喵...
windres -i resource.rc -o resource.o >nul 2>&1
if errorlevel 1 (
    echo 资源文件编译失败喵!
    set RESOURCE=
) else (
    echo 资源文件编译完成喵!
    set RESOURCE=resource.o
)

echo.
echo 正在编译服务器喵...
g++ -static -o server.exe server.cpp %RESOURCE% -lws2_32 -std=c++11
if errorlevel 1 (
    echo 服务器编译失败喵!
    pause
    exit /b 1
)
echo server.exe 编译完成喵!

echo.
echo 正在编译客户端喵...
g++ -static -o client.exe client.cpp %RESOURCE% -lws2_32 -std=c++11
if errorlevel 1 (
    echo 客户端编译失败喵!
    pause
    exit /b 1
)
echo client.exe 编译完成喵!
echo.
echo ======================
echo      完成喵!
echo ======================
echo.
echo 生成的文件:
echo   - server.exe
echo   - client.exe
echo.
echo 按任意键退出喵
pause >nul