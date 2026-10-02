@echo off
rem CM33 rtos_rtos demo: non-intrusive (no halt).
rem Workspace: %MULTIOS_WS% if set, else the folder that contains this tool folder.
rem Extra options are passed on (e.g. --out log.txt).
setlocal
if "%MULTIOS_WS%"=="" for %%I in ("%~dp0..") do set "MULTIOS_WS=%%~fI"
call "%~dp0rtt.bat" --elf "%MULTIOS_WS%\rzv2h_rdk_cm33_rpmsg_rtos_rtos_demo\Debug\rzv2h_rdk_cm33_rpmsg_rtos_rtos_demo.elf" %*
