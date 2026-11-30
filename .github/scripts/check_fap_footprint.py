#!/usr/bin/env python3
"""Fail a .fap that cannot launch from Momentum's app heap.

Vendored from the fap-repo-audit skill (flipper-zero/scripts/check_fap_footprint.py).
CI cannot reach the skill, so the script lives here; the budget values stay only
in .github/workflows/build.yml so the two cannot drift.

The loader maps each SHF_ALLOC section and refuses it when the largest free
heap block is smaller than the section plus a 1024-byte margin
(lib/flipper_application/elf/elf_file.c); sections are mapped in table order
and stay resident, so the budget is one contiguous block consumed
sequentially. These caps are calibrated on a 256 KB F0 against apps known to
load; raise them only with device proof.

The firmware exports `subghz_protocol_registry`, so a listen-only app should
carry **no** protocol object code: `fap_libs=["subghz"]` in the manifest makes
the linker pull `protocol_items.o` from the archive and copy every decoder and
encoder in. The symbol check catches that even when the size still passes.

Usage: check_fap_footprint.py dist/app.fap [--api-min 87.1] [--api-exact 87]
       [--stack 4096] [--protocol-code fail|warn|off]
Exit: 0 pass, 1 footprint/manifest failure, 2 usage or unreadable ELF.

`--api-min` is a floor and mostly never fires, because it defaults below every
current channel. `--api-exact` is the real check: the loader demands an exact
API **major** match in both directions (application_manifest.c,
manifest_is_too_old / is_too_new), so a build made for one vendor is refused on
another. Pass the major of the firmware whose SDK built the artifact, which is
what makes a per-vendor CI leg mean something.
"""

import argparse
import re
import struct
import subprocess
import sys

ROW = re.compile(
    r"^\s*\[\s*\d+\]\s+(\S+)\s+\S+\s+\S+\s+([0-9a-fA-F]+)\s+([0-9a-fA-F]+)\s"
)
MAGIC = 0x52474448
GAUGED = (".text", ".rodata", ".data", ".bss")


def sections(path):
    try:
        out = subprocess.run(
            ["readelf", "-S", "-W", path],
            capture_output=True,
            text=True,
            check=True,
        ).stdout
    except (OSError, subprocess.CalledProcessError) as exc:
        print(f"cannot read {path}: {exc}", file=sys.stderr)
        raise SystemExit(2)
    table = {}
    for line in out.splitlines():
        match = ROW.match(line)
        if match:
            table[match.group(1)] = (int(match.group(2), 16), int(match.group(3), 16))
    return table


PROTOCOL_SYM = re.compile(r"subghz_protocol_(encoder|decoder)_")


def linked_protocol_symbols(path):
    """Defined (not imported) subghz_protocol_{en|de}coder_* symbols."""
    out = subprocess.run(
        ["readelf", "-s", "-W", path], capture_output=True, text=True, check=True
    ).stdout
    hits = []
    for line in out.splitlines():
        fields = line.split()
        if len(fields) >= 8 and fields[6] != "UND" and PROTOCOL_SYM.search(fields[7]):
            hits.append(fields[7])
    return hits


def check(path, args):
    table = sections(path)
    failures = []

    for name, limit in (
        (".text", args.text),
        (".rodata", args.rodata),
    ):
        entry = table.get(name)
        if entry is None:
            failures.append(f"{name}: missing")
        elif entry[1] > limit:
            failures.append(
                f"{name}: {entry[1]} > {limit} bytes before the +1024 loader margin"
            )
        else:
            print(f"ok   {name}: {entry[1]} <= {limit}")

    total = sum(table.get(name, (0, 0))[1] for name in GAUGED)
    if total > args.total:
        failures.append(f"alloc total: {total} > {args.total}")
    else:
        print(f"ok   alloc total: {total} <= {args.total}")

    if args.protocol_code != "off":
        linked = linked_protocol_symbols(path)
        message = f"protocol code linked: {len(linked)} symbols, first {linked[0] if linked else ''}"
        if not linked:
            print("ok   no protocol code linked")
        elif args.protocol_code == "fail":
            failures.append(message)
        else:
            print(f"warn {message}")

    meta = table.get(".fapmeta")
    if meta is None or meta[1] < 16:
        failures.append(".fapmeta: missing or short")
    else:
        with open(path, "rb") as fap:
            fap.seek(meta[0])
            header = fap.read(16)
        magic, _ver, api_minor, api_major, target, stack = struct.unpack(
            "<IIHHHH", header
        )
        if magic != MAGIC:
            failures.append(f".fapmeta: bad magic 0x{magic:08x}")
        elif target != args.target:
            failures.append(f".fapmeta: target {target}, want {args.target}")
        elif args.api_exact and api_major != int(args.api_exact):
            # The loader demands an exact major match (application_manifest.c,
            # manifest_is_too_old/is_too_new), so a per-firmware leg pins it.
            failures.append(f".fapmeta: api {api_major}.{api_minor}, want major {args.api_exact}")
        elif args.api_min and (api_major, api_minor) < tuple(
            int(part) for part in args.api_min.split(".")
        ):
            failures.append(f".fapmeta: api {api_major}.{api_minor}, want >= {args.api_min}")
        elif stack > args.stack:
            failures.append(f".fapmeta: stack {stack} > {args.stack}")
        else:
            print(
                f"ok   .fapmeta: api {api_major}.{api_minor}, "
                f"target {target}, stack {stack}"
            )

    if failures:
        print(f"FAIL {path}")
        for failure in failures:
            print(f"  {failure}")
        return 1
    print(f"PASS {path}")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fap")
    parser.add_argument("--text", type=int, default=46_080)
    parser.add_argument("--rodata", type=int, default=24_576)
    parser.add_argument("--total", type=int, default=72_000)
    parser.add_argument("--stack", type=int, default=4_096)
    parser.add_argument("--target", type=int, default=7)
    parser.add_argument(
        "--protocol-code",
        choices=("fail", "warn", "off"),
        default="warn",
        help="defined subghz_protocol_*_ symbols: fail, warn or ignore",
    )
    parser.add_argument(
        "--api-min", default="87.1", help="minimum api, or '' to skip"
    )
    parser.add_argument(
        "--api-exact",
        default="",
        help="exact api major the artifact must carry, or '' to skip",
    )
    args = parser.parse_args()
    return check(args.fap, args)


if __name__ == "__main__":
    sys.exit(main())
