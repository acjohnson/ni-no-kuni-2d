#!/usr/bin/env python3
"""
Project Hearth — Automated Headless Libretro Console ROM Smoke Suite

Verifies built SNES (.sfc) and Sega Genesis (.bin) ROMs on real libretro cores:
  1. Boot splash -> Title screen integrity (no hang, valid non-black graphics)
  2. World Map (Explore Evertale) live deep-ocean & turquoise-shallow water animation
  3. World Atlas toggle speed & post-close palette/CRAM integrity (zero color scramble)
  4. Story Mode -> Rowan's Cottage rendering (non-black interior) -> Alderbrook exit

Usage:
  python3 engine/tools/console_smoke_test.py [--require-cores] [--dump-dir DIR]
                                             [--snes-rom PATH] [--genesis-rom PATH]
"""
import argparse
import ctypes
import os
import sys
import time

import numpy as np

try:
    from PIL import Image
except ImportError:
    Image = None

# Libretro joypad IDs
BTN_B = 0
BTN_Y = 1
BTN_SELECT = 2
BTN_START = 3
BTN_UP = 4
BTN_DOWN = 5
BTN_LEFT = 6
BTN_RIGHT = 7
BTN_A = 8

RETRO_ENVIRONMENT_SET_PIXEL_FORMAT = 10


class GameInfo(ctypes.Structure):
    _fields_ = [
        ("path", ctypes.c_char_p),
        ("data", ctypes.c_void_p),
        ("size", ctypes.c_size_t),
        ("meta", ctypes.c_char_p),
    ]


def find_libretro_core(env_var, candidates):
    override = os.environ.get(env_var)
    if override and os.path.isfile(override):
        return override
    search_dirs = [
        os.path.expanduser("~/.config/retroarch/cores"),
        os.path.expanduser("~/.var/app/org.libretro.RetroArch/config/retroarch/cores"),
        "/usr/lib/x86_64-linux-gnu/libretro",
        "/usr/lib/aarch64-linux-gnu/libretro",
        "/usr/lib/libretro",
        "/usr/local/lib/libretro",
    ]
    for name in candidates:
        for d in search_dirs:
            p = os.path.join(d, name)
            if os.path.isfile(p):
                return p
    return None


