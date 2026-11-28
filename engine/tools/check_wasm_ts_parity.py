#!/usr/bin/env python3
"""
Verify strict C99 <-> TypeScript ABI parity between engine/platform/wasm_bridge.c,
engine/core/hearth_types.h, src/host/wasmEngine.ts, src/core/types.ts, and VERSION.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def read_text(rel_path):
    with open(os.path.join(ROOT, rel_path), "r", encoding="utf-8") as f:
        return f.read()


def main():
    errors = []

    bridge_c = read_text("engine/platform/wasm_bridge.c")
    types_h = read_text("engine/core/hearth_types.h")
    wasm_ts = read_text("src/host/wasmEngine.ts")
    types_ts = read_text("src/core/types.ts")
    version_txt = read_text("VERSION").strip()

    # 1. Version alignment across VERSION, hearth_types.h fallback, and src/core/types.ts
    m_h = re.search(r'#define\s+HEARTH_VERSION_STR\s+"v?([^"]+)"', types_h)
    m_ts = re.search(r"export\s+const\s+HEARTH_VERSION\s*=\s*'v?([^']+)'", types_ts)
    if not m_h:
        errors.append("Missing HEARTH_VERSION_STR fallback in engine/core/hearth_types.h")
    elif m_h.group(1) != version_txt:
        errors.append(
            f"Version mismatch: VERSION={version_txt!r} vs hearth_types.h={m_h.group(1)!r}"
        )
    if not m_ts:
        errors.append("Missing HEARTH_VERSION in src/core/types.ts")
    elif m_ts.group(1) != version_txt:
        errors.append(
            f"Version mismatch: VERSION={version_txt!r} vs src/core/types.ts={m_ts.group(1)!r}"
        )

    # 2. Buffer stride constants (wasm_bridge.c <-> wasmEngine.ts)
    strides = (
        "OAM_STRIDE",
        "PARTY_STRIDE",
        "ENEMY_STRIDE",
        "PARTICLE_STRIDE",
        "FTEXT_STRIDE",
        "FIELD_BOX_STRIDE",
    )
    for name in strides:
        mc = re.search(rf"#define\s+{name}\s+(\d+)", bridge_c)
        mt = re.search(rf"const\s+{name}\s*=\s*(\d+)", wasm_ts)
        if not mc or not mt:
            errors.append(f"Missing stride constant {name} (C={bool(mc)}, TS={bool(mt)})")
        elif int(mc.group(1)) != int(mt.group(1)):
            errors.append(f"Stride mismatch for {name}: C={mc.group(1)} vs TS={mt.group(1)}")

    # 3. Viewport tile dimensions (wasm_bridge.c <-> src/core/types.ts)
    for name in ("VIEW_TILE_W", "VIEW_TILE_H"):
        mc = re.search(rf"#define\s+{name}\s+(\d+)", bridge_c)
        mt = re.search(rf"export\s+const\s+{name}\s*=\s*(\d+)", types_ts)
        if not mc or not mt:
            errors.append(f"Missing viewport constant {name} (C={bool(mc)}, TS={bool(mt)})")
        elif int(mc.group(1)) != int(mt.group(1)):
            errors.append(f"Viewport mismatch for {name}: C={mc.group(1)} vs TS={mt.group(1)}")

    # 4. Exported WASM function names (WASM_EXPORT(...) <-> interface WasmExports)
    c_exports = set(re.findall(r"WASM_EXPORT\(\s*([a-zA-Z0-9_]+)\s*\)", bridge_c))
    m_iface = re.search(r"interface\s+WasmExports\s*\{(.*?)\n\}", wasm_ts, re.S)
    if not m_iface:
        errors.append("Could not locate interface WasmExports in src/host/wasmEngine.ts")
    else:
        ts_exports = set(re.findall(r"^\s*([a-zA-Z0-9_]+)\s*\(", m_iface.group(1), re.M))
        missing_in_c = sorted(ts_exports - c_exports)
        if missing_in_c:
            errors.append(f"WasmExports declared in TS but missing in wasm_bridge.c: {missing_in_c}")

    # 5. Built WASM binary sanity check
    wasm_path = os.path.join(ROOT, "public/hearth_core.wasm")
    if not os.path.isfile(wasm_path):
        errors.append("Built WASM binary missing: public/hearth_core.wasm (run `make wasm`)")
    else:
        with open(wasm_path, "rb") as f:
            hdr = f.read(8)
        if hdr[:4] != b"\x00asm":
            errors.append(f"Invalid WASM header in public/hearth_core.wasm: {hdr[:4]!r}")

    if errors:
        print("[FAIL] WASM <-> TypeScript parity check failed:")
        for e in errors:
            print(f"  - {e}")
        return 1

    print(
        f"[PASS] WASM <-> TypeScript ABI parity verified "
        f"(v{version_txt}, {len(strides)} strides, {len(c_exports)} C exports)"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
