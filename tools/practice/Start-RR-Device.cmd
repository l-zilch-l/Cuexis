@echo off
setlocal
chcp 65001 >nul
where python.exe >nul 2>&1
if errorlevel 1 goto try_py
python.exe -X utf8 -B "%~dp0run_device_check.py" %*
goto done
:try_py
py.exe -3 -X utf8 -B "%~dp0run_device_check.py" %*
:done
set "result=%errorlevel%"
if "%~1"=="" pause
exit /b %result%
