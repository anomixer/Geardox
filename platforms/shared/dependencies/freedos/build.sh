#!/bin/bash

# Builds the files of the FreeDOS disk and its boot sectors from the unmodified packages, and writes freedos.cpp
# Needs Python, NASM and UPX

set -e

PYTHON=${PYTHON:-python3}
NASM=${NASM:-nasm}
UPX=${UPX:-upx}

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
WORK_DIR=$(mktemp -d)
trap 'rm -rf "$WORK_DIR"' EXIT

"$PYTHON" - "$SCRIPT_DIR" "$WORK_DIR" "$NASM" "$UPX" << 'PYTHON_EOF'
import hashlib
import io
import os
import re
import struct
import subprocess
import sys
import zipfile

script_dir, work_dir, nasm, upx = sys.argv[1:5]
packages = os.path.join(script_dir, "packages")

KERNEL = "kernel"
FDISK = "fdisk"
BIN = "FREEDOS/BIN/"
FIXED_DATE = (2025, 4, 5, 12, 0, 0)
OEM_NAME = b"FRDOS5.1"
VERSION = "FreeDOS 1.4, kernel 2043, FreeCOM 0.86a"

FILES = [
    (KERNEL, "SYS.COM", BIN + "SYS.COM"),
    (KERNEL, "COUNTRY.SYS", BIN + "COUNTRY.SYS"),
    ("attrib", "ATTRIB.COM", BIN + "ATTRIB.COM"),
    ("chkdsk", "CHKDSK.EXE", BIN + "CHKDSK.EXE"),
    ("choice", "CHOICE.EXE", BIN + "CHOICE.EXE"),
    ("ctmouse", "CTMOUSE.EXE", BIN + "CTMOUSE.EXE"),
    ("deltree", "DELTREE.COM", BIN + "DELTREE.COM"),
    ("diskcopy", "DISKCOPY.EXE", BIN + "DISKCOPY.EXE"),
    ("edit", "EDIT.EXE", BIN + "EDIT.EXE"),
    ("edit", "EDIT.HLP", BIN + "EDIT.HLP"),
    (FDISK, "FDISK.EXE", BIN + "FDISK.EXE"),
    (FDISK, "FDISK.INI", BIN + "FDISK.INI"),
    ("find", "FIND.COM", BIN + "FIND.COM"),
    ("format", "FORMAT.EXE", BIN + "FORMAT.EXE"),
    ("himemx", "HIMEMX.EXE", BIN + "HIMEMX.EXE"),
    ("jemm", "JEMMEX.EXE", BIN + "JEMMEX.EXE"),
    ("jemm", "JEMM386.EXE", BIN + "JEMM386.EXE"),
    ("keyb", "KEYB.EXE", BIN + "KEYB.EXE"),
    ("keyb_lay", "KEYBOARD.SYS", BIN + "KEYBOARD.SYS"),
    ("label", "LABEL.EXE", BIN + "LABEL.EXE"),
    ("lbacache", "LBACACHE.COM", BIN + "LBACACHE.COM"),
    ("mem", "MEM.EXE", BIN + "MEM.EXE"),
    ("mkeyb", "MKEYB.EXE", BIN + "MKEYB.EXE"),
    ("mode", "MODE.COM", BIN + "MODE.COM"),
    ("more", "MORE.EXE", BIN + "MORE.EXE"),
    ("move", "MOVE.EXE", BIN + "MOVE.EXE"),
    ("shsucdx", "SHSUCDX.COM", BIN + "SHSUCDX.COM"),
    ("sort", "SORT.EXE", BIN + "SORT.EXE"),
    ("tree", "TREE.COM", BIN + "TREE.COM"),
    ("udvd2", "UDVD2.SYS", BIN + "UDVD2.SYS"),
    ("xcopy", "XCOPY.EXE", BIN + "XCOPY.EXE"),
    ("crynwr", "DRIVERS/CRYNWR/NE2000.COM", BIN + "NE2000.COM"),
]

