@echo off
chcp 65001 >nul
title LinkChat 编译工具

echo ========================================
echo   LinkChat 编译工具
echo ========================================
echo.

set PATH=%~dp0mingw\bin;%PATH%

echo 正在检查编译器...
g++ --version >nul 2>&1
if errorlevel 1 (
    echo [错误] 未找到 g++ 编译器！
    echo 请确保 mingw\bin 目录存在
    pause
    exit /b 1
)
echo [成功] 编译器已就绪
echo.

echo 正在编译资源文件...
windres -i resource.rc -o resource.o >nul 2>&1
if errorlevel 1 (
    echo [警告] 资源文件编译失败
    set RESOURCE=
) else (
    echo [成功] 资源文件编译完成
    set RESOURCE=resource.o
)

echo.
echo [1/2] 正在编译服务器...
g++ -static -o server.exe server.cpp %RESOURCE% -lws2_32 -std=c++11
if errorlevel 1 (
    echo [失败] 服务器编译失败！
    pause
    exit /b 1
)
echo [成功] server.exe 编译完成

echo.
echo [2/2] 正在编译客户端...
g++ -static -o client.exe client.cpp %RESOURCE% -lws2_32 -std=c++11
if errorlevel 1 (
    echo [失败] 客户端编译失败！
    pause
    exit /b 1
)
echo [成功] client.exe 编译完成
echo.
echo ========================================
echo   编译完成！
echo ========================================
echo.
echo 生成的文件 (已静态链接，无需 DLL):
echo   - server.exe
echo   - client.exe
echo.
pause