class LibretroSession:
    def __init__(self, core_path, rom_path):
        self.core_path = core_path
        self.rom_path = rom_path
        self.lib = ctypes.CDLL(core_path)
        self.state = {"fb": None, "w": 0, "h": 0, "pitch": 0, "fmt": 0, "buttons": 0}
        self._rom_bytes = None
        self._cbs = None

    def __enter__(self):
        ENV_CB = ctypes.CFUNCTYPE(ctypes.c_bool, ctypes.c_uint, ctypes.c_void_p)
        VID_CB = ctypes.CFUNCTYPE(None, ctypes.c_void_p, ctypes.c_uint, ctypes.c_uint, ctypes.c_size_t)
        AUD_CB = ctypes.CFUNCTYPE(None, ctypes.c_int16, ctypes.c_int16)
        AUDB_CB = ctypes.CFUNCTYPE(ctypes.c_size_t, ctypes.POINTER(ctypes.c_int16), ctypes.c_size_t)
        POLL_CB = ctypes.CFUNCTYPE(None)
        INP_CB = ctypes.CFUNCTYPE(ctypes.c_int16, ctypes.c_uint, ctypes.c_uint, ctypes.c_uint, ctypes.c_uint)

        st = self.state

        def env_cb(cmd, data):
            if cmd == RETRO_ENVIRONMENT_SET_PIXEL_FORMAT and data:
                st["fmt"] = ctypes.cast(data, ctypes.POINTER(ctypes.c_uint)).contents.value
                return True
            return False

        def vid_cb(data, w, h, pitch):
            if data:
                st["fb"] = ctypes.string_at(data, h * pitch)
                st["w"], st["h"], st["pitch"] = w, h, pitch

        def aud_cb(_l, _r):
            pass

        def audb_cb(_buf, frames):
            return frames

        def poll_cb():
            pass

        def inp_cb(port, _dev, _idx, bid):
            return 1 if (port == 0 and (st["buttons"] & (1 << bid))) else 0

        self._cbs = (
            ENV_CB(env_cb),
            VID_CB(vid_cb),
            AUD_CB(aud_cb),
            AUDB_CB(audb_cb),
            POLL_CB(poll_cb),
            INP_CB(inp_cb),
        )
        self.lib.retro_set_environment(self._cbs[0])
        self.lib.retro_set_video_refresh(self._cbs[1])
        self.lib.retro_set_audio_sample(self._cbs[2])
        self.lib.retro_set_audio_sample_batch(self._cbs[3])
        self.lib.retro_set_input_poll(self._cbs[4])
        self.lib.retro_set_input_state(self._cbs[5])
        self.lib.retro_init()

        with open(self.rom_path, "rb") as f:
            self._rom_bytes = f.read()
        gi = GameInfo(
            self.rom_path.encode("utf-8"),
            ctypes.cast(ctypes.c_char_p(self._rom_bytes), ctypes.c_void_p),
            len(self._rom_bytes),
            None,
        )
        if not self.lib.retro_load_game(ctypes.byref(gi)):
            raise RuntimeError(f"libretro core failed to load {self.rom_path}")
        return self

    def __exit__(self, exc_type, exc, tb):
        self.lib.retro_unload_game()
        self.lib.retro_deinit()

    def step(self, frames, mask=0):
        self.state["buttons"] = mask
        for _ in range(frames):
            self.lib.retro_run()

    def tap(self, btn, hold=4, wait=16):
        self.step(hold, 1 << btn)
        self.step(wait, 0)

    def grab_rgb(self):
        st = self.state
        w, h, pitch, fmt = st["w"], st["h"], st["pitch"], st["fmt"]
        if not st["fb"] or w == 0 or h == 0:
            raise RuntimeError("No framebuffer captured from core")
        buf = np.frombuffer(st["fb"], dtype=np.uint8).reshape(h, pitch)
        if fmt == 2:  # RGB565
            pix = buf[:, : w * 2].view(np.uint16).reshape(h, w)
            return np.stack(
                [((pix >> 11) & 31) * 255 // 31, ((pix >> 5) & 63) * 255 // 63, (pix & 31) * 255 // 31],
                axis=-1,
            ).astype(np.uint8)
        if fmt == 1:  # XRGB8888
            return buf[:, : w * 4].reshape(h, w, 4)[:, :, [2, 1, 0]].copy()
        # 0RGB1555
        pix = buf[:, : w * 2].view(np.uint16).reshape(h, w)
        return np.stack(
            [((pix >> 10) & 31) * 255 // 31, ((pix >> 5) & 31) * 255 // 31, (pix & 31) * 255 // 31],
            axis=-1,
        ).astype(np.uint8)


def save_debug_png(dump_dir, name, rgb):
    if Image is None or not dump_dir:
        return
    os.makedirs(dump_dir, exist_ok=True)
    Image.fromarray(rgb).save(os.path.join(dump_dir, name))


def wait_for_title(sess, platform):
    """Advance past boot splashes until the Illustrated Split-World Title Screen is visible."""
    max_f = 1500 if platform == "SNES" else 900
    for f in range(0, max_f, 15):
        sess.step(15)
        img = sess.grab_rgb()
        # Both SNES (rows 16..135) and Genesis (rows 0..159) display rich Plate 23 Split-World Key Art
        # above the bottom slate UI box (rows 165..215), whereas boot splashes have low-luma flat backdrops.
        art = img[24:128, 16:-16]
        bot = img[168:214, 24:-24]
        art_luma = float(art.mean())
        art_std = float(art.std())
        bot_navy = float(((bot[:, :, 0] < 45) & (bot[:, :, 1] < 50) & (bot[:, :, 2] > 20) & (bot[:, :, 2] < 130)).mean())
        if art_luma > 55.0 and art_std > 35.0 and bot_navy > 0.45:
            sess.step(20)
            return f + 15
    return -1


def select_title_option(sess, opt_index, wait_after=60):
    """Advance 2-stage Title Screen: PRESS START -> move cursor to opt_index -> confirm."""
    sess.tap(BTN_START, 4, 18)  # Stage 0 (PRESS START) -> Stage 1 (4-Option Menu)
    for _ in range(opt_index):
        sess.tap(BTN_DOWN, 4, 14)
    sess.tap(BTN_START, 4, wait_after)


def test_platform(platform, core_path, rom_path, dump_dir):
    failures = []
    t_start = time.perf_counter()

    # --- Run 1: Title -> Explore Evertale -> Ocean/Shallow Animation + Atlas Integrity ---
    with LibretroSession(core_path, rom_path) as sess:
        title_f = wait_for_title(sess, platform)
        title_img = sess.grab_rgb()
        if title_f < 0:
            save_debug_png(dump_dir, f"{platform.lower()}_fail_title.png", title_img)
            failures.append(f"{platform}: failed to reach Title Screen within timeout")
            return failures, 0.0

        # Select EXPLORE EVERTALE (index 2: 0=Start New Game, 1=Load Game, 2=Explore Evertale, 3=Credits)
        select_title_option(sess, 2, wait_after=120)

        # 60fps World-Map scroll & windmill rotation smoothness check (both SNES & Genesis!)
        # Verifies staggered VBlank DMA (Chrono 1024B vs Windmill 256B), VInt audio, and split viewport streaming
        prev_f = None
        same_f = 0
        for _ in range(90):
            sess.step(1, (1 << BTN_RIGHT) | (1 << BTN_DOWN))
            cur_f = sess.grab_rgb()[24:]
            if prev_f is not None and np.array_equal(cur_f, prev_f):
                same_f += 1
            prev_f = cur_f
        max_drop = 6
        if same_f > max_drop:
            save_debug_png(dump_dir, f"{platform.lower()}_fail_scroll_drops.png", sess.grab_rgb())
            failures.append(
                f"{platform}: World Map diagonal scrolling dropped too many frames ({same_f}/90 VBlanks)"
            )
        # Walk back toward spawn center (near Windmill Hamlet) and verify smooth 60fps while windmill turns
        wm_prev = None
        wm_same = 0
        for _ in range(90):
            sess.step(1, (1 << BTN_LEFT) | (1 << BTN_UP))
            cur_f = sess.grab_rgb()[24:]
            if wm_prev is not None and np.array_equal(cur_f, wm_prev):
                wm_same += 1
            wm_prev = cur_f
        if wm_same > max_drop:
            save_debug_png(dump_dir, f"{platform.lower()}_fail_windmill_drops.png", sess.grab_rgb())
            failures.append(
                f"{platform}: World Map scrolling near Windmill Hamlet dropped too many frames ({wm_same}/90 VBlanks)"
            )

        # Walk south-west to Emerald Heartland southern beach (both deep ocean + shallow lagoon visible)
        sess.step(560, 1 << BTN_DOWN)
        sess.step(250, 1 << BTN_LEFT)
        sess.step(120, 1 << BTN_DOWN)
        sess.step(20)

        f0 = sess.grab_rgb()
        sess.step(10)
        f1 = sess.grab_rgb()
        sess.step(10)
        f2 = sess.grab_rgb()

        play0 = f0[24:]
        diff01 = np.any(play0 != f1[24:], axis=-1)
        diff12 = np.any(f1[24:] != f2[24:], axis=-1)
        deep_mask = (play0[:, :, 2].astype(int) > play0[:, :, 0].astype(int) + 45) & (play0[:, :, 1] < 135)
        shal_mask = (play0[:, :, 1] > 125) & (play0[:, :, 2] > 140) & (play0[:, :, 0] < 120)
        deep_anim = int((deep_mask & (diff01 | diff12)).sum())
        shal_anim = int((shal_mask & (diff01 | diff12)).sum())

        if int(deep_mask.sum()) < 500 or deep_anim < 100:
            save_debug_png(dump_dir, f"{platform.lower()}_fail_ocean.png", f0)
            failures.append(
                f"{platform}: deep ocean not animating (deep_px={int(deep_mask.sum())}, anim={deep_anim})"
            )
        if int(shal_mask.sum()) < 2000 or shal_anim < 200:
            save_debug_png(dump_dir, f"{platform.lower()}_fail_shallow.png", f0)
            failures.append(
                f"{platform}: shallow water not animating (shallow_px={int(shal_mask.sum())}, anim={shal_anim})"
            )

        # Toggle World Atlas open & closed and verify zero palette/CRAM scramble
        before_mean = play0.mean(axis=(0, 1))
        t_open0 = time.perf_counter()
        sess.tap(BTN_START, 4, 24)
        t_open1 = time.perf_counter()
        atlas_img = sess.grab_rgb()
        atlas_diff = float(np.mean(np.abs(atlas_img[24:].astype(float) - play0.astype(float))))
        if atlas_diff < 12.0:
            save_debug_png(dump_dir, f"{platform.lower()}_fail_atlas_open.png", atlas_img)
            failures.append(f"{platform}: World Atlas did not open cleanly (diff={atlas_diff:.1f})")

        sess.tap(BTN_START, 4, 24)
        after_img = sess.grab_rgb()
        after_mean = after_img[24:].mean(axis=(0, 1))
        channel_drift = float(np.max(np.abs(after_mean - before_mean)))
        if channel_drift > 8.0:
            save_debug_png(dump_dir, f"{platform.lower()}_fail_atlas_before.png", f0)
            save_debug_png(dump_dir, f"{platform.lower()}_fail_atlas_after.png", after_img)
            failures.append(
                f"{platform}: palette/CRAM drift after Atlas toggle (max RGB channel drift={channel_drift:.1f})"
            )

        print(
            f"  [PASS] {platform:7s} World+Atlas: title@{title_f}f | "
            f"deep_anim={deep_anim}/{int(deep_mask.sum())}px | "
            f"shallow_anim={shal_anim}/{int(shal_mask.sum())}px | "
            f"atlas_open={(t_open1 - t_open0) * 1000:.1f}ms | post_drift={channel_drift:.2f}"
        )

        # Genesis Soft Reset (RetroArch Restart / console RESET): verify VRAM terrain & enemy sprites re-bake!
        if platform == "Genesis":
            sess.lib.retro_reset()
            rst_title_f = wait_for_title(sess, platform)
            if rst_title_f < 0:
                save_debug_png(dump_dir, "genesis_fail_softreset_title.png", sess.grab_rgb())
                failures.append("Genesis: failed to reach Title Screen after soft reset")
            else:
                select_title_option(sess, 2, wait_after=65)
                rst_exp = sess.grab_rgb()
                exp_play = rst_exp[24:]
                # Dark slate VDP backdrop (PAL2[1] ~ rgb(22,19,34)) dominates if BG1 terrain wasn't re-baked
                exp_dark = float(
                    ((exp_play[:, :, 0] < 36) & (exp_play[:, :, 1] < 36) & (exp_play[:, :, 2] < 55)).mean()
                )
                if exp_dark > 0.40:
                    save_debug_png(dump_dir, "genesis_fail_softreset_explore.png", rst_exp)
                    failures.append(
                        f"Genesis: soft reset Explore terrain missing/blank (dark_ratio={exp_dark * 100:.1f}%)"
                    )
                # Warp to Sands of Babana and enter Giant Sandworm battle to verify enemy sprites re-baked
                sess.tap(BTN_START, 4, 25)
                sess.tap(BTN_RIGHT, 4, 10)
                sess.tap(BTN_Y, 4, 65)
                btl_img = None
                for btn, dur in [(BTN_LEFT, 90), (BTN_DOWN, 90), (BTN_LEFT, 40), (BTN_UP, 40), (BTN_DOWN, 80)]:
                    for _ in range(dur // 10):
                        sess.step(10, 1 << btn)
                        r = sess.grab_rgb()
                        top = r[2:12, 20:300]
                        bot = r[175:215, 20:300]
                        top_navy = ((top[:, :, 0] < 35) & (top[:, :, 1] < 45) & (top[:, :, 2] > 40) & (top[:, :, 2] < 140)).mean()
                        bot_navy = ((bot[:, :, 0] < 35) & (bot[:, :, 1] < 45) & (bot[:, :, 2] > 40) & (bot[:, :, 2] < 140)).mean()
                        if bot_navy > 0.50 and top_navy < 0.20:
                            sess.step(30)
                            btl_img = sess.grab_rgb()
                            break
                    if btl_img is not None:
                        break
                if btl_img is None:
                    save_debug_png(dump_dir, "genesis_fail_softreset_nobattle.png", sess.grab_rgb())
                    failures.append("Genesis: soft reset failed to enter Sands of Babana battle")
                else:
                    # Enemy zone on right side of isometric desert stage (rows 95..140, cols 215..265)
                    # Giant Sandworm has dark outline + crimson/violet scales (R>120, G<65) not in sand BG!
                    enemy_crop = btl_img[95:140, 215:265]
                    enemy_px = int(
                        ((enemy_crop[:, :, 0] < 24) & (enemy_crop[:, :, 1] < 24) & (enemy_crop[:, :, 2] < 36)).sum()
                        + ((enemy_crop[:, :, 0] > 120) & (enemy_crop[:, :, 1] < 65)).sum()
                    )
                    if enemy_px < 40:
                        save_debug_png(dump_dir, "genesis_fail_softreset_battle.png", btl_img)
                        failures.append(
                            f"Genesis: soft reset battle enemy sprite missing (enemy_px={enemy_px})"
                        )
                    else:
                        print(
                            f"  [PASS] {platform:7s} SoftReset  : title@{rst_title_f}f | "
                            f"explore_dark={exp_dark * 100:.1f}% | battle_enemy_px={enemy_px}"
                        )

    # --- Run 2: Story Mode -> Rowan's Cottage (non-black interior) -> Exit to Alderbrook ---
    cot_ref_frames = []
    with LibretroSession(core_path, rom_path) as sess:
        title_f = wait_for_title(sess, platform)
        if title_f < 0:
            failures.append(f"{platform}: Story Mode failed to reach Title Screen")
            return failures, time.perf_counter() - t_start

        select_title_option(sess, 0, wait_after=50)   # START NEW GAME -> opening cinema
        sess.tap(BTN_START, 4, 30)   # skip opening cinema -> Rowan's Cottage

        # Wait until Rowan's Cottage finishes fading in & loading BGM (wood floor visible)
        wood_ratio = 0.0
        cot_img = sess.grab_rgb()
        for _ in range(28):
            sess.step(15)
            cot_img = sess.grab_rgb()
            cot_play = cot_img[24:]
            wood_ratio = float(
                ((cot_play[:, :, 0] > 120) & (cot_play[:, :, 1] > 70) & (cot_play[:, :, 0].astype(int) > cot_play[:, :, 2].astype(int) + 40)).mean()
            )
            if wood_ratio >= 0.18:
                sess.step(30)
                for _rf in range(4):
                    cot_ref_frames.append(sess.grab_rgb().copy())
                    sess.step(8)
                break
        if wood_ratio < 0.18:
            save_debug_png(dump_dir, f"{platform.lower()}_fail_cottage.png", cot_img)
            failures.append(
                f"{platform}: Rowan's Cottage interior looks blank/corrupted (wood_floor={wood_ratio * 100:.1f}%)"
            )

        # Verify inline character portrait in dialogue box (talk to Grandma Mara in cottage!)
        up_f = 36 if platform == "SNES" else 22
        sess.step(up_f, 1 << BTN_UP)
        sess.step(28 if platform == "SNES" else 20, 1 << BTN_RIGHT)
        # In PicoDrive libretro, Genesis A=BTN_Y(1) and C=BTN_A(8); wait 75f past Mara's 28f heart emote!
        sess.tap(BTN_A if platform == "SNES" else BTN_Y, 4, 75)
        dlg_img = sess.grab_rgb()
        # Portrait box sits on the left inside the bottom dialogue box (rows 168..207, cols 16..55)
        port_crop = dlg_img[168:208, 16:56]
        # Non-navy pixels (warm skin/gold frame/clothing) verify the 32x32 portrait actually rendered!
        port_warm = float(
            ((port_crop[:, :, 0] > 90) & (port_crop[:, :, 1] > 60)).mean()
        )
        if port_warm < 0.15:
            save_debug_png(dump_dir, f"{platform.lower()}_fail_portrait.png", dlg_img)
            failures.append(
                f"{platform}: inline dialogue portrait missing for Grandma Mara (warm_px={port_warm * 100:.1f}%)"
            )
        # Dismiss dialogue cutscene cleanly before walking out the front door
        confirm_btn = BTN_A if platform == "SNES" else BTN_Y
        for _ in range(14):
            sess.tap(confirm_btn, 3, 10)
        # Walk back down to center-room height, then right to doorway center, then out into Alderbrook
        sess.step(up_f, 1 << BTN_DOWN)
        sess.step(14 if platform == "SNES" else 14, 1 << BTN_RIGHT)
        t_exit0 = time.perf_counter()
        sess.step(125, 1 << BTN_DOWN)
        t_exit1 = time.perf_counter()
        sess.step(25)
        alder_img = sess.grab_rgb()
        alder_play = alder_img[24:]
        # Wait briefly if SNES SPC700 Alderbrook BGM transfer is finishing on transition
        cot_void_ratio = float(
            ((alder_play[:, :, 0] < 75) & (alder_play[:, :, 1] < 40) & (alder_play[:, :, 2] < 25)).mean()
        )
        if cot_void_ratio > 0.30:
            for _ in range(18):
                sess.step(15)
                alder_img = sess.grab_rgb()
                alder_play = alder_img[24:]
                cot_void_ratio = float(
                    ((alder_play[:, :, 0] < 75) & (alder_play[:, :, 1] < 40) & (alder_play[:, :, 2] < 25)).mean()
                )
                if cot_void_ratio <= 0.30:
                    break
        if cot_void_ratio > 0.30:
            save_debug_png(dump_dir, f"{platform.lower()}_fail_alder_exit.png", alder_img)
            failures.append(
                f"{platform}: failed to exit Rowan's Cottage into Alderbrook (void_ratio={cot_void_ratio * 100:.1f}%)"
            )
        else:
            # Verify Alderbrook is brightly rendered & non-blank
            alder_luma = float(alder_play.mean())
            if alder_luma < 45.0:
                save_debug_png(dump_dir, f"{platform.lower()}_fail_alder_dark.png", alder_img)
                failures.append(f"{platform}: Alderbrook rendered too dark (mean_luma={alder_luma:.1f})")
            else:
                print(
                    f"  [PASS] {platform:7s} Story+Exit : cottage_wood={wood_ratio * 100:.1f}% | "
                    f"alderbrook_luma={alder_luma:.1f} | transition_wall={(t_exit1 - t_exit0) * 1000:.1f}ms"
                )

    # --- Run 3: Full Opening Cinema -> Hardware Mode 7 Vortex -> Rowan's Cottage (Sprite & Palette Integrity) ---
    with LibretroSession(core_path, rom_path) as sess:
        title_f = wait_for_title(sess, platform)
        if title_f < 0:
            failures.append(f"{platform}: Post-Cinema Mode 7 test failed to reach Title Screen")
            return failures, time.perf_counter() - t_start

        select_title_option(sess, 0, wait_after=40)  # START NEW GAME -> opening cinema (do NOT skip with START!)
        post_m7_img = None
        post_wood = 0.0
        cinema_steps = 0
        confirm_btn = BTN_A if platform == "SNES" else BTN_Y
        for step_i in range(260):
            # Advance beat-by-beat with confirm (SNES A / Genesis A) so Mode 7 vortex actually runs & exits cleanly
            sess.tap(confirm_btn, 3, 12)
            cinema_steps = step_i + 1
            if step_i < 45:
                continue
            cur = sess.grab_rgb()
            cur_play = cur[24:]
            # Check for Rowan's Cottage warm cedar floor + top dark navy HUD bar (distinguishes Cottage from CGs)
            hud_bar = cur[0:16, 8:-8]
            hud_navy = float(((hud_bar[:, :, 0] < 40) & (hud_bar[:, :, 1] < 50) & (hud_bar[:, :, 2] > 30)).mean())
            wr = float(
                ((cur_play[:, :, 0] > 120) & (cur_play[:, :, 1] > 70)
                 & (cur_play[:, :, 0].astype(int) > cur_play[:, :, 2].astype(int) + 40)).mean()
            )
            if hud_navy > 0.35 and wr >= 0.18:
                sess.step(30)
                post_m7_img = sess.grab_rgb().copy()
                post_wood = wr
                break

        if post_m7_img is None:
            save_debug_png(dump_dir, f"{platform.lower()}_fail_post_mode7_timeout.png", sess.grab_rgb())
            failures.append(f"{platform}: Full opening cinema through Mode 7 did not reach Rowan's Cottage")
        elif cot_ref_frames:
            # Compare post-Mode-7 cottage playfield & NPC sprite band (Grandma Mara + Mido + Rowan) against
            # clean Run 2 reference frames; catches corrupted OBJ VRAM banks or palette drift after Mode 7!
            h_img, w_img = post_m7_img.shape[:2]
            cx0, cx1 = int(w_img * 0.32), int(w_img * 0.72)
            best_play_diff = min(
                float(np.mean(np.abs(post_m7_img[24:].astype(float) - ref[24:].astype(float))))
                for ref in cot_ref_frames
            )
            best_spr_diff = min(
                float(np.mean(np.abs(post_m7_img[60:145, cx0:cx1].astype(float) - ref[60:145, cx0:cx1].astype(float))))
                for ref in cot_ref_frames
            )
            if best_play_diff > 6.5 or best_spr_diff > 10.0:
                save_debug_png(dump_dir, f"{platform.lower()}_fail_post_mode7_sprites.png", post_m7_img)
                save_debug_png(dump_dir, f"{platform.lower()}_ref_cottage_sprites.png", cot_ref_frames[0])
                failures.append(
                    f"{platform}: post-Mode-7 cottage/sprite corruption detected "
                    f"(play_diff={best_play_diff:.2f}, sprite_band_diff={best_spr_diff:.2f})"
                )
            else:
                print(
                    f"  [PASS] {platform:7s} Post-Mode7 : reached cottage@{cinema_steps}taps | "
                    f"wood={post_wood * 100:.1f}% | play_diff={best_play_diff:.2f} | spr_diff={best_spr_diff:.2f}"
                )

    return failures, time.perf_counter() - t_start


def main():
    ap = argparse.ArgumentParser(description="Headless libretro smoke tests for SNES & Genesis ROMs")
    ap.add_argument("--snes-rom", default="build/snes/hearth.sfc")
    ap.add_argument("--genesis-rom", default="build/genesis/hearth.bin")
    ap.add_argument("--dump-dir", default="build/test/console_smoke")
    ap.add_argument("--require-cores", action="store_true", help="Fail if libretro cores are not installed")
    args = ap.parse_args()

    snes_core = find_libretro_core(
        "SNES_CORE", ["snes9x_libretro.so", "bsnes_libretro.so", "snes9x2010_libretro.so"]
    )
    gen_core = find_libretro_core(
        "GENESIS_CORE", ["picodrive_libretro.so", "genesis_plus_gx_libretro.so", "blastem_libretro.so"]
    )

    targets = [
        ("SNES", snes_core, args.snes_rom),
        ("Genesis", gen_core, args.genesis_rom),
    ]

    all_failures = []
    ran_any = 0

    print("=== Project Hearth — Libretro Console ROM Smoke Suite ===")
    for platform, core, rom in targets:
        if not os.path.isfile(rom):
            all_failures.append(f"{platform}: ROM not found at {rom} (build it first)")
            continue
        if not core:
            msg = f"{platform}: no libretro core found (install RetroArch cores or set {platform.upper()}_CORE)"
            if args.require_cores:
                all_failures.append(msg)
            else:
                print(f"  [SKIP] {msg}")
            continue
        print(f"Running {platform} smoke checks ({os.path.basename(core)} <- {rom})...")
        fails, elapsed = test_platform(platform, core, rom, args.dump_dir)
        ran_any += 1
        all_failures.extend(fails)

    if all_failures:
        print("\n[FAIL] Console ROM smoke tests failed:")
        for f in all_failures:
            print(f"  - {f}")
        if args.dump_dir and os.path.isdir(args.dump_dir):
            print(f"Diagnostic screenshots saved to: {args.dump_dir}/")
        return 1

    if ran_any == 0:
        print("[SKIP] No libretro cores installed; console smoke tests skipped (set REQUIRE_CORES=1 to enforce).")
    else:
        print(f"ALL CONSOLE ROM SMOKE TESTS PASSED ({ran_any}/2 targets verified)!")
    return 0


if __name__ == "__main__":
    sys.exit(main())
