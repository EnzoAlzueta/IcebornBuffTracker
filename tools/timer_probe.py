"""Capture candidate local-player timers on the supported Iceborne build."""

import argparse
import ctypes as ct
from ctypes import wintypes as win
from datetime import datetime
import hashlib
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import time


GAME_SHA256 = "c2ebbbd2c49f216d484e31a5219bed419eb1e5e7d206d02cba040a3ab79d90ea"
GAME_PROFILE = 421810
PLAYER_ROOT = 0x050139A0
QUEST_ROOT = 0x0500ED30
ZONE_ROOT = 0x0500ECA0
PERIOD = 0.2
TOOL_COUNT = 20
USER_ADDRESS_LIMIT = 0x800000000000
INVENTORY_START = 0x5DC
INVENTORY_END = 0x7CC
# Source-backed research fields. These values retain the game's raw semantics.
INVENTORY_FIELDS = {
    "poison": 0x5DC, "venom": 0x5E0, "fireblight": 0x5EC,
    "thunderblight": 0x5F0, "waterblight": 0x5F4, "iceblight": 0x5F8,
    "dragonblight": 0x5FC, "bleeding": 0x600, "effluvia": 0x608,
    "defense_down": 0x60C, "resistance_down": 0x614, "blastblight": 0x620,
    "blastscourge": 0x63C, "dash_juice": 0x690, "wiggly_litchy": 0x694,
    "astera_jerky": 0x698, "attack_item": 0x6A0, "defense_item": 0x6B0,
    "demon_powder": 0x6C4, "hardshell_powder": 0x6C8,
    "attack_ammo_or_drug": 0x6CC, "defense_ammo_or_drug": 0x6D0,
    "cool_drink": 0x6EC, "hot_drink": 0x6F0, "health_regeneration": 0x6F8,
    "cold_resistance": 0x6FC, "snowman_head": 0x708, "powercone": 0x718,
    "ice_resistance": 0x71C, "cool_cat": 0x7C8,
    "element_acceleration": 0x730, "latent_power": 0x738, "adrenaline": 0x754,
    "fortify": 0x764, "protective_polish": 0x76C, "affinity_sliding": 0x770,
    "frostcraft": 0x788, "offensive_guard": 0x79C, "coalescence": 0x7A0,
}
INVENTORY_VARIANTS = {
    "blast_kind": 0x62C, "attack_item": 0x6A4, "defense_item": 0x6B4,
    "defense_pill": 0x6BC, "attack_drug": 0x6D4, "defense_drug": 0x6D8,
}


def fields(read, address, fmt):
    size = struct.calcsize("<" + fmt)
    if not 0x10000 <= address <= USER_ADDRESS_LIMIT - size:
        return None
    data = read(address, size)
    return struct.unpack("<" + fmt, data) if data is not None and len(data) == size else None


def follow(read, address, offsets):
    for offset in offsets:
        pointer = fields(read, address, "Q")
        if not pointer or not 0x10000 <= pointer[0] < USER_ADDRESS_LIMIT:
            return 0
        address = pointer[0] + offset
    return address


def scene(read, base):
    quest = follow(read, base + QUEST_ROOT, (0,))
    zone = follow(read, base + ZONE_ROOT, (0xAED0,))
    quest_fields = fields(read, quest + 0x4C, "i4xi") if quest else None
    stage = fields(read, zone, "i")
    if quest_fields is None or stage is None:
        return None
    return quest, *quest_fields, stage[0]


def finite(value):
    return value if math.isfinite(value) else None


def effect_inventory(read, address):
    melodies = fields(read, address + 0x38, "75f")
    block = fields(read, address + INVENTORY_START, f"{INVENTORY_END - INVENTORY_START}s")
    raw = variants = None
    if block:
        data = block[0]
        raw = {name: finite(struct.unpack_from("<f", data, offset - INVENTORY_START)[0])
               for name, offset in INVENTORY_FIELDS.items()}
        variants = {name: struct.unpack_from("<i", data, offset - INVENTORY_START)[0]
                    for name, offset in INVENTORY_VARIANTS.items()}
    return {
        "song_and_orchestra_raw": [finite(value) for value in melodies] if melodies else None,
        "effect_fields_raw": raw,
        "discriminators": variants,
    }


