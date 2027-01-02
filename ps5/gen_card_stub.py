import os
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXE_SUFFIX = ".exe" if os.name == "nt" else ""


def resolve_tool(name: str) -> str:
    env_bin = os.environ.get("LLVM_MINGW_BIN")
    if env_bin:
        return str(Path(env_bin) / (name + EXE_SUFFIX))
    if os.name == "nt":
        default_bin = Path(r"E:\PS5\Toolchain\llvm-mingw-20261215-ucrt-x86_64\bin")
        cand = default_bin / (name + EXE_SUFFIX)
        if cand.exists():
            return str(cand)
    found = shutil.which(name + EXE_SUFFIX) or shutil.which(name)
    if found:
        return found
    return str(Path(r"E:\PS5\Toolchain\llvm-mingw-20261215-ucrt-x86_64\bin") / (name + EXE_SUFFIX))


CC = resolve_tool("clang")
LD = resolve_tool("ld.lld")
OC = resolve_tool("llvm-objcopy")
RE = resolve_tool("llvm-readelf")

out_dir = ROOT / "build-ps5"
out_dir.mkdir(parents=True, exist_ok=True)


def verify_position_independent(tag: str, obj: Path, elf: Path) -> None:
    rel_out = subprocess.check_output([RE, "-r", str(obj)], text=True)
    allowed = {"R_X86_64_PC32", "R_X86_64_PLT32"}
    bad = []
    for line in rel_out.splitlines():
        parts = line.split()
        if len(parts) >= 3 and parts[2].startswith("R_X86_64_"):
            if parts[2] not in allowed:
                bad.append(line.strip())
    assert not bad, f"{tag} has non-RIP-relative relocations (not ASLR-safe!):\n" + "\n".join(bad)

    sec_out = subprocess.check_output([RE, "-S", str(elf)], text=True)
    for forbidden in (".got", ".plt", ".rela", ".dynamic"):
        for line in sec_out.splitlines():
            if f" {forbidden} " in line or line.strip().endswith(f" {forbidden}"):
                raise AssertionError(f"{tag} contains forbidden section {forbidden}: {line}")


def build_bin(tag: str, src: Path, entry: str, base_va: int, syms: dict[str, int], max_size: int,
              extra: list[str] | None = None) -> bytes:
    sym_lines = "\n".join(f"PROVIDE({k} = {v:#x});" for k, v in syms.items())
    ld_path = out_dir / f"{tag}.ld"
    ld_path.write_text(
        f"ENTRY({entry})\n"
        f"{sym_lines}\n"
        f"SECTIONS {{\n"
        f"    . = {base_va:#x};\n"
        f"    .text : {{\n"
        f"        *(.text.entry)\n"
        f"        *(.text*)\n"
        f"        . = ALIGN(8);\n"
        f"        *(.rodata*)\n"
        f"    }}\n"
        f"    /DISCARD/ : {{ *(.eh_frame*) *(.comment*) *(.note*) *(.bss*) *(.data*) }}\n"
        f"}}\n",
        encoding="utf-8",
    )
    obj = out_dir / f"{tag}.o"
    elf = out_dir / f"{tag}.elf"
    binf = out_dir / f"{tag}.bin"
    cmd = [
        CC, "-target", "x86_64-unknown-none-elf", "-Oz",
        "-fPIE", "-fvisibility=hidden", "-mcmodel=small",
        "-fno-stack-protector", "-mno-red-zone", "-ffreestanding",
        "-fno-asynchronous-unwind-tables", "-fmerge-all-constants",
        "-I", str(ROOT / "ps5"),
        "-c", str(src), "-o", str(obj),
    ] + (extra or [])
    subprocess.check_call(cmd)
    subprocess.check_call([LD, "-T", str(ld_path), str(obj), "-o", str(elf)])
    verify_position_independent(tag, obj, elf)
    subprocess.check_call([OC, "-O", "binary", str(elf), str(binf)])
    data = binf.read_bytes()
    assert len(data) <= max_size, f"{tag} too big: {len(data)} > {max_size}"
    print(f"  {tag:22s}: {len(data):5d} / {max_size:5d} bytes ({max_size - len(data)} free) [100% PIE OK]")
    return data


def symbol_offset(elf: Path, name: str, base_va: int) -> int:
    out = subprocess.check_output([RE, "-s", "--wide", str(elf)], text=True)
    for line in out.splitlines():
        parts = line.split()
        if len(parts) >= 8 and parts[-1] == name:
            return int(parts[1], 16) - base_va
    raise KeyError(f"symbol {name} not found in {elf}")


def fmt_array(name: str, data: bytes) -> list[str]:
    lines = [f"constexpr uint8_t {name}[{len(data)}] = {{"]
    for i in range(0, len(data), 16):
        chunk = ", ".join(f"0x{b:02x}" for b in data[i:i+16])
        lines.append(f"    {chunk},")
    lines.append("};")
    return lines


