@echo off
rem Builds snow_core.dll: the Swift snow core (Sim, Wind, People*) with its C bridge, for Windows x64.
rem Needs the Swift toolchain for Windows (winget install Swift.Toolchain) and the Visual Studio C++ tools.
rem Usage: build.cmd <output folder>
setlocal
set "HERE=%~dp0"
set "OUT=%~1"
if "%OUT%"=="" set "OUT=%HERE%build"
if not exist "%OUT%" mkdir "%OUT%"

where swiftc >nul 2>&1
if errorlevel 1 (
    if exist "%LOCALAPPDATA%\Programs\Swift\Toolchains" (
        for /d %%T in ("%LOCALAPPDATA%\Programs\Swift\Toolchains\*") do set "PATH=%%T\usr\bin;%PATH%"
    )
)
where swiftc >nul 2>&1
if errorlevel 1 (
    echo error: swiftc not found. Install the Swift toolchain for Windows.
    exit /b 1
)

rem swiftc needs the MSVC environment (headers, link.exe). Visual Studio's own builds already have it.
if not defined VCToolsInstallDir (
    for /f "usebackq delims=" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -prerelease -property installationPath`) do set "VSDIR=%%V"
    call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul
)

pushd "%OUT%"
if exist snow_core.dll del /q snow_core.dll
swiftc -O -wmo -module-name SnowCore -emit-library -static-stdlib -o snow_core.dll ^
    "%HERE%Sources\Sim.swift" "%HERE%Sources\Wind.swift" "%HERE%Sources\People.swift" ^
    "%HERE%Sources\PeopleHome.swift" "%HERE%Sources\PeopleRescue.swift" "%HERE%Sources\PeopleFun.swift" ^
    "%HERE%Sources\Bridge.swift" "%HERE%Sources\WinShim.swift"
set "ERR=%ERRORLEVEL%"
popd
if not "%ERR%"=="0" exit /b 1
if not exist "%OUT%\snow_core.dll" exit /b 1
exit /b 0
