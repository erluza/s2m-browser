@echo off
setlocal
cd /d "%~dp0"

set "PY_CMD="
where py >nul 2>nul && set "PY_CMD=py -3"
if not defined PY_CMD (
    where python >nul 2>nul && set "PY_CMD=python"
)
if not defined PY_CMD (
    echo Error: Python 3 not found in PATH. Install Python 3 from python.org.
    pause
    exit /b 1
)

echo Starting S2M Proxy panel...
echo If Windows Defender Firewall asks, allow Private network access.
%PY_CMD% s2m_proxy_gui.py %*
if errorlevel 1 (
    echo.
    echo The panel exited with an error.
    pause
)
