@echo off
setlocal
python "%~dp0scripts\cp3dev\__main__.py" %*
exit /b %errorlevel%
