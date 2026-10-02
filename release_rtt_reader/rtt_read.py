"""Live SEGGER RTT reader for the RZ/V2H RDK rtos_rtos demos (CM33, CR8_0, CR8_1).

Reads the RTT up-buffer by plain memory access (no reset, no halt), so it works while
e2studio debug sessions are attached, where J-Link RTT Viewer as a secondary connection
shows nothing.

CM33 (default device R9A09G057H44_M33_0): memory is read through the AHB-AP while the core
runs, fully non-intrusive.

CR8 (--device R9A09G057H44_R8_0 / _R8_1): the demos keep _SEGGER_RTT in the cacheable SRAM
region and the CR8 L1 D-cache is write-back, so the data is only visible through the CR8 core
itself. The script then uses stop mode like J-Link RTT Viewer: halt the core for a few ms, read,
resume (a core that was already halted, e.g. at a breakpoint, is left halted).
--map cr8 reads a CR8 image through the CM33 connection instead (CR8 SRAM 0x08xxxxxx is the
same address for CM33, CR8 DDR 0x4xxxxxxx is 0x8xxxxxxx); it only works for uncached memory.

Examples:
  rtt_read.py --elf <workspace>\\<cm33 project>\\Debug\\<cm33 project>.elf
  rtt_read.py --cb 0x080102E0 --dll <path to JLinkARM.dll>
  rtt_read.py --elf <cr8_core0.elf> --device R9A09G057H44_R8_0
"""
import argparse, ctypes, glob, os, re, struct, sys, time

DLL_GLOB = os.path.expandvars(r"%USERPROFILE%\.eclipse\com.renesas.platform_*\DebugComp\RZ\ARM\Segger_v*\JLinkARM.dll")


def find_e2studio_dll():
    """Newest J-Link DLL bundled with an e2studio installation, or None."""
    def version(path):
        m = re.search(r"Segger_v(\d+)\.(\d+)\.?(\d*)", path)
        return tuple(int(x or 0) for x in m.groups()) if m else (0,)
    found = sorted(glob.glob(DLL_GLOB), key=version)
    return found[-1] if found else None
DEFAULT_DEVICE = "R9A09G057H44_M33_0"
RTT_ID = b"SEGGER RTT"


