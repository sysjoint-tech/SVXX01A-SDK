#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""SV4401A/SV6301A SDK build and debugging tool for Windows and Linux.

Commands:
  build     Build a loadable ELF from a C file or source directory.
  examples  Build all applications under examples/.
  debug     Build app_debug.elf with -O0 -g and template MSH logging, then look up addresses.
  query     Look up addresses in the existing app_debug.elf without rebuilding.

Required toolchain: xPack GNU Arm Embedded GCC v10.3.1-2.3 (GCC 10.3.1,
newlib 4.1.0, target arm-none-eabi). Use --gcc, ARM_GCC_DIR or PATH.

Requires Python 3.7 or later. Uses only the standard library.
"""

import argparse
import locale
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

MIN_PY = (3, 7)

SDK_ROOT = Path(os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")))
INC_ROOT = SDK_ROOT / "include"

TOOLCHAIN_NAME = "xPack GNU Arm Embedded GCC v10.3.1-2.3"
TOOLCHAIN_REQUIRED = "GCC 10.3.1 20210824, newlib 4.1.0, target arm-none-eabi"
TOOLCHAIN_RELEASE_PAGE = "https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack/releases/tag/v10.3.1-2.3"
TOOLCHAIN_ZIP = "https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack/releases/download/v10.3.1-2.3/xpack-arm-none-eabi-gcc-10.3.1-2.3-win32-x64.zip"
TOOLCHAIN_SHA256 = "169744f784fb04ae10c60bc6a2cd69cff93cff0bf5657e9333776036f347f9c4"

SYMBOL_OFFSET_HINT = "If the crash report shows PC=symbol+offset, enter symbol+offset directly (e.g. main+0x30)."

ADDRESS_HELP = """Use ELF-relative addresses for numeric input (e.g. 0x00000220).
  ELF-relative address = runtime address from the crash report - load base
  Find the base in '[elf] load ok: ... base=0x...' or 'module=... base=0x...' in the crash report.
For PC=symbol+offset, enter the expression directly (e.g. main+0x30 or on_key+48).
A module offset (e.g. module+0x30) equals the runtime address minus the base. It matches the ELF-relative address when vstart=0.
The Thumb bit is ignored. The lr: prefix subtracts 4 only from raw addresses. Reported symbol and module offsets are already adjusted.
arm-none-eabi-addr2line -f -C -i reports function names and source locations, including inline frames.

