@echo off
chcp 65001 >nul
setlocal enabledelayedexpansion

echo ============================================================
echo   智能氟氯元素分析仪上位机 - Windows 绿色压缩包一键打包脚本
echo ============================================================
echo.

cd /d "%~dp0"

:: 1. 检查或提示设置 Qt bin 目录（需包含 windeployqt.exe）
where windeployqt.exe >nul 2>&1
if errorlevel 1 (
    set "QT_BIN="
    for %%D in (C:\Qt D:\Qt E:\Qt) do (
        if exist "%%D" (
            for /f "delims=" %%P in ('dir /b /s "%%D\windeployqt.exe" 2^>nul') do (
                set "QT_BIN=%%~dpP"
                goto :found_qt
            )
        )
    )
    :found_qt
    if defined QT_BIN (
        echo [信息] 自动检测到 Qt 目录: !QT_BIN!
        set "PATH=!QT_BIN!;!PATH!"
    ) else (
        set /p "QT_BIN=未检测到 windeployqt.exe，请输入 Qt 的 bin 目录路径（例如 C:\Qt\6.7.3\msvc2022_64\bin）: "
        if not exist "!QT_BIN!\windeployqt.exe" (
            echo [错误] 路径无效，未找到 windeployqt.exe！
            pause
            exit /b 1
        )
        set "PATH=!QT_BIN!;!PATH!"
    )
)

:: 2. 检查 cmake.exe
where cmake.exe >nul 2>&1
if errorlevel 1 (
    set "CMAKE_BIN="
    for %%D in (C:\Qt\Tools\CMake_64\bin D:\Qt\Tools\CMake_64\bin "C:\Program Files\CMake\bin") do (
        if exist "%%~D\cmake.exe" (
            set "CMAKE_BIN=%%~D"
            goto :found_cmake
        )
    )
    :found_cmake
    if defined CMAKE_BIN (
        echo [信息] 自动检测到 CMake 目录: !CMAKE_BIN!
        set "PATH=!CMAKE_BIN!;!PATH!"
    ) else (
        echo [错误] 未找到 cmake.exe，请先安装 CMake 或将其加入系统 PATH！
        pause
        exit /b 1
    )
)

:: 3. 根据当前环境选择生成器（优先 MinGW，否则使用默认 MSVC/Ninja）
set "CMAKE_GEN_ARGS="
where g++.exe >nul 2>&1
if not errorlevel 1 (
    where mingw32-make.exe >nul 2>&1
    if not errorlevel 1 (
        echo [信息] 检测到 MinGW 工具链，使用 MinGW Makefiles 编译...
        set "CMAKE_GEN_ARGS=-G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release"
    )
)
if not defined CMAKE_GEN_ARGS (
    echo [信息] 使用系统默认 CMake 生成器（Visual Studio / MSVC）编译 Release 版本...
)

:: 4. 清理并编译
if exist "build_win" rmdir /s /q "build_win"
cmake -S . -B build_win %CMAKE_GEN_ARGS%
if errorlevel 1 (
    echo [错误] CMake 配置失败！请检查是否已安装 Qt Charts 与 Qt SerialPort 模块。
    pause
    exit /b 1
)

cmake --build build_win --config Release --parallel
if errorlevel 1 (
    echo [错误] 编译失败！
    pause
    exit /b 1
)

:: 5. 定位可执行文件并收集 Qt 依赖库
set "EXE_PATH="
if exist "build_win\Release\FluorineChlorineMonitor.exe" (
    set "EXE_PATH=build_win\Release\FluorineChlorineMonitor.exe"
) else if exist "build_win\FluorineChlorineMonitor.exe" (
    set "EXE_PATH=build_win\FluorineChlorineMonitor.exe"
) else (
    echo [错误] 未找到编译生成的 FluorineChlorineMonitor.exe！
    pause
    exit /b 1
)

if exist "dist" rmdir /s /q "dist"
mkdir "dist\FluorineChlorineMonitor"
copy /y "%EXE_PATH%" "dist\FluorineChlorineMonitor\" >nul

if exist "氟氯通讯协议.csv" (
    copy /y "氟氯通讯协议.csv" "dist\FluorineChlorineMonitor\" >nul
)

echo [信息] 正在使用 windeployqt 收集 Qt 运行库与插件...
windeployqt --release --no-translations --compiler-runtime "dist\FluorineChlorineMonitor\FluorineChlorineMonitor.exe"
if errorlevel 1 (
    windeployqt --release --no-translations "dist\FluorineChlorineMonitor\FluorineChlorineMonitor.exe"
)

:: 6. 打包成绿色压缩包
if exist "FluorineChlorineMonitor_Win64.zip" del /f /q "FluorineChlorineMonitor_Win64.zip"
echo [信息] 正在压缩生成 FluorineChlorineMonitor_Win64.zip ...
powershell -NoProfile -Command "Compress-Archive -Path 'dist\FluorineChlorineMonitor\*' -DestinationPath 'FluorineChlorineMonitor_Win64.zip' -Force"
if errorlevel 1 (
    echo [错误] 压缩包生成失败！
    pause
    exit /b 1
)

echo.
echo ============================================================
echo   打包完成！绿色压缩包路径:
echo   %~dp0FluorineChlorineMonitor_Win64.zip
echo   解压后直接双击 FluorineChlorineMonitor.exe 即可运行。
echo ============================================================
pause
