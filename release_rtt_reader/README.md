# RTT Reader for RZ/V2H RDK (rtos_rtos demos)

Reads the SEGGER RTT log (Terminal 0) of CM33, CR8_0 and CR8_1 **while e2studio debug sessions are attached**.

## Contents

| File | Purpose |
|---|---|
| `rtt_cm33.bat` | CM33 demo (`rzv2h_rdk_cm33_rpmsg_rtos_rtos_demo`) |
| `rtt_cr8_0.bat` | CR8 core0 demo (`rzv2h_rdk_cr8_core0_rpmsg_rtos_rtos_demo`) |
| `rtt_cr8_1.bat` | CR8 core1 demo (`rzv2h_rdk_cr8_core1_rpmsg_rtos_rtos_demo`) |
| `rtt.bat` | Generic launcher, passes all options through |
| `rtt_read.py` | The reader |

## Requirements

- Windows with e2studio installed. The tool uses the J-Link DLL that ships with e2studio.
- **Python 3, 32-bit.** e2studio's `JLinkARM.dll` is 32-bit. No extra packages are needed.
- The programs are already loaded on the board, e.g. by e2studio debug sessions.

## Quick start

1. Copy this folder into your e2studio workspace, next to the demo projects:
   ```
   <workspace>\
     rzv2h_rdk_cm33_rpmsg_rtos_rtos_demo\
     rzv2h_rdk_cr8_core0_rpmsg_rtos_rtos_demo\
     rzv2h_rdk_cr8_core1_rpmsg_rtos_rtos_demo\
     release_rtt_reader\        <- this folder
   ```
   You can also keep it anywhere and set `MULTIOS_WS` (see Configuration).
2. Debug the cores in e2studio as usual and resume past `main`.
3. Close J-Link RTT Viewer if it is open, so that two readers don't consume the same buffer.
4. Run the script for the core you want:
   ```
   rtt_cm33.bat
   ```
5. The log streams to the console. Press **Ctrl+C** to stop, and answer **Y** to `Terminate batch job (Y/N)?`.

The `_SEGGER_RTT` address is taken from the project's `Debug\*.elf`, so rebuilding needs no changes.

### Save to a file / run for a fixed time

```
rtt_cm33.bat --out cm33.log
rtt_cm33.bat --duration 60
```

### Pass the control block and DLL yourself

```
rtt.bat --cb 0x080102E0
rtt.bat --cb 0x080102E0 --dll <path to JLinkARM.dll>
rtt.bat --elf <path to any .elf with _SEGGER_RTT>
rtt.bat --cb 0x0818808C --device R9A09G057H44_R8_0
```
Run `rtt.bat -h` for all options.

## Configuration (environment variables, optional)

| Variable | Meaning | Default |
|---|---|---|
| `MULTIOS_WS` | e2studio workspace that contains the demo projects | Parent folder of this tool folder |
| `PYTHON32` | Command for a 32-bit Python 3 | `py -3-32` (Python launcher) |
| `JLINK_DLL` | Path to `JLinkARM.dll` | Newest J-Link bundled with e2studio (`%USERPROFILE%\.eclipse\com.renesas.platform_*\DebugComp\RZ\ARM\Segger_v*\`) |

Example:
```
set MULTIOS_WS=<your workspace>
set PYTHON32=<path to 32-bit python.exe>
set JLINK_DLL=<path to JLinkARM.dll>
rtt_cm33.bat
```
The first output lines show which DLL and version are in use.

## How it works / impact on the target

- **CM33:** memory is read while the core runs. **No halt, no reset.**
- **CR8:** the demos keep the RTT buffer in CR8 cacheable SRAM, and the D-cache is write-back, so the data is only visible through the CR8 core. The tool uses *stop mode*, like RTT Viewer: about every 0.1 s it halts CR8 for a few ms, reads, and resumes. A core that is already halted (e.g. at a breakpoint) is left halted. Change the poll period with `--interval`.
- The only target write is the RTT buffer's `RdOff` pointer, the same as RTT Viewer.
- On exit the target keeps running.

## Notes

- **RTT is only present in some CR8 builds:**
  - CR8_0 logs only with `RPMSG_COMMUNICATION_MODE = CR8_CORE0_MASTER_CR8_CORE1_SLAVE`.
  - CR8_1 has `ENABLE_RTTVIEWER (0)` by default.
  - Without RTT the tool reports `_SEGGER_RTT not found`.
- **Don't run two readers on the same core**, and don't run the tool together with RTT Viewer.
- **Run `rtt_cm33.bat` only after CM33 has been loaded.** On connect, the device's J-Link script releases CM33 from reset if it is still held there.
- Stop the tool with Ctrl+C when you're done. While it runs it keeps a J-Link connection open. If J-Link reports `Cannot connect to the probe`, check Task Manager for a leftover `python.exe`.
- The J-Link DLL log is off by default. `--jlinklog file.log` enables it for troubleshooting, but it grows quickly (about 90 MB/hour).
- The tool calls the `JLinkARM.dll` API directly. That's fine for internal debugging; check SEGGER's J-Link SDK terms before distributing it outside your organisation.

## Troubleshooting

| Message | Cause / fix |
|---|---|
| `cannot load ... This Python is 64-bit` | Use a 32-bit Python (set `PYTHON32`), or pass `--dll` with a 64-bit `JLink_x64.dll` from a SEGGER installation |
| `Cannot connect to the probe/programmer` | Another program holds the probe (e.g. an old instance of this tool), or replug the J-Link |
| `waiting for RTT control block ...` and no log | The core hasn't reached `SEGGER_RTT_Init` yet, the ELF or address is wrong, or a CR8 image is read without `--device ..._R8_x` |
| `_SEGGER_RTT not found` | The build has no RTT (see Notes) |
| `ELF not found` | Build the project, set `MULTIOS_WS`, or pass `--elf` |

## Debug order verified on the board (J-Link 9.44)

Keep the board in U-Boot (`setenv bootdelay -1; saveenv`). A Linux boot during the session conflicts with the debug session.

| Demo | Order | Reset at connection |
|---|---|---|
| CM33 ↔ CR8_0 | CR8_0 first, then CM33 | CR8_0: Yes, CM33: **No** |
| CR8_0 ↔ CR8_1 | CR8_1 first, then CR8_0 | CR8_1: Yes, CR8_0: **No** |

Why this order:
- The CM33 reset at connection is a reset-pin reset, which reboots the whole SoC.
- With J-Link 9.44, the warm reset at connection to one CR8 core also resets the other CR8 core.
- So the core loaded second must not reset.