def check_packages():
    for line in open(os.path.join(script_dir, "packages.sha256")):
        expected, name = line.split()
        name = name.lstrip("*")
        digest = hashlib.sha256(open(os.path.join(packages, name), "rb").read()).hexdigest()

        if digest != expected:
            sys.exit("%s doesn't match packages.sha256" % name)

def read_member(package, name):
    with zipfile.ZipFile(os.path.join(packages, package + ".zip")) as archive:
        for member in archive.namelist():
            if (member.upper() == "BIN/" + name) or (member.upper() == name):
                return archive.read(member)

    sys.exit("%s has no %s" % (package, name))

def read_license(package, name):
    with zipfile.ZipFile(os.path.join(packages, package + ".zip")) as archive:
        for member in archive.namelist():
            if member.upper() == name:
                return archive.read(member)

    sys.exit("%s has no %s" % (package, name))

def read_sources(package):
    with zipfile.ZipFile(os.path.join(packages, package + ".zip")) as archive:
        for member in archive.namelist():
            if member.upper().endswith("SOURCES.ZIP"):
                return zipfile.ZipFile(io.BytesIO(archive.read(member)))

    sys.exit("%s has no sources" % package)

def assemble(source, output, defines=()):
    command = [nasm, "-f", "bin"] + list(defines)
    command += ["-I", os.path.dirname(source) + "/", source, "-o", output]
    subprocess.check_call(command)
    return open(output, "rb").read()

def boot_sector():
    read_sources(KERNEL).extractall(os.path.join(work_dir, "kernel"))
    source = os.path.join(work_dir, "kernel", "boot", "boot.asm")
    sector = bytearray(assemble(source, os.path.join(work_dir, "boot.bin"), ["-dISFAT16"]))
    sector[3:11] = OEM_NAME
    return bytes(sector)

def master_boot_record():
    read_sources(FDISK).extract("BOOTNORM.ASM", os.path.join(work_dir, "fdisk"))
    return assemble(os.path.join(work_dir, "fdisk", "BOOTNORM.ASM"), os.path.join(work_dir, "mbr.bin"))

def add(archive, name, data):
    entry = zipfile.ZipInfo(name, FIXED_DATE)
    entry.compress_type = zipfile.ZIP_DEFLATED
    entry.create_system = 0
    archive.writestr(entry, data, compresslevel=9)

def text_file(name):
    data = open(os.path.join(script_dir, name), "rb").read().replace(b"\r\n", b"\n")
    return data.replace(b"\n", b"\r\n")

def upx_exe(data, ss, sp):
    size = len(data) + 32
    header = struct.pack("<2s13H", b"MZ", size % 512, (size + 511) // 512, 0, 2, 0x1000, 0xFFFF, ss, sp, 0, 0, 0,
                         0x1C, 0)
    return header.ljust(32, b"\0") + data

def run_upx(data, options):
    source = os.path.join(work_dir, "upx_in.exe")
    output = os.path.join(work_dir, "upx_out.exe")
    open(source, "wb").write(data)

    if os.path.exists(output):
        os.remove(output)

    subprocess.check_call([upx, "-q"] + options + [source, "-o", output], stdout=subprocess.DEVNULL)
    return open(output, "rb").read()

