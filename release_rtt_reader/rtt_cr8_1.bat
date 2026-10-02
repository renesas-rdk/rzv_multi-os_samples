@echo off
rem CR8 core1 rtos_rtos demo (RTT only if ENABLE_RTTVIEWER = 1 in src/platform_info.h). Stop mode: brief CR8 halts.
rem Workspace: %MULTIOS_WS% if set, else the folder that contains this tool folder.
rem Extra options are passed on (e.g. --out log.txt).
setlocal
if "%MULTIOS_WS%"=="" for %%I in ("%~dp0..") do set "MULTIOS_WS=%%~fI"
call "%~dp0rtt.bat" --elf "%MULTIOS_WS%\rzv2h_rdk_cr8_core1_rpmsg_rtos_rtos_demo\Debug\rzv2h_rdk_cr8_core1_rpmsg_rtos_rtos_demo.elf" --device R9A09G057H44_R8_1 %*
