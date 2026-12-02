#!/usr/bin/env python3
"""
SNES SPC700 Audio & Soundbank Verification (fast, runs inside `make test`).

Catches SNES audio build/link/ARAM regressions without needing a full 65816 ROM link:
  1. Compiles engine/tools/gen_snes_audio.c with strict warnings (-Wall -Wextra -Werror)
     and executes it into a temporary directory.
  2. Verifies 1:1 parity between generated .it files and Makefile's AUDIOFILES list.
  3. Verifies snes_main.c uses dynamic soundbank_cfg.h (never hardcoded SOUNDBANK__).
  4. When PVSnesLib's `smconv` tool is available, converts all .it modules into a real
     soundbank and asserts:
       - Clean conversion (exit code 0)
       - Comfortable SPC700 ARAM headroom (>= 16 KB free with SFX loaded)
       - Every MOD_* referenced in snes_main.c exists in generated soundbank.h
       - Every spcLoadEffect / spcEffect slot index fits within hearth_sfx.it samples
       - Generated soundbank.asm emits valid SOUNDBANK__ or sequential SOUNDBANK__0..N
         labels matching Makefile's soundbank_cfg.h generator.
"""

import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
MAKEFILE = os.path.join(ROOT, "Makefile")
GEN_SRC = os.path.join(ROOT, "engine", "tools", "gen_snes_audio.c")
SNES_MAIN = os.path.join(ROOT, "engine", "platform", "snes_main.c")


def find_smconv():
    candidates = []
    env_home = os.environ.get("PVSNESLIB_HOME", "").strip()
    if env_home:
        candidates.append(os.path.join(env_home, "devkitsnes", "tools", "smconv"))
    candidates.extend(
        glob.glob(os.path.join(ROOT, ".toolchains", "pvsneslib", "**", "devkitsnes", "tools", "smconv"), recursive=True)
    )
    for path in candidates:
        if os.path.isfile(path) and os.access(path, os.X_OK):
            return path
    return None


def parse_makefile_audiofiles(mk_text):
    m = re.search(r"AUDIOFILES\s*:=\s*([^'\"\\\n]+)", mk_text)
    if not m:
        return None
    items = [tok.strip() for tok in m.group(1).split() if tok.strip()]
    return items