def kernel_without_messages():
    data = read_member(KERNEL, "KERNL386.SYS")
    config, packed, trailer = data[:32], data[32:-34], bytearray(data[-34:])
    ss, sp = struct.unpack_from("<H", trailer, 23)[0], struct.unpack_from("<H", trailer, 28)[0]
    image = bytearray(run_upx(upx_exe(packed, ss, sp), ["-d"]))

    if config[2:8] != b"CONFIG" or struct.unpack_from("<H", config, 8)[0] < 2 or config[11] != 1:
        sys.exit("KERNL386.SYS has no SHOWDRIVEASSIGNMENT to turn off")

    for message, what in ((b"\r%SKernel compatibility %d.%d", "sign-on"),
        (b"Kernel: allocated %d Diskbuffers = %u Bytes in HMA\n", "HMA buffers message")):
        at = image.find(message)

        if at < 0 or image.count(message) != 1:
            sys.exit("KERNL386.SYS has no %s to remove" % what)

        image[at] = 0

    kernel_ip, kernel_cs = struct.unpack_from("<2H", image, 20)
    exe = run_upx(bytes(image), ["--8086", "--best", "--no-reloc"])
    magic, extra, pages, relocs, header_size = struct.unpack_from("<2s4H", exe)
    ss, sp, checksum, ip, cs = struct.unpack_from("<5H", exe, 14)

    if relocs or ip or cs:
        sys.exit("UPX made a kernel the CONFIG block can't start")

    size = pages * 512 - (512 - extra if extra else 0)
    packed = exe[header_size * 16:size]
    relative_jump = b"\x81\xC5" + struct.pack("<H", kernel_cs) + b"\x55\xB8" + struct.pack("<H", kernel_ip) + b"\x50\xCB"

    if packed.count(relative_jump) != 1:
        sys.exit("UPX made a kernel with no jump to %04X:%04X" % (kernel_cs, kernel_ip))

    absolute_jump = b"\xEA" + struct.pack("<2H", kernel_ip, kernel_cs) + b"\x90" * 5
    packed = packed.replace(relative_jump, absolute_jump)
    config = config[:11] + b"\x00" + config[12:0x1E] + struct.pack("<H", len(packed))
    struct.pack_into("<H", trailer, 1, len(packed) + 0x20)
    struct.pack_into("<H", trailer, 23, ss)
    struct.pack_into("<H", trailer, 28, sp)
    return config + packed + bytes(trailer)

def command_without_title():
    data = read_member("freecom", "COMMAND.COM")

    if data.count(b"\x00TITLE\x00") != 1:
        sys.exit("COMMAND.COM has no TITLE command to remove")

    return data.replace(b"\x00TITLE\x00", b"\x00\x01ITLE\x00")

def jemm_keeping_dx(name):
    data = read_member("jemm", name)
    pattern = re.compile(rb"(\x3c\x01\x0f\x87....\x0f\xb6\x0d....\x66\x89\x4d\x18)\x3c\x01\x74\x28\xe3\x26"
        rb"(\x0f\xb7\x75\x3c\xc1\xe6\x04\x0f\xb7\xff\x03\xfe\xb4\x00)\xe8\x16\x00\x00\x00"
        rb"(\x0f\xb6\xd0\xb4\x00\xc1\xe0\x10\x8a\xa2....\xb0\x00\xab\xe2\xe8)(\xb4\x00\xc3\x51)", re.S)
    found = pattern.findall(data)

    if len(found) != 1:
        sys.exit("%s has no EMS function 58h code to patch" % name)

    return pattern.sub(lambda m: m.group(1) + b"\x74\x2a\xe3\x28\x52" + m.group(2) + b"\xe8\x17\x00\x00\x00" +
        m.group(3) + b"\x5a" + m.group(4), data)