def elf_symbol(path, name):
    """Return the value of symbol `name` from a 32-bit little-endian ELF, or None."""
    if not os.path.isfile(path):
        sys.exit("error: ELF not found: %s\n       (build the project, set MULTIOS_WS to the e2studio "
                 "workspace, or pass --elf)" % path)
    d = open(path, "rb").read()
    if d[:4] != b"\x7fELF" or d[4] != 1:
        sys.exit("error: %s is not a 32-bit ELF file" % path)
    e_shoff, = struct.unpack_from("<I", d, 0x20)
    e_shentsize, e_shnum = struct.unpack_from("<HH", d, 0x2E)
    shs = [struct.unpack_from("<10I", d, e_shoff + i * e_shentsize) for i in range(e_shnum)]
    for sh in shs:
        if sh[1] != 2:                              # SHT_SYMTAB
            continue
        strtab = shs[sh[6]][4]
        for k in range(sh[5] // 16):
            st_name, st_value = struct.unpack_from("<II", d, sh[4] + k * 16)
            end = d.index(b"\0", strtab + st_name)
            if d[strtab + st_name:end] == name.encode():
                return st_value
    return None


def make_mapper(kind):
    """Translate an address as seen by the target core into the access connection's view."""
    if kind == "none":
        return lambda a: a

    def cr8_to_cm33(a):
        if 0x08000000 <= a < 0x10000000:            # system SRAM: same address
            return a
        if 0x40000000 <= a < 0x50000000:            # DDR: CR8 0x4xxxxxxx == CM33 0x8xxxxxxx
            return a + 0x40000000
        sys.exit("error: CR8 address 0x%08X is not in SRAM or DDR (TCM is not readable from CM33);\n"
                 "       use --device R9A09G057H44_R8_x --map none instead" % a)
    return cr8_to_cm33


def parse_int(s):
    return int(s, 0)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    src = ap.add_mutually_exclusive_group(required=True)
    src.add_argument("--cb", type=parse_int, help="RTT control block address (_SEGGER_RTT), e.g. 0x080102E0")
    src.add_argument("--elf", help="ELF file to read the _SEGGER_RTT address from (follows rebuilds)")
    ap.add_argument("--dll", help="path to JLinkARM.dll (default: newest J-Link bundled with e2studio, "
                                  "or the JLINK_DLL environment variable)")
    ap.add_argument("--device", default=DEFAULT_DEVICE, help="J-Link device used for the connection "
                    "(default %s, non-intrusive)" % DEFAULT_DEVICE)
    ap.add_argument("--map", choices=["none", "cr8"], default="none",
                    help="address view of the image: 'cr8' when the ELF/CB belongs to a CR8 core "
                         "but the connection is CM33 (default none)")
    ap.add_argument("--stop-mode", choices=["auto", "on", "off"], default="auto",
                    help="halt/read/resume on every poll; auto = on for Cortex-R (_R8_) devices")
    ap.add_argument("--interval", type=float, default=None,
                    help="poll interval in seconds when idle (default 0.02, stop mode 0.1)")
    ap.add_argument("--buffer", type=int, default=0, help="RTT up-buffer index (default 0 = Terminal 0)")
    ap.add_argument("--speed", type=int, default=4000, help="SWD speed in kHz (default 4000)")
    ap.add_argument("--settings", help="optional J-Link settings file (.jlink of the project)")
    ap.add_argument("--out", help="also append the log to this file")
    ap.add_argument("--jlinklog", help="J-Link DLL log file (verbose, ~90 MB/h; off by default)")
    ap.add_argument("--duration", type=float, default=0, help="seconds to run (default 0 = until Ctrl+C)")
    a = ap.parse_args()

    if a.elf:
        cb = elf_symbol(a.elf, "_SEGGER_RTT")
        if cb is None:
            sys.exit("error: _SEGGER_RTT not found in %s\n"
                     "       (RTT is not linked in this build, e.g. ENABLE_RTTVIEWER = 0)" % a.elf)
    else:
        cb = a.cb
    to_conn = make_mapper(a.map)

    a.dll = a.dll or os.environ.get("JLINK_DLL") or find_e2studio_dll()
    if not a.dll:
        sys.exit("error: no e2studio J-Link DLL found under %s\n       pass --dll <path to JLinkARM.dll>" % DLL_GLOB)
    if not os.path.isfile(a.dll):
        sys.exit("error: DLL not found: %s" % a.dll)
    try:
        j = ctypes.CDLL(a.dll)
    except OSError as e:
        bits = struct.calcsize("P") * 8
        sys.exit("error: cannot load %s (%s).\n       This Python is %d-bit; the DLL must match "
                 "(e2studio's JLinkARM.dll is 32-bit, JLink_x64.dll is 64-bit)." % (a.dll, e, bits))
    j.JLINKARM_OpenEx.restype = ctypes.c_char_p
    j.JLINKARM_GetDLLVersion.restype = ctypes.c_uint32
    cmdbuf = ctypes.create_string_buffer(256)

    def ex(c):
        j.JLINKARM_ExecCommand(c.encode(), cmdbuf, 256)

    err = j.JLINKARM_OpenEx(None, None)
    if err:
        sys.exit("error: %s\n       (another program may hold the probe, or replug the J-Link)" % err.decode())
    try:
        if a.jlinklog:
            j.JLINKARM_SetLogFile(a.jlinklog.encode())
        if a.settings:
            ex("ProjectFile=" + a.settings)
        ex("device=" + a.device)
        j.JLINKARM_TIF_Select(1)                   # SWD
        j.JLINKARM_SetSpeed(a.speed)
        ex("SetRestartOnClose = 0")                # leave the target running on close
        r = j.JLINKARM_Connect()
        if r < 0:
            sys.exit("error: connect to %s failed (%d)" % (a.device, r))
        v = j.JLINKARM_GetDLLVersion()
        cb_conn = to_conn(cb)
        sys.stderr.write("[rtt_read] %s\n[rtt_read] DLL V%d.%02d, device %s, CB 0x%08X%s, buffer %d\n" % (
            a.dll, v // 10000, v // 100 % 100, a.device, cb,
            "" if cb_conn == cb else " (0x%08X via %s)" % (cb_conn, a.device), a.buffer))

        def rd(addr, n):
            x = ctypes.create_string_buffer(n)
            if j.JLINKARM_ReadMem(addr, n, x) < 0:
                return None
            return x.raw

        stop_mode = a.stop_mode == "on" or (a.stop_mode == "auto" and "_R8_" in a.device.upper())
        idle = a.interval if a.interval is not None else (0.1 if stop_mode else 0.02)
        if stop_mode:
            sys.stderr.write("[rtt_read] stop mode: the core is halted briefly on every poll\n")

        # SEGGER_RTT_CB: char acID[16]; int MaxNumUpBuffers; int MaxNumDownBuffers; SEGGER_RTT_BUFFER_UP aUp[]
        # SEGGER_RTT_BUFFER_UP: sName, pBuffer, SizeOfBuffer, WrOff, RdOff, Flags (6 x U32)
        desc = cb_conn + 24 + 24 * a.buffer

        def poll():
            """Return ("nocb"|"notready"|"empty"|"data", bytes)."""
            hdr = rd(cb_conn, 24)
            if not hdr or hdr[:10] != RTT_ID:
                return "nocb", None
            num_up, = struct.unpack_from("<I", hdr, 16)
            if a.buffer >= num_up:
                sys.exit("error: buffer %d does not exist (target has %d up-buffers)" % (a.buffer, num_up))
            dsc = rd(desc, 24)
            if not dsc:
                return "notready", None
            _, p_buf, size, wr, rdo, _ = struct.unpack("<6I", dsc)
            if size == 0 or wr >= size or rdo >= size:
                return "notready", None            # not initialised yet
            if wr == rdo:
                return "empty", None
            base = to_conn(p_buf)
            if wr > rdo:
                data = rd(base + rdo, wr - rdo)
            else:
                part = rd(base + rdo, size - rdo)
                rest = rd(base, wr) if wr else b""
                data = part + rest if part is not None and rest is not None else None
            if data is None:
                return "notready", None
            j.JLINKARM_WriteU32(desc + 16, wr)     # RdOff = WrOff: tell the target the data was consumed
            return "data", data

        halted_by_us = False
        out = open(a.out, "ab") if a.out else None
        end = time.time() + a.duration if a.duration > 0 else None
        waiting = False
        while end is None or time.time() < end:
            if stop_mode and not j.JLINKARM_IsHalted():
                j.JLINKARM_Halt()
                halted_by_us = True
            try:
                state, data = poll()
            finally:
                if halted_by_us:
                    j.JLINKARM_Go()
                    halted_by_us = False
            if state == "nocb":
                if not waiting:
                    sys.stderr.write("[rtt_read] waiting for RTT control block at 0x%08X ...\n" % cb)
                    waiting = True
                time.sleep(0.5)
                continue
            if state == "notready":
                time.sleep(0.2)
                continue
            if waiting:
                sys.stderr.write("[rtt_read] RTT control block found\n")
                waiting = False
            if state == "empty":
                time.sleep(idle)
                continue
            sys.stdout.write(data.decode("ascii", "replace"))
            sys.stdout.flush()
            if out:
                out.write(data)
                out.flush()
    except KeyboardInterrupt:
        pass
    finally:
        if halted_by_us:
            j.JLINKARM_Go()
        j.JLINKARM_Close()
        sys.stderr.write("\n[rtt_read] closed (target keeps running)\n")


if __name__ == "__main__":
    main()
