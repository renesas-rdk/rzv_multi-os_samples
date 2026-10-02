@echo off
rem CR8 core0 rtos_rtos demo (RTT only with RPMSG_COMMUNICATION_MODE = CR8_CORE0_MASTER_CR8_CORE1_SLAVE). Stop mode: brief CR8 halts.
rem Workspace: %MULTIOS_WS% if set, else the folder that contains this tool folder.
rem Extra options are passed on (e.g. --out log.txt).
setlocal
if "%MULTIOS_WS%"=="" for %%I in ("%~dp0..") do set "MULTIOS_WS=%%~fI"
call "%~dp0rtt.bat" --elf "%MULTIOS_WS%\rzv2h_rdk_cr8_core0_rpmsg_rtos_rtos_demo\Debug\rzv2h_rdk_cr8_core0_rpmsg_rtos_rtos_demo.elf" --device R9A09G057H44_R8_0 %*