def jemm_vcpi_entry(name, data):
    data = bytearray(data)

    def find(pattern, what):
        found = [match.start() for match in re.finditer(pattern, bytes(data), re.S)]

        if len(found) != 1:
            sys.exit("%s has no %s to patch" % (name, what))

        return found[0]

    def near(at, target):
        return struct.pack("<i", target - (at + 6))

    entry = find(rb"\x66\x3d\x0c\xde\x74.\x66\x3d\x03\xde\x72.\x66\x3d\x05\xde\x77.", "VCPI protected-mode entry")
    result = find(rb"\xc7\x45\x10....\xb4\x00\xc3", "VCPI entry offset")
    copy = find(rb"\x0f\xb7\xf6\x03\xfe\xbe....\xa5\xa5\xa5\xa5"
        rb"\x0f\xb7\x75\x3c\x0f\xb7\x7d\x00\xc1\xe6\x04\x03\xfe\xbe....\xb9", "VCPI descriptor copy") + 5
    entry_linear = struct.unpack_from("<I", data, result + 3)[0]
    delta = entry_linear - entry
    switch = entry_linear + 6 + struct.unpack_from("<b", data, entry + 5)[0]
    invalid = entry_linear + 12 + struct.unpack_from("<b", data, entry + 11)[0]
    mapped = struct.unpack_from("<I", data, copy + 28)[0] // 4 * 0x1000
    flat = struct.unpack_from("<I", data, copy + 1)[0]
    gdt = flat - 8
    limits = [find(re.escape(b"\xff\x01" + struct.pack("<I", gdt)), "GDT limit"),
        find(rb"\x66\xc7\x43.\xff\x01\xc7\x43." + re.escape(struct.pack("<I", gdt)), "EMX GDT limit") + 4,
        find(rb"\x66\x50\x68\xff\x01\xfa\x0f\x01\x56\xfa", "startup GDT limit") + 3]
    tail = gdt + 0x180
    stub = tail + 0x23
    resume = stub + 43
    base = entry_linear & 0xFFFF0000
    descriptors = bytes(data[flat - delta:flat - delta + 16])

    if (descriptors != b"\xff\xff\x00\x00\x00\x9a\xcf\x00\xff\xff\x00\x00\x00\x92\xcf\x00" or
        bytes(data[tail - delta:tail - delta + 128]) != bytes(128) or tail + 128 > mapped or stub - base > 0xFFFF or
        invalid != entry_linear + 18 + struct.unpack_from("<b", data, entry + 17)[0] or
        bytes(data[invalid - delta:invalid - delta + 3]) != b"\xb4\x8f\xcb" or
        bytes(data[switch - delta:switch - delta + 2]) != b"\xfa\xa1"):
        sys.exit("%s has no free GDT tail for the VCPI entry" % name)

    alias = struct.pack("<HHBBBB", 0xFFFF, base & 0xFFFF, (base >> 16) & 0xFF, 0x9A, 0xCF, base >> 24)
    code = (alias + descriptors +
        b"\xbe" + struct.pack("<I", tail) + b"\x6a\x06\x59\xf3\xa5\xc3" +
        b"\x66\x3d\x0c\xde\x0f\x84" + near(stub + 4, switch) +
        b"\x66\x3d\x03\xde\x0f\x82" + near(stub + 14, invalid) +
        b"\x66\x3d\x05\xde\x0f\x87" + near(stub + 24, invalid) +
        b"\x50\x8c\xc8\x83\xc0\x08\x50\x68" + struct.pack("<I", resume) + b"\xcb" +
        b"\x58\xe9" + struct.pack("<i", entry_linear - (resume + 6)))
    data[tail - delta:tail - delta + len(code)] = code
    data[copy:copy + 9] = b"\xe8" + struct.pack("<i", tail + 0x18 - (copy + delta + 5)) + b"\x90\x90\x90\x90"
    data[result + 3:result + 7] = struct.pack("<I", stub - base)

    for limit in limits:
        data[limit] = 0x7F

    return bytes(data)

def jemm_without_messages(name, data):
    data = bytearray(data)
    header = struct.unpack_from("<H", data, 8)[0] * 16

    def find(pattern, what):
        found = [match.start() for match in re.finditer(pattern, bytes(data), re.S)]

        if len(found) != 1:
            sys.exit("%s has no %s to patch" % (name, what))

        return found[0]

    def offset(at):
        return re.escape(struct.pack("<H", at - header))

    sign_on = find(rb"Jemm(?:Ex|386) v\d+\.\d+ \[[^\]]*\]\n\x00", "sign-on")
    loaded = find(rb"Jemm(?:Ex|386) loaded\n\x00", "loaded message")
    frame = find(rb"Using page frame %02x00\n\x00", "page frame message")
    system = find(rb"System memory found at %X-%X, region might be in use\n\x00", "system memory warning")
    device = find(rb"\x68" + offset(sign_on) + rb"\xe8..\x83\xc4\x02\xc6\x06..\x01", "device sign-on")
    searching = find(rb"\x80\x3e..\x00\x75\x06\x80\x7e.\x00\x74\x0a\x56\x68" + offset(frame), "page frame condition")
    data[device:device + 9] = b"\x90" * 9
    data[searching + 11] = 0xEB
    data[loaded] = 0
    data[system] = 0
    return bytes(data)