def consumables(read, actor, inventory=False):
    address = follow(read, actor + 0x7D20, (0,))
    data = fields(read, address + 0x690, "f12xfi28xf") if address else None
    extended = effect_inventory(read, address) if address and inventory else None
    if data is None or follow(read, actor + 0x7D20, (0,)) != address:
        return None
    dash, attack, variant, powder = data
    result = {
        "attack_raw": finite(attack),
        "attack_variant": variant,
        "dash_juice_raw": finite(dash),
        "demon_powder_raw": finite(powder),
    }
    if extended is not None:
        result["inventory"] = extended
    return result


def tools(read, actor):
    weapon = follow(read, actor + 0xC0, (0x8, 0x78, 0x2E8))
    equipment = follow(read, actor + 0x80, (0x80, 0x18, 0x460))
    slots = fields(read, weapon + 0x34, "2i") if weapon else None
    if slots is None or not equipment:
        return None
    cooldowns = fields(read, equipment + 0x99C, f"{2 * TOOL_COUNT}f")
    timers = fields(read, equipment + 0xA8C, f"{2 * TOOL_COUNT}f")
    if (cooldowns is None or timers is None or fields(read, weapon + 0x34, "2i") != slots
            or follow(read, actor + 0xC0, (0x8, 0x78, 0x2E8)) != weapon
            or follow(read, actor + 0x80, (0x80, 0x18, 0x460)) != equipment):
        return None
    return [
        {"slot": slot, "id": tool_id,
         "active_raw": finite(timers[tool_id]),
         "active_max_raw": finite(timers[tool_id + TOOL_COUNT]),
         "cooldown_raw": finite(cooldowns[tool_id]),
         "cooldown_max_raw": finite(cooldowns[tool_id + TOOL_COUNT])}
        for slot, tool_id in enumerate(slots, 1) if 0 <= tool_id < TOOL_COUNT
    ]


def sample(read, base, inventory=False):
    start = scene(read, base)
    if start is None:
        return None
    _, quest, state, stage = start
    result = {"quest": quest, "state": state, "stage": stage, "consumables": None, "tools": None}
    active_quest = quest > 0 and state == 2
    expedition = stage in (101, 102, 103, 104, 105, 108, 109) and (
        state == 0 or (state == 2 and quest <= 0))
    if not (active_quest or expedition):
        return result
    root = base + PLAYER_ROOT
    actor = follow(read, root, (0x50, 0))
    if actor:
        buff_reading = consumables(read, actor, inventory)
        tool_reading = tools(read, actor)
        if follow(read, root, (0x50, 0)) == actor and scene(read, base) == start:
            result.update(consumables=buff_reading, tools=tool_reading)
    return result


def local_game_pid():
    command = ["powershell.exe", "-NoProfile", "-Command",
               "(Get-Process MonsterHunterWorld -ErrorAction SilentlyContinue).Id"]
    result = subprocess.run(command, capture_output=True, text=True)
    ids = result.stdout.split()
    if len(ids) != 1 or not ids[0].isdigit():
        raise RuntimeError("Start one copy of Monster Hunter: World before running the probe.")
    return int(ids[0])