def main():
    errors = []
    mk_text = open(MAKEFILE, "r", encoding="utf-8").read()
    snes_src = open(SNES_MAIN, "r", encoding="utf-8").read()

    # 1. Static soundbank multi-bank wiring guard (prevents SOUNDBANK__ vs SOUNDBANK__0/1 breakage)
    if '#include "soundbank_cfg.h"' not in snes_src or "snes_set_soundbanks()" not in snes_src:
        errors.append("snes_main.c must include soundbank_cfg.h and call snes_set_soundbanks() for multi-bank safety")
    if re.search(r"\bextern\s+char\s+SOUNDBANK__\s*;", snes_src):
        errors.append("snes_main.c hardcodes `extern char SOUNDBANK__;` (breaks whenever soundbank > 32 KB)")
    if "soundbank_cfg.h" not in mk_text:
        errors.append("Makefile SNES target is missing soundbank_cfg.h generation")

    # 2. Extract Makefile AUDIOFILES
    audiofiles = parse_makefile_audiofiles(mk_text)
    if not audiofiles:
        errors.append("Could not parse AUDIOFILES from Makefile")
        for e in errors:
            print(f"[FAIL] {e}")
        return 1

    expected_basenames = [os.path.basename(p) for p in audiofiles]
    if expected_basenames[0] != "hearth_sfx.it":
        errors.append(f"Makefile AUDIOFILES must list hearth_sfx.it first (got {expected_basenames[0]})")

    with tempfile.TemporaryDirectory(prefix="hearth_snes_audio_") as tmp:
        res_dir = os.path.join(tmp, "res")
        os.makedirs(res_dir, exist_ok=True)
        gen_bin = os.path.join(tmp, "gen_snes_audio")

        # 3. Compile & run gen_snes_audio.c with strict warnings
        cc = os.environ.get("CC", "cc")
        comp = subprocess.run(
            [cc, "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror", GEN_SRC, "-lm", "-o", gen_bin],
            capture_output=True,
            text=True,
        )
        if comp.returncode != 0:
            errors.append(f"gen_snes_audio.c failed strict compile:\n{comp.stderr.strip()}")
        else:
            run = subprocess.run([gen_bin, res_dir], capture_output=True, text=True)
            if run.returncode != 0:
                errors.append(f"gen_snes_audio execution failed:\n{run.stderr.strip()}")

        if not errors:
            generated = sorted(os.listdir(res_dir))
            missing = [f for f in expected_basenames if f not in generated]
            extra = [f for f in generated if f.endswith(".it") and f not in expected_basenames]
            if missing:
                errors.append(f"Makefile AUDIOFILES missing from gen_snes_audio output: {missing}")
            if extra:
                errors.append(f"gen_snes_audio emitted .it files not listed in Makefile AUDIOFILES: {extra}")

        # 4. Run real smconv if available in .toolchains/pvsneslib or PVSNESLIB_HOME
        smconv = find_smconv()
        smconv_summary = "smconv unavailable (skipped binary bank check)"
        if not errors and smconv:
            cmd = [smconv, "-s", "-o", os.path.join(res_dir, "soundbank"), "-V", "-b", "15", "-f"]
            cmd.extend(os.path.join(res_dir, b) for b in expected_basenames)
            conv = subprocess.run(cmd, capture_output=True, text=True)
            if conv.returncode != 0:
                errors.append(f"smconv failed (rc={conv.returncode}):\n{conv.stdout}\n{conv.stderr}")
            else:
                out = conv.stdout
                # 4a. Check SPC700 ARAM headroom on every module
                min_aram_free = None
                for m in re.finditer(r"\*(\d+)\s+bytes free(?:\s+with 1st module)?\*", out):
                    free_b = int(m.group(1))
                    if min_aram_free is None or free_b < min_aram_free:
                        min_aram_free = free_b
                if min_aram_free is None:
                    errors.append("Could not parse SPC700 ARAM free-bytes report from smconv output")
                elif min_aram_free < 16384:
                    errors.append(f"SPC700 ARAM headroom too tight ({min_aram_free} bytes free < 16384 B safety floor)")

                # 4b. Check SFX sample count vs snes_main.c spcLoadEffect / spcEffect slot indices
                m_sfx_cnt = re.search(
                    r"Filename:\s*<[^>]*hearth_sfx\.it>.*?Samples:\s*\[\s*(\d+)\s*/\s*64\s*\]",
                    out,
                    re.S,
                )
                if not m_sfx_cnt:
                    errors.append("Could not parse hearth_sfx.it sample count from smconv output")
                else:
                    sfx_count = int(m_sfx_cnt.group(1))
                    for m_eff in re.finditer(r"\bspcEffect\s*\([^,]+,\s*(\d+)u?\s*,", snes_src):
                        slot = int(m_eff.group(1))
                        if slot >= sfx_count:
                            errors.append(
                                f"snes_main.c calls spcEffect(..., {slot}, ...) but hearth_sfx.it only has {sfx_count} samples"
                            )
                    for m_loop in re.finditer(r"for\s*\(\s*\w+\s*=\s*0u?\s*;\s*\w+\s*<\s*(\d+)u?\s*;[^)]*\)\s*\{\s*spcLoadEffect", snes_src):
                        lim = int(m_loop.group(1))
                        if lim > sfx_count:
                            errors.append(
                                f"snes_main.c spcLoadEffect loop bound {lim} exceeds hearth_sfx.it sample count {sfx_count}"
                            )

                # 4c. Check all MOD_* symbols referenced in snes_main.c exist in soundbank.h
                sb_h_path = os.path.join(res_dir, "soundbank.h")
                sb_asm_path = os.path.join(res_dir, "soundbank.asm")
                if not os.path.isfile(sb_h_path) or not os.path.isfile(sb_asm_path):
                    errors.append("smconv did not emit res/soundbank.h and res/soundbank.asm")
                else:
                    sb_h = open(sb_h_path, "r", encoding="utf-8").read()
                    sb_asm = open(sb_asm_path, "r", encoding="utf-8").read()
                    defined_mods = set(re.findall(r"#define\s+(MOD_[A-Z0-9_]+)\s+\d+", sb_h))
                    used_mods = set(re.findall(r"\b(MOD_HEARTH_[A-Z0-9_]+)\b", snes_src))
                    missing_mods = sorted(used_mods - defined_mods)
                    if missing_mods:
                        errors.append(f"snes_main.c references undefined soundbank modules: {missing_mods}")

                    # 4d. Check soundbank.asm bank labels (single-bank SOUNDBANK__ OR sequential SOUNDBANK__0..N)
                    sb_labels = sorted(set(re.findall(r"^\s*(SOUNDBANK__[0-9]*):", sb_asm, re.M)))
                    if not sb_labels:
                        errors.append("soundbank.asm defines no SOUNDBANK__* labels")
                    elif sb_labels != ["SOUNDBANK__"]:
                        expected_seq = [f"SOUNDBANK__{i}" for i in range(len(sb_labels))]
                        if sb_labels != expected_seq:
                            errors.append(f"Unexpected multi-bank soundbank.asm labels: {sb_labels} (expected {expected_seq})")

                    m_sz = re.search(r"total size:\s*(\d+)\s*bytes", sb_asm)
                    total_b = int(m_sz.group(1)) if m_sz else 0
                    smconv_summary = (
                        f"smconv OK: {len(expected_basenames)} mods, {total_b}B across {len(sb_labels)} bank(s) "
                        f"({', '.join(sb_labels)}), min ARAM free={min_aram_free}B"
                    )

    if errors:
        print("========================================================================")
        print("  [FAIL] SNES AUDIO & SOUNDBANK VERIFICATION FAILED")
        print("========================================================================")
        for e in errors:
            print(f"  - {e}")
        return 1

    print(f"[PASS] SNES audio & soundbank verified ({len(expected_basenames)} IT modules; {smconv_summary})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