def udvd2_patched():
    data = bytearray(read_member("udvd2", "UDVD2.SYS"))

    def find(pattern, what):
        found = [match.start() for match in re.finditer(pattern, bytes(data), re.S)]

        if len(found) != 1:
            sys.exit("UDVD2.SYS has no %s to patch" % what)

        return found[0]

    def offset(text, what):
        return re.escape(struct.pack("<H", find(re.escape(text), what)))

    no_pci = offset(b"No V2.0C+ PCI!\r\n$", "PCI BIOS message")
    bad = offset(b"BAD$", "controller message")
    controller = offset(b" Controller at I-O address ", "controller address message")
    pci = find(rb"\xba" + no_pci + rb"\xe8..\xeb", "PCI BIOS message call")
    rejected = find(rb"\xba" + bad + rb"\xe8..\xba" + controller + rb"\xe8..\xeb", "controller message call")
    data[pci:pci + 6] = b"\x90" * 6
    data[rejected:rejected + 12] = b"\x90" * 12
    limit = find(rb"\x66\xba" + re.escape(struct.pack("<I", 99 * 60 * 75 + 59 * 75 + 74 - 150)), "audio end limit")
    struct.pack_into("<I", data, limit + 2, 255 * 60 * 75 + 59 * 75 + 74 - 150)
    return bytes(data)

def ctmouse_with_ril():
    data = bytearray(read_member("ctmouse", "CTMOUSE.EXE"))
    header = struct.unpack_from("<H", data, 8)[0] * 16

    if struct.unpack_from("<2H", data, 20) != (0x0100, 0xFFF0):
        sys.exit("CTMOUSE.EXE doesn't start as a COM program")

    def find(pattern, what):
        found = [match.start() for match in re.finditer(pattern, bytes(data), re.S)]

        if len(found) != 1:
            sys.exit("CTMOUSE.EXE has no %s to patch" % what)

        return found[0]

    def image(offset):
        return offset - header + 0x100

    restore = find(rb"\x52\x50\xba\xce\x03\xb8\x03.\xef\xb8\x04.\xef\xb8\x05.\xef\xb8\x08.\xef\x58\x5a\xc3"
        rb"\x52\x50\xba\xce\x03\xb0\x03\xee\x42\xec\x2e\xa2..\x4a\xb0\x04\xee\x42\xec\x2e\xa2..\x4a\xb0\x05\xee\x42\xec"
        rb"\x2e\xa2..\x4a\xb0\x08\xee\x42\xec\x2e\xa2..\x58\x5a\xc3", "graphics controller backup and restore")
    r = image(restore)
    b = r + 24

    if [struct.unpack_from("<H", data, restore + 36 + 10 * i)[0] for i in range(4)] != [r + 7, r + 11, r + 15, r + 19]:
        sys.exit("CTMOUSE.EXE keeps its graphics controller registers elsewhere")

    data[restore + 21:restore + 24] = b"\xeb\x2b\x90"
    data[restore + 24:restore + 71] = (b"\x52\x50\xba\xce\x03\xb0\x5f\xeb\x01\xee\xec\x2e\xa2" + struct.pack("<H", b + 43) +
        b"\x56\xfc\xbe" + struct.pack("<H", r + 6) + b"\x2e\xac\xee\x42\xec\x2e\x88\x04\x4a\x83\xc6\x03\x81\xfe" +
        struct.pack("<H", r + 22) + b"\x72\xee\x5e\x58\x5a\xc3\xb0\x00\xee\xeb\xf8")
    say = find(rb"\xb8\x00\x1a\xcd\x10\x3c\x1a\x75.\x93\x2c\x07\x3c\x01\x77.\x74\x06\xbf..\xe8..", "VGA check") + 18
    message = struct.unpack_from("<H", data, say + 1)[0] - 0x100 + header

    stub = (b"\x50\x53\x06\x31\xdb\xb4\xfa\xcd\x10\x85\xdb\x07\x5b\x58\x74\x21" +
        b"\x2e\xc7\x06" + struct.pack("<H", b + 3) + b"\x09\x04" +
        b"\x2e\xc6\x06" + struct.pack("<H", b + 8) + b"\x00" +
        b"\x2e\xc7\x06" + struct.pack("<H", b + 15) + b"\x58\x5a" +
        b"\x2e\xc6\x06" + struct.pack("<H", b + 17) + b"\xc3" +
        b"\x2e\xc7\x06" + struct.pack("<H", r + 5) + b"\xeb\x0e\xc3")

    text = b"No VGA? Use older CTMOUSE if you need EGA RIL support"

    if data[message:message + len(text)] != text:
        sys.exit("CTMOUSE.EXE has no VGA message to replace")

    data[message:message + len(stub)] = stub
    data[say:say + 6] = b"\xe8" + struct.pack("<H", (image(message) - image(say) - 3) & 0xFFFF) + b"\x90\x90\x90"
    return bytes(data)