Interactive mode: enter an address to look it up. Press Enter on an empty line or type q or exit to quit.
"""


class SdkError(Exception):
    """SDK tool error with a process exit code."""

    def __init__(self, message, code=1):
        super().__init__(message)
        self.code = code


def _configure_streams():
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(errors="replace")
        except Exception:
            pass


def decode(data):
    """Decode tool output as strict UTF-8, falling back to the local encoding."""
    if data is None:
        return ""
    if isinstance(data, str):
        return data
    try:
        return data.decode("utf-8")
    except UnicodeDecodeError:
        return data.decode(locale.getpreferredencoding(False), errors="replace")


def run_capture(cmd, stdin_text=None):
    """Convert command arguments to strings, run the command and capture its output."""
    args = [str(c) for c in cmd]
    data = stdin_text.encode("utf-8") if stdin_text is not None else None
    return subprocess.run(args, input=data, stdout=subprocess.PIPE, stderr=subprocess.PIPE)


def run_stream(cmd):
    """Stream compiler and linker diagnostics directly to the terminal."""
    args = [str(c) for c in cmd]
    return subprocess.run(args)


def tool_filename(base):
    return base + ".exe" if os.name == "nt" else base


def find_tool(bin_dir, base):
    for name in (tool_filename(base), base, base + ".exe"):
        cand = Path(bin_dir) / name
        if cand.is_file():
            return cand
    return None


def resolve_gcc(given):
    if given:
        path = Path(given)
        if not path.is_file():
            raise SdkError("arm-none-eabi-gcc not found: " + given, 2)
        return Path(os.path.abspath(str(path)))

    env = os.environ.get("ARM_GCC_DIR", "")
    if env:
        for name in (tool_filename("arm-none-eabi-gcc"), "arm-none-eabi-gcc", "arm-none-eabi-gcc.exe"):
            cand = Path(env) / "bin" / name
            if cand.is_file():
                return Path(os.path.abspath(str(cand)))

    for name in ("arm-none-eabi-gcc", "arm-none-eabi-gcc.exe"):
        found = shutil.which(name)
        if found:
            return Path(os.path.abspath(found))

    raise SdkError(
        "arm-none-eabi-gcc not found. Install " + TOOLCHAIN_NAME
        + " and add its bin directory to PATH, set ARM_GCC_DIR to the toolchain root"
        + " (containing bin/" + tool_filename("arm-none-eabi-gcc") + "),"
        + " or pass the full compiler path with --gcc.",
        2,
    )


def check_toolchain(gcc):
    """Raise an error if the toolchain does not match the required versions."""
    target = decode(run_capture([gcc, "-dumpmachine"]).stdout).strip()
    full_ver = decode(run_capture([gcc, "-dumpfullversion", "-dumpversion"]).stdout).strip()
    version_out = decode(run_capture([gcc, "--version"]).stdout).splitlines()
    banner = version_out[0].strip() if version_out else ""
    newlib = decode(run_capture([gcc, "-E", "-dM", "-x", "c", "-"], "#include <newlib.h>\n").stdout)

    ok_target = target == "arm-none-eabi"
    ok_ver = (
        full_ver == "10.3.1"
        and re.search("xPack GNU Arm Embedded GCC", banner, re.IGNORECASE) is not None
        and re.search(r"10\.3\.1 20210824 \(release\)", banner) is not None
    )
    ok_newlib = re.search(r'_NEWLIB_VERSION\s+"4\.1\.0"', newlib) is not None

    if not (ok_target and ok_ver and ok_newlib):
        raise SdkError(
            "Toolchain version contract mismatch:\n"
            "  Required: " + TOOLCHAIN_NAME + " (" + TOOLCHAIN_REQUIRED + ")\n"
            "  Found:    " + str(gcc) + "\n"
            "            banner: " + banner + "\n"
            "            dumpfullversion: " + full_ver + ", target: " + target + "\n"
            "  Do NOT upgrade the toolchain yourself. Use the pinned distribution:\n"
            "    Release page: " + TOOLCHAIN_RELEASE_PAGE + "\n"
            "    Download zip: " + TOOLCHAIN_ZIP + "\n"
            "    Zip SHA256  : " + TOOLCHAIN_SHA256 + "\n"
            "  If multiple versions are installed, pass --gcc \"<pinned toolchain>/bin/"
            + tool_filename("arm-none-eabi-gcc") + "\" explicitly.",
            2,
        )
    print("Toolchain contract OK: " + TOOLCHAIN_NAME + " (GCC " + full_ver + ", newlib 4.1.0) -> " + str(gcc))


def _dedupe(paths):
    seen = set()
    out = []
    for p in paths:
        key = os.path.normcase(str(p))
        if key not in seen:
            seen.add(key)
            out.append(p)
    return out


def sdk_include_dirs():
    """Return sorted directories containing headers under include/, excluding both sys directories.

    This prevents headers such as sys/time.h from shadowing standard headers such as <time.h>.
    """
    excluded = {
        os.path.normcase(os.path.abspath(str(INC_ROOT / "os" / "rt-thread" / "sys"))),
        os.path.normcase(os.path.abspath(str(INC_ROOT / "rt-thread" / "include" / "sys"))),
    }
    dirs = set()
    for p in INC_ROOT.rglob("*"):
        if p.is_file() and p.suffix == ".h":
            parent = p.parent
            if os.path.normcase(os.path.abspath(str(parent))) not in excluded:
                dirs.add(parent)
    return sorted(dirs, key=str)


def collect_sources(source):
    src = Path(source)
    if not src.exists():
        raise SdkError(
            "Source file or directory not found: " + source + ". Relative paths are resolved from " + os.getcwd()
            + ". Run the command from UserSDK or provide an absolute path."
        )
    src = Path(os.path.abspath(str(src)))

    if src.is_dir():
        files = sorted((p for p in src.rglob("*") if p.is_file() and p.suffix == ".c"), key=str)
        app_name = src.name
        header_dirs = {p.parent for p in src.rglob("*") if p.is_file() and p.suffix == ".h"}
        user_inc_dirs = sorted({src} | header_dirs, key=str)
    else:
        files = [src]
        app_name = src.stem
        user_inc_dirs = []

    if not files:
        raise SdkError(
            "No .c files found in " + str(src)
            + ". Place your application sources (.c and .h files) in this directory."
        )
    return files, app_name, user_inc_dirs


def build_app(source, output, gcc, extra_cflags, keep_objects, skip_toolchain_check):
    """Build and link an application. Return (output path, source count, size in bytes)."""
    if not INC_ROOT.is_dir():
        raise SdkError("SDK include directory not found: " + str(INC_ROOT))

    gcc = resolve_gcc(gcc)
    bin_dir = gcc.parent
    if not skip_toolchain_check:
        check_toolchain(gcc)

    files, app_name, user_inc_dirs = collect_sources(source)

    if output:
        out_file = Path(os.path.abspath(output))
    else:
        out_file = SDK_ROOT / "out" / (app_name + ".elf")
    out_file.parent.mkdir(parents=True, exist_ok=True)

    obj_dir = Path(tempfile.gettempdir()) / ("vna_sdk_" + app_name + "_" + str(os.getpid()))
    if obj_dir.exists():
        shutil.rmtree(obj_dir, ignore_errors=True)
    obj_dir.mkdir(parents=True, exist_ok=True)

    inc_dirs = _dedupe(user_inc_dirs + [INC_ROOT] + sdk_include_dirs())

    cflags = [
        "-mcpu=arm926ej-s", "-marm", "-mfloat-abi=soft", "-mlittle-endian",
        "-O2", "-DNDEBUG",
        "-DLV_CONF_INCLUDE_SIMPLE", "-DPIKA_CONFIG_ENABLE", "-DPIKA_SCRIPT_ENABLE",
        "-fno-common", "-fno-pic", "-fno-pie",
        "-fno-unwind-tables", "-fno-asynchronous-unwind-tables",
        "-std=gnu99", "-include", str(INC_ROOT / "gcc_compat.h"),
    ]
    for d in inc_dirs:
        cflags += ["-I", str(d)]
    sdk_str = str(SDK_ROOT)
    cflags.append("-fdebug-prefix-map=" + sdk_str + "=.")
    if sdk_str.lower() != sdk_str:
        cflags.append("-fdebug-prefix-map=" + sdk_str.lower() + "=.")
    cflags += list(extra_cflags)

    try:
        objs = []
        for idx, src in enumerate(files):
            obj = obj_dir / ("{0:02d}_{1}.o".format(idx, src.stem))
            proc = run_stream([gcc] + cflags + ["-c", str(src), "-o", str(obj)])
            if proc.returncode != 0:
                raise SdkError("Compile failed (exit " + str(proc.returncode) + "): " + str(src))
            objs.append(obj)

        nm = find_tool(bin_dir, "arm-none-eabi-nm")
        if nm is None:
            raise SdkError("arm-none-eabi-nm not found in the compiler directory: " + str(bin_dir))

        defined = run_capture([nm, "--defined-only", "--extern-only"] + objs)
        if defined.returncode != 0:
            raise SdkError("Cannot read application symbols")
        lines = decode(defined.stdout).splitlines()
        if any(re.search(r"\sT\s+main$", line) for line in lines):
            entry = "main"
        elif any(re.search(r"\sT\s+module_init$", line) for line in lines):
            entry = "module_init"
        else:
            raise SdkError("Missing application entry: main or module_init")

        # Match e_entry to the entry point the ELF loader resolves by name.
        link_args = ["-mcpu=arm926ej-s", "-marm", "-mfloat-abi=soft", "-mlittle-endian"]
        link_args += [str(o) for o in objs]
        link_args += ["-nostartfiles", "-shared", "-Wl,-e," + entry, "-o", str(out_file)]
        proc = run_stream([gcc] + link_args)
        if proc.returncode != 0:
            raise SdkError("Link failed (exit " + str(proc.returncode) + ")")
    except SdkError:
        if not keep_objects:
            shutil.rmtree(obj_dir, ignore_errors=True)
        raise

    size = out_file.stat().st_size
    print("Built: " + str(out_file))
    print("Sources: " + str(len(files)) + "  Size: " + str(size) + " bytes")

    if keep_objects:
        print("Objects kept in: " + str(obj_dir))
    else:
        shutil.rmtree(obj_dir, ignore_errors=True)
    return out_file, len(files), size


def cmd_build(args):
    build_app(
        source=args.source,
        output=args.output,
        gcc=args.gcc,
        extra_cflags=args.extra_cflags,
        keep_objects=args.keep_objects,
        skip_toolchain_check=args.skip_toolchain_check,
    )
    return 0


def example_projects(examples_dir):
    """Each top-level C file or directory containing C sources builds one ELF."""
    projects = {}
    for path in sorted(examples_dir.iterdir(), key=lambda p: p.name):
        if path.name.startswith("."):
            continue
        if path.is_file() and path.suffix == ".c":
            name = path.stem
        elif path.is_dir() and any(p.is_file() and p.suffix == ".c" for p in path.rglob("*.c")):
            name = path.name
        else:
            continue
        key = os.path.normcase(name)
        if key in projects:
            other = projects[key][0]
            raise SdkError(f"Duplicate example output {name}.elf: {other.name} and {path.name}")
        projects[key] = (path, name)
    if not projects:
        raise SdkError("No C examples found in " + str(examples_dir))
    return list(projects.values())


def cmd_examples(args):
    examples_dir = SDK_ROOT / "examples"
    if not examples_dir.is_dir():
        raise SdkError("Examples directory not found: " + str(examples_dir))

    sources = example_projects(examples_dir)

    out_base = Path(os.path.abspath(args.output_root)) if args.output_root else SDK_ROOT / "out"
    total = len(sources)

    print("SDK: " + str(SDK_ROOT))
    print("Examples: " + str(total) + "  Output directory: " + str(out_base))

    for index, (src, name) in enumerate(sources, 1):
        print("[" + str(index) + "/" + str(total) + "] " + src.name)
        build_app(
            source=str(src),
            output=str(out_base / (name + ".elf")),
            gcc=args.gcc,
            extra_cflags=[],
            keep_objects=args.keep_objects,
            skip_toolchain_check=args.skip_toolchain_check,
        )

    print("Build complete. ELF files generated: " + str(total) + "  Output directory: " + str(out_base))
    return 0


def cmd_debug(args):
    out_file = SDK_ROOT / "app_debug.elf"
    build_app(
        source=str(SDK_ROOT / "app"),
        output=str(out_file),
        gcc=args.gcc,
        extra_cflags=["-O0", "-g", "-DAPP_DEBUG_LOG"],
        keep_objects=False,
        skip_toolchain_check=False,
    )
    print("Build succeeded: " + str(out_file))
    print("Put app_debug.elf and app_icon.bmp in a TF card folder such as /user/MyFirstApp/.")
    print("In App Manager, choose + Add ELF and select that folder.")
    if args.no_query:
        return 0
    return query_elf(out_file, args.addresses, args.gcc)


def cmd_query(args):
    return query_elf(SDK_ROOT / "app_debug.elf", args.addresses, args.gcc)


# ---------------------------------------------------------------------------
# Address lookup
# ---------------------------------------------------------------------------

def fmt_hex32(value):
    return "0x{0:08X}".format(value)


def parse_hex_u32(text):
    s = text.strip()
    if s[:2].lower() == "0x":
        s = s[2:]
    if not s or re.fullmatch(r"[0-9a-fA-F]+", s) is None:
        return None
    value = int(s, 16)
    return value if value <= 0xFFFFFFFF else None


def parse_offset_u32(text):
    s = text.strip()
    if not s:
        return None
    if s[:2].lower() == "0x":
        digits = s[2:]
        if not digits or re.fullmatch(r"[0-9a-fA-F]+", digits) is None:
            return None
        value = int(digits, 16)
    else:
        if re.fullmatch(r"[0-9]+", s) is None:
            return None
        value = int(s, 10)
    return value if value <= 0xFFFFFFFF else None


def elf_load_info(path):
    """Read the PT_LOAD segments of a little-endian ARM ELF32 file and return (vstart, mem_size)."""
    data = Path(path).read_bytes()
    if len(data) < 52:
        raise SdkError("File too small to be a valid ELF file.", 2)
    if data[0:4] != b"\x7fELF":
        raise SdkError("Invalid ELF file.", 2)
    if data[4] != 1 or data[5] != 1:
        raise SdkError("Expected a little-endian ELF32 file.", 2)
    machine = int.from_bytes(data[18:20], "little")
    if machine != 40:
        raise SdkError("Expected an ARM ELF file (e_machine=" + str(machine) + ").", 2)
    phoff = int.from_bytes(data[28:32], "little")
    phentsize = int.from_bytes(data[42:44], "little")
    phnum = int.from_bytes(data[44:46], "little")
    if phnum == 0 or phentsize < 32:
        raise SdkError("ELF file has no program headers.", 2)

    found = False
    vstart = 0
    vend = 0
    for i in range(phnum):
        off = phoff + i * phentsize
        if off + 32 > len(data):
            raise SdkError("ELF program header extends beyond the end of the file.", 2)
        p_type = int.from_bytes(data[off:off + 4], "little")
        if p_type != 1:
            continue
        p_vaddr = int.from_bytes(data[off + 8:off + 12], "little")
        p_memsz = int.from_bytes(data[off + 20:off + 24], "little")
        p_end = p_vaddr + p_memsz
        if not found:
            vstart, vend, found = p_vaddr, p_end, True
        elif p_end > vend:
            vend = p_end

    if not found:
        raise SdkError("ELF file has no PT_LOAD segments.", 2)
    if vend <= vstart:
        raise SdkError("Invalid ELF load segment size.", 2)
    return vstart, vend - vstart


def has_debug_sections(elf, readelf):
    if readelf is None:
        return None
    proc = run_capture([readelf, "-SW", str(elf)])
    if proc.returncode != 0:
        return None
    text = decode(proc.stdout)
    has_line = re.search(r"(?m)\]\s+\.debug_line\b", text) is not None
    has_info = re.search(r"(?m)\]\s+\.debug_info\b", text) is not None
    return has_line and has_info


def main_address(elf, nm):
    proc = run_capture([nm, str(elf)])
    if proc.returncode != 0:
        raise SdkError("arm-none-eabi-nm failed.", 2)
    for line in decode(proc.stdout).splitlines():
        m = re.match(r"^\s*([0-9a-fA-F]+)\s+[TtWw]\s+main\s*$", line)
        if m:
            return int(m.group(1), 16)
    return None


class QueryContext(object):
    def __init__(self, elf, addr2line, nm, vstart, mem_size):
        self.elf = elf
        self.addr2line = addr2line
        self.nm = nm
        self.vstart = vstart
        self.mem_size = mem_size
        self._symbols = None

    def symbols(self):
        if self._symbols is not None:
            return self._symbols
        if self.nm is None:
            raise SdkError("Cannot resolve symbol+offset. arm-none-eabi-nm is missing from the compiler directory.", 2)
        proc = run_capture([self.nm, str(self.elf)])
        if proc.returncode != 0:
            raise SdkError("arm-none-eabi-nm failed.", 2)
        table = {}
        for line in decode(proc.stdout).splitlines():
            m = re.match(r"^\s*([0-9a-fA-F]+)\s+([A-Za-z?])\s+(.+)$", line)
            if not m:
                continue
            addr = int(m.group(1), 16)
            sym_type = m.group(2)
            name = m.group(3).rstrip()
            if not name:
                continue
            if name in table:
                old_global = table[name][1] in ("T", "W")
                new_global = sym_type in ("T", "W")
                if new_global and not old_global:
                    table[name] = (addr, sym_type)
            else:
                table[name] = (addr, sym_type)
        self._symbols = table
        return table


def _invalid(label, detail, hint_line="  [No match] Invalid address."):
    print(label + ": " + detail)
    print(hint_line)
    print("  " + SYMBOL_OFFSET_HINT)


def query_one(token, label, ctx):
    if token == "":
        _invalid(label, "Address cannot be empty.")
        return

    is_lr = False
    parse_text = token
    m = re.match(r"^(?i:lr)[:=](.+)$", parse_text)
    if m:
        is_lr = True
        parse_text = m.group(1).strip()
        if parse_text == "":
            _invalid(label, "Missing address after lr:.")
            return

    notes = []
    plain = parse_hex_u32(parse_text)
    if plain is not None:
        raw = plain
    else:
        plus_idx = parse_text.find("+")
        if plus_idx < 0:
            _invalid(label, "Invalid address. Enter an ELF-relative address (0x00000220) or symbol+offset (main+0x30).")
            return
        sym = parse_text[:plus_idx]
        off_text = parse_text[plus_idx + 1:]
        if sym == "":
            _invalid(label, "Missing symbol name. Example: main+0x30.")
            return
        offset = parse_offset_u32(off_text)
        if offset is None:
            _invalid(label, "Invalid offset. Use hexadecimal or decimal (e.g. main+0x30 or main+48).")
            return

        if sym == "module":
            if ctx.vstart == 0:
                raw = offset
                notes.append("interpreting module+0x{0:X} as an ELF-relative address (vstart=0)".format(offset))
            else:
                print(label + ": module+offset requires conversion because this ELF has vstart=" + fmt_hex32(ctx.vstart) + ".")
                print("  ELF-relative address = module offset + vstart = module offset + " + fmt_hex32(ctx.vstart) + ".")
                print("  " + SYMBOL_OFFSET_HINT)
                return
        else:
            try:
                table = ctx.symbols()
            except SdkError as exc:
                print(label + ": " + str(exc))
                print("  [No match] Cannot resolve symbol+offset.")
                print("  " + SYMBOL_OFFSET_HINT)
                return
            if sym not in table:
                print(label + ": Symbol not found in the symbol table: " + sym + ".")
                print("  [No match] Unknown symbol: " + sym + ".")
                print("  " + SYMBOL_OFFSET_HINT)
                return
            sym_addr = table[sym][0]
            total = sym_addr + offset
            if total > 0xFFFFFFFF:
                _invalid(label, "Address of " + sym + " plus offset exceeds the 32-bit range.")
                return
            raw = total
            notes.append("{0}(0x{1:08X})+0x{2:X}".format(sym, sym_addr, offset))

    work = raw
    if is_lr and "+" not in parse_text:
        if work >= 4:
            work -= 4
        notes.append("subtracted 4 from lr per firmware convention")

    if work & 1:
        work &= 0xFFFFFFFE
        notes.append("ignored the Thumb bit")

    elf_start = ctx.vstart
    elf_end = ctx.vstart + ctx.mem_size
    if work < elf_start or work >= elf_end:
        print(label + ": Address outside the application range.")
        print("  Valid ELF-relative range: [" + fmt_hex32(elf_start) + ", " + fmt_hex32(elf_end) + ").")
        print("  ELF-relative address = runtime address from the crash report - base from the load log.")
        print("  " + SYMBOL_OFFSET_HINT)
        return

    detail = "ELF-relative address " + fmt_hex32(work)
    if notes:
        detail += " (" + ", ".join(notes) + ")"
    print(label + ": " + detail)

    proc = run_capture([ctx.addr2line, "-f", "-C", "-i", "-e", str(ctx.elf), "0x{0:x}".format(work)])
    if proc.returncode != 0:
        print("  [No match] arm-none-eabi-addr2line failed (exit code " + str(proc.returncode) + ").")
        err = decode(proc.stderr).strip()
        if err:
            print("  Error: " + err)
        print("  " + SYMBOL_OFFSET_HINT)
        return

    lines = [line.strip() for line in decode(proc.stdout).splitlines() if line.strip()]
    frames = [(lines[j], lines[j + 1]) for j in range(0, len(lines) - 1, 2)]

    shown = 0
    for func, loc in frames:
        func_missing = func == "??"
        location = re.sub(r"^(\./)+", "", loc.replace("\\", "/"))
        loc_missing = (
            re.match(r"^\?\?:[0-9]+(\s.*)?$", loc) is not None
            or re.search(r":0(\s.*)?$", loc) is not None
        )
        if func_missing and loc_missing:
            continue
        suffix = " (source line unavailable)" if loc_missing else ""
        if shown == 0:
            print("  #0 Function: " + func)
        else:
            print("  #{0} Inline caller: {1}".format(shown, func))
        print("     Source: " + location + suffix)
        shown += 1

    if shown == 0:
        print("  [No match] Address within the loaded application but no function or source line found. The address may refer to data or lack debug information.")
        print("  " + SYMBOL_OFFSET_HINT)
    elif shown > 1:
        print("  (Inline frames shown innermost first with -i)")


def _strip_bom(token):
    while token and token[0] == "\ufeff":
        token = token[1:].strip()
    return token


def query_elf(elf, addresses, gcc_arg):
    elf = Path(elf)
    if not elf.is_file():
        print("[Query] app_debug.elf not found: " + str(elf))
        print("Run sdk.py debug to generate app_debug.elf before looking up addresses.")
        return 2

    try:
        gcc = resolve_gcc(gcc_arg)
    except SdkError as exc:
        print("[Error] " + str(exc))
        return 2

    bin_dir = gcc.parent
    addr2line = find_tool(bin_dir, "arm-none-eabi-addr2line")
    if addr2line is None:
        print("[Error] arm-none-eabi-addr2line not found in the compiler directory: " + str(bin_dir))
        return 2
    nm = find_tool(bin_dir, "arm-none-eabi-nm")
    readelf = find_tool(bin_dir, "arm-none-eabi-readelf")

    try:
        vstart, mem_size = elf_load_info(elf)
    except SdkError as exc:
        print("[Error] Cannot parse app_debug.elf: " + str(exc))
        return 2

    try:
        debug_ok = has_debug_sections(elf, readelf)
    except Exception:
        debug_ok = None
    if debug_ok is False:
        print("[Error] Cannot look up source lines. app_debug.elf lacks debug information (.debug_line/.debug_info).")
        print("Run sdk.py debug to rebuild with -O0 -g, then try again.")
        return 2

    ctx = QueryContext(elf, addr2line, nm, vstart, mem_size)

    if not addresses:
        if nm is None:
            print("[Error] arm-none-eabi-nm not found in the compiler directory: " + str(bin_dir))
            return 2
        try:
            addr = main_address(elf, nm)
        except SdkError as exc:
            print("[Error] " + str(exc))
            return 2
        if addr is None:
            print("[Error] Symbol main not found in app_debug.elf: " + str(elf))
            return 2
        print("ELF-relative address of main: " + fmt_hex32(addr))
        print("ELF-relative address = runtime address from the crash report - base from the load log.")
        print("For PC=symbol+offset, enter main+0x30 directly. Other examples: module+0x30, main+48, lr:main+0x30.")
        print("Enter an address (0x..., symbol+offset, lr:... or a Thumb address). Press Enter on an empty line or type q or exit to quit.")
        print("")
        while True:
            sys.stdout.write("addr> ")
            sys.stdout.flush()
            line = sys.stdin.readline()
            if line == "":
                if not sys.stdin.isatty():
                    print()
                break
            if not sys.stdin.isatty():
                print()
            token = _strip_bom(line.strip())
            if token == "" or token.lower() in ("q", "exit"):
                break
            query_one(token, "Address " + token, ctx)
            print("")
        return 0

    print("Query mode: ELF-relative addresses (vstart=" + fmt_hex32(vstart)
          + ", valid range [" + fmt_hex32(vstart) + ", " + fmt_hex32(vstart + mem_size) + "))")
    total = len(addresses)
    for idx, raw_token in enumerate(addresses):
        token = _strip_bom(raw_token.strip() if raw_token else "")
        query_one(token, "[{0}/{1}] {2}".format(idx + 1, total, token), ctx)
    return 0


# ---------------------------------------------------------------------------
# Command-line interface
# ---------------------------------------------------------------------------

def build_parser():
    parser = argparse.ArgumentParser(
        prog="sdk.py",
        description="SV4401A/SV6301A SDK build and debugging tool for Windows and Linux",
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    sub = parser.add_subparsers(dest="command", metavar="<command>")

    p_build = sub.add_parser("build", help="Build a single C file or a source directory")
    p_build.add_argument("source", help="A .c file or a directory to search recursively for .c files")
    p_build.add_argument("--output", default="", help="ELF output path (default: out/<name>.elf under the SDK root)")
    p_build.add_argument("--gcc", default="", help="Full path to arm-none-eabi-gcc")
    p_build.add_argument("--extra-cflags", action="append", default=[], metavar="FLAG",
                         help="Add a compiler flag. Repeat as needed. Use --extra-cflags=-O0 for flags starting with a dash.")
    p_build.add_argument("--keep-objects", action="store_true", help="Keep intermediate .o files and print the temporary directory path")
    p_build.add_argument("--skip-toolchain-check", action="store_true",
                         help="Skip toolchain version checks for troubleshooting only")
    p_build.set_defaults(func=cmd_build)

    p_examples = sub.add_parser("examples", help="Build each C file and project directory under examples/")
    p_examples.add_argument("--output-root", default="", help="Output directory (default: out/ under the SDK root)")
    p_examples.add_argument("--gcc", default="", help="Full path to arm-none-eabi-gcc")
    p_examples.add_argument("--keep-objects", action="store_true", help="Keep intermediate .o files")
    p_examples.add_argument("--skip-toolchain-check", action="store_true", help="Skip toolchain version checks")
    p_examples.set_defaults(func=cmd_examples)

    p_debug = sub.add_parser(
        "debug",
        help="Build app_debug.elf with -O0 -g and template MSH logging, then look up addresses",
        epilog=ADDRESS_HELP,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    p_debug.add_argument("addresses", nargs="*", help="Addresses to look up. Omit for interactive mode.")
    p_debug.add_argument("--gcc", default="", help="Full path to arm-none-eabi-gcc")
    p_debug.add_argument("--no-query", action="store_true", help="Build only, without looking up addresses")
    p_debug.set_defaults(func=cmd_debug)

    p_query = sub.add_parser(
        "query",
        help="Look up addresses in the existing app_debug.elf without rebuilding",
        epilog=ADDRESS_HELP,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    p_query.add_argument("addresses", nargs="*", help="Addresses to look up. Omit for interactive mode.")
    p_query.add_argument("--gcc", default="", help="Full path to arm-none-eabi-gcc")
    p_query.set_defaults(func=cmd_query)

    return parser


def main(argv=None):
    _configure_streams()
    if sys.version_info < MIN_PY:
        print("Python " + ".".join(str(v) for v in MIN_PY) + " or later is required.")
        return 2

    parser = build_parser()
    args = parser.parse_args(argv)
    if not getattr(args, "command", None):
        parser.print_help()
        return 2

    try:
        return args.func(args)
    except SdkError as exc:
        print(str(exc), file=sys.stderr)
        return exc.code
    except KeyboardInterrupt:
        return 130


if __name__ == "__main__":
    sys.exit(main())