def main() -> None:
    print("Building 100% position-independent dual-version in-process stubs (01.002.001 + 01.003.001)...")
    # 1. Bottom subtitle bridge stubs (sub_stub.c)
    sub_02 = build_bin(
        "sub_stub_01002001", ROOT / "ps5/sub_stub.c", "hook_entry", 0x08a0fea0,
        {
            "sym_native_lock":  0x00401050,
            "sym_sub_add":      0x01246d90,
            "sym_sub_mgr_ptr":  0x0d172590,
            "sym_game_time_ms": 0x0eb99610,
        },
        0x400,
    )
    sub_03 = build_bin(
        "sub_stub_01003001", ROOT / "ps5/sub_stub.c", "hook_entry", 0x06054a20,
        {
            "sym_native_lock":  0x00401040,
            "sym_sub_add":      0x037cad00,
            "sym_sub_mgr_ptr":  0x0d08dd30,
            "sym_game_time_ms": 0x0eab5d30,
        },
        0x400,
    )
    sub_hdr = [
        "// Auto-generated from ps5/sub_stub.c — Dual-Version PIE (01.002.001 + 01.003.001) Subtitle Stubs",
        "#pragma once",
        "#include <cstddef>",
        "#include <cstdint>",
        "constexpr uint32_t kSubStubMailboxOffset = 0x400u;",
    ] + fmt_array("kSubStub01002001Bytes", sub_02) + fmt_array("kSubStub01003001Bytes", sub_03)
    (ROOT / "ps5/sub_stub_bin.h").write_text("\n".join(sub_hdr) + "\n", encoding="utf-8")

    # 2. Generic GFx microkernel stubs (card_stub.c)
    # 01.002.001: 4,832 B cave cannot hold the tight/centered standalone dialogue backdrop,
    # so it builds with VH_STUB_LEGACY_HUG and runtime disables that backdrop toggle on 002.
    card_02 = build_bin(
        "card_stub_01002001", ROOT / "ps5/card_stub.c", "acq_entry", 0x050c6f00,
        {
            "sym_ui_get_member":    0x02149810,
            "sym_ui_set_member":    0x0214c170,
            "sym_ui_create_object": 0x0214f9b0,
            "sym_ui_invoke_method": 0x021516d0,
            "sym_ui_find_object":   0x091df110,
            "sym_game_time_ms":     0x0eb99610,
            "sym_mbox":             0x0e4d8000,
            "sym_state":            0x0e4dc000,
        },
        5031, ["-DVH_STUB_LEGACY_HUG"],
    )
    card_03 = build_bin(
        "card_stub_01003001", ROOT / "ps5/card_stub.c", "acq_entry", 0x05a6a240,
        {
            "sym_ui_get_member":    0x00735fd0,
            "sym_ui_set_member":    0x0226a0c0,
            "sym_ui_create_object": 0x0227b2b0,
            "sym_ui_invoke_method": 0x0279d040,
            "sym_ui_find_object":   0x09143eb0,
            "sym_game_time_ms":     0x0eab5d30,
            "sym_mbox":             0x0e3f4000,
            "sym_state":            0x0e3f8000,
            "sym_acq_continue":     0x01d4fbf6,   # acquire routine + 6 (code-hook mode: jmp back)
        },
        7500, ["-DVH_ACQ_CODEHOOK"],
    )
    prologue_off_03 = symbol_offset(ROOT / "build-ps5" / "card_stub_01003001.elf", "acq_prologue_entry", 0x05a6a240)
    print(f"  card_stub_01003001 acq_prologue_entry offset = 0x{prologue_off_03:x}")
    card_hdr = [
        "// Auto-generated from ps5/card_stub.c — Dual-Version PIE (01.002.001 + 01.003.001) Generic GFx Microkernel",
        "#pragma once",
        "#include <cstddef>",
        "#include <cstdint>",
        '#include "gfx_protocol.h"',
    ] + fmt_array("kCardStub01002001Bytes", card_02) + fmt_array("kCardStub01003001Bytes", card_03) + [
        "constexpr uint32_t kCardPrologueOff01002001 = 0u;",
        f"constexpr uint32_t kCardPrologueOff01003001 = 0x{prologue_off_03:x}u;",
    ]
    (ROOT / "ps5/card_stub_bin.h").write_text("\n".join(card_hdr) + "\n", encoding="utf-8")

    # 3. Gamepad scePadReadState hook stubs (pad_stub.c -> CAVE_SUB + 0x2c0, max 320 B)
    # VhPadMailbox relocated to card_mbox_addr + 0x3800 (VH_PAD_MBOX_OFFSET) for VHMBOX07.
    pad_02 = build_bin(
        "pad_stub_01002001", ROOT / "ps5/pad_stub.c", "pad_entry", 0x08a0fea0 + 0x2c0,
        {"sym_pad_mbox": 0x0e4db800},
        0x140,
    )
    pad_03 = build_bin(
        "pad_stub_01003001", ROOT / "ps5/pad_stub.c", "pad_entry", 0x06054a20 + 0x2c0,
        {"sym_pad_mbox": 0x0e3f7800},
        0x140,
    )
    pad_hdr = [
        "// Auto-generated from ps5/pad_stub.c — Dual-Version (01.002.001 + 01.003.001) Gamepad Hook Stubs",
        "#pragma once",
        "#include <cstddef>",
        "#include <cstdint>",
        '#include "gfx_protocol.h"',
    ] + fmt_array("kPadStub01002001Bytes", pad_02) + fmt_array("kPadStub01003001Bytes", pad_03)
    (ROOT / "ps5/pad_stub_bin.h").write_text("\n".join(pad_hdr) + "\n", encoding="utf-8")
    print("Generated ps5/sub_stub_bin.h, ps5/card_stub_bin.h, and ps5/pad_stub_bin.h successfully.")


if __name__ == "__main__":
    main()