class GameMemory:
    def __init__(self, pid):
        kernel = ct.WinDLL("kernel32", use_last_error=True)
        psapi = ct.WinDLL("psapi", use_last_error=True)
        self.open = kernel.OpenProcess
        self.open.argtypes = (win.DWORD, win.BOOL, win.DWORD)
        self.open.restype = win.HANDLE
        self.close = kernel.CloseHandle
        self.close.argtypes = (win.HANDLE,)
        self.close.restype = win.BOOL
        self.read = kernel.ReadProcessMemory
        self.read.argtypes = (win.HANDLE, ct.c_void_p, ct.c_void_p, ct.c_size_t, ct.POINTER(ct.c_size_t))
        self.read.restype = win.BOOL
        self.exit_code = kernel.GetExitCodeProcess
        self.exit_code.argtypes = (win.HANDLE, ct.POINTER(win.DWORD))
        self.exit_code.restype = win.BOOL
        game_path = kernel.QueryFullProcessImageNameW
        game_path.argtypes = (win.HANDLE, win.DWORD, win.LPWSTR, ct.POINTER(win.DWORD))
        game_path.restype = win.BOOL
        module_list = psapi.EnumProcessModules
        module_list.argtypes = (win.HANDLE, ct.POINTER(win.HMODULE), win.DWORD, ct.POINTER(win.DWORD))
        module_list.restype = win.BOOL

        self.handle = self.open(0x0400 | 0x0010, False, pid)
        if not self.handle:
            raise ct.WinError(ct.get_last_error())
        try:
            size = win.DWORD(32768)
            path = ct.create_unicode_buffer(size.value)
            if not game_path(self.handle, 0, path, ct.byref(size)):
                raise ct.WinError(ct.get_last_error())
            executable = Path(path.value)
            if executable.name.casefold() != "monsterhunterworld.exe":
                raise RuntimeError("The selected process is not Monster Hunter: World.")
            with executable.open("rb") as source:
                if hashlib.file_digest(source, "sha256").hexdigest() != GAME_SHA256:
                    raise RuntimeError("Unsupported game executable. No timer fields were read.")
            image = win.HMODULE()
            needed = win.DWORD()
            if (not module_list(self.handle, ct.byref(image), ct.sizeof(image), ct.byref(needed))
                    or not image.value or needed.value < ct.sizeof(image)):
                raise RuntimeError("Could not resolve the game image base.")
            self.base = image.value
        except BaseException:
            self.close(self.handle)
            raise

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close(self.handle)

    def alive(self):
        code = win.DWORD()
        return self.exit_code(self.handle, ct.byref(code)) and code.value == 259

    def copy(self, address, size):
        data = ct.create_string_buffer(size)
        copied = ct.c_size_t()
        if self.read(self.handle, address, data, size, ct.byref(copied)) and copied.value == size:
            return data.raw
        return None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pid", type=int)
    parser.add_argument("--seconds", type=int, default=420)
    parser.add_argument("--inventory", action="store_true",
                        help="Record candidate consumable, song, orchestra, skill and debuff fields.")
    args = parser.parse_args()
    if not 1 <= args.seconds <= 1800 or args.pid is not None and args.pid < 1:
        parser.error("Use 1–1800 seconds and a positive process ID.")
    if os.name != "nt" or ct.sizeof(ct.c_void_p) != 8:
        parser.error("Requires 64-bit Python 3.11+ on Windows.")
    try:
        pid = args.pid or local_game_pid()
        with GameMemory(pid) as memory:
            folder = Path(__file__).resolve().parents[1] / "captures"
            folder.mkdir(exist_ok=True)
            output = folder / f"timer-{datetime.now():%Y%m%d-%H%M%S-%f}.jsonl"
            print(f"Recording candidate timer fields to {output}", flush=True)
            with output.open("x", encoding="utf-8", buffering=1) as log:
                log.write(json.dumps({"profile": GAME_PROFILE, "pid": pid, "period_ms": 200,
                                      "effect_inventory": args.inventory}) + "\n")
                start = time.monotonic()
                end = start + args.seconds
                while (now := time.monotonic()) < end and memory.alive():
                    captured_at = time.time_ns() // 1_000_000
                    reading = sample(memory.copy, memory.base, args.inventory)
                    log.write(json.dumps({"elapsed_ms": round((now - start) * 1000),
                                          "utc_ms": captured_at, "reading": reading},
                                         allow_nan=False) + "\n")
                    time.sleep(max(0, min(end, now + PERIOD) - time.monotonic()))
    except KeyboardInterrupt:
        return 0
    except (OSError, RuntimeError) as error:
        parser.exit(1, f"{error}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
