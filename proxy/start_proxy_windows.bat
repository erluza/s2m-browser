@echo off
setlocal
cd /d "%~dp0"

where py >nul 2>nul
if %errorlevel%==0 (
    set "PY_CMD=py -3"
) else (
    where python >nul 2>nul
    if %errorlevel%==0 (
        set "PY_CMD=python"
    ) else (
        echo Error: Python 3 not found in PATH. Install Python 3 from python.org.
        pause
        exit /b 1
    )
)

echo Starting S2M Smart Proxy (Windows)...
echo If Windows Defender Firewall blocks LAN PS2 access, allow Private network access
echo when prompted, or run once as Administrator:
echo   netsh advfirewall firewall add rule name="S2M Proxy TCP" dir=in action=allow protocol=TCP localport=8080 profile=private
echo   netsh advfirewall firewall add rule name="S2M Proxy UDP" dir=in action=allow protocol=UDP localport=8081 profile=private
echo.

%PY_CMD% s2m_proxy.py %*
if errorlevel 1 (
    echo.
    echo Proxy exited with an error.
    pause
)
