@echo off
rem Generic RTT reader. All options are passed to rtt_read.py (rtt.bat -h for help).
rem Python: %PYTHON32% if set, else the Python launcher "py -3-32" (32-bit Python 3).
setlocal
if "%PYTHON32%"=="" set "PYTHON32=py -3-32"
%PYTHON32% -u "%~dp0rtt_read.py" %*