def member(package, name):
    if package == "jemm":
        return jemm_without_messages(name, jemm_vcpi_entry(name, jemm_keeping_dx(name)))

    if name == "UDVD2.SYS":
        return udvd2_patched()

    return ctmouse_with_ril() if name == "CTMOUSE.EXE" else read_member(package, name)

def disk_files():
    files = [(target, member(package, name)) for package, name, target in FILES]
    files.append((BIN + "COMMAND.COM", command_without_title()))
    files.append(("KERNEL.SYS", kernel_without_messages()))
    files.append(("FREEDOS/COPYING.TXT", text_file("COPYING")))
    files.append(("FREEDOS/ARTISTIC.TXT", read_license("jemm", "DOC/JEMM/ARTISTIC.TXT")))
    files.append(("TEMP/", b""))
    files.sort(key=lambda item: item[0])
    buffer = io.BytesIO()

    with zipfile.ZipFile(buffer, "w") as archive:
        for name, data in files:
            add(archive, name, data)

    return buffer.getvalue()

def array(name, data):
    lines = ["const uint8_t %s[] =" % name, "{"]

    for i in range(0, len(data), 16):
        chunk = ", ".join("0x%02X" % b for b in data[i:i + 16])
        lines.append("    " + chunk + ("," if i + 16 < len(data) else ""))

    lines.append("};")
    lines.append("")
    lines.append("const uint32_t %s_size = %d;" % (name, len(data)))
    return "\n".join(lines)

check_packages()
files = disk_files()
boot = boot_sector()
mbr = master_boot_record()

header = """/*
 * ===========================================================================
 *  GENERATED FILE, DO NOT EDIT
 *
 *  Generated by platforms/shared/dependencies/freedos/build.sh from the packages in packages/.
 *  To change it, update packages/ and packages.sha256 or build.sh, and run build.sh again.
 * ===========================================================================
 */

/*
 * The files of the FreeDOS disk and its boot sectors, built for Geardox
 * FreeDOS: https://www.freedos.org, see COPYING and README.md
 */

#include "freedos.h"
"""

with open(os.path.join(script_dir, "freedos.cpp"), "w") as out:
    out.write(header)
    out.write('\nconst char* const k_freedos_version = "%s";\n' % VERSION)
    out.write("\n" + array("k_freedos_files", files) + "\n")
    out.write("\n" + array("k_freedos_boot", boot) + "\n")
    out.write("\n" + array("k_freedos_mbr", mbr) + "\n")

print("Built %s: %d bytes of files" % (VERSION, len(files)))
PYTHON_EOF
