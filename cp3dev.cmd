@echo off
setlocal
if not defined CP3DEV_PYTHON set "CP3DEV_PYTHON=python"
"%CP3DEV_PYTHON%" -B "%~dp0scripts\cp3dev\__main__.py" %*
exit /b %errorlevel%
