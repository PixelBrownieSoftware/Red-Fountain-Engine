@echo off
where py >nul 2>nul
if not errorlevel 1 (
    py -3 "%~dp0tools\serve_web.py"
    goto end
)
where python >nul 2>nul
if not errorlevel 1 (
    python "%~dp0tools\serve_web.py"
    goto end
)
echo Python 3 is required to serve the browser build.
exit /b 1
:end
if errorlevel 1 pause
