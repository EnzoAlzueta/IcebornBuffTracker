"""Inspect the candidate World 421810 HUD manager and its active gauge, read-only."""
import json
import struct

from timer_probe import GameMemory, fields, local_game_pid


HUD_MENU_ROOT = 0x051C4640
ACTIVE_OBJECTS = 0x260
TEXT_RANGE = (0x1000, 0x2E12200)
RDATA_RANGE = (0x2E13000, 0x3E78000)
DATA_RANGE = (0x3E78000, 0x5216000)


def pointer(read, address):
    entry = fields(read, address, "Q")
    return entry[0] if entry else 0


def type_name(read, base, instance):
    # MtObject virtual slot 4 supplies its type descriptor. Recognize a simple
    # address-returning getter without calling functions in the game process.
    vtable = pointer(read, instance)
    if not RDATA_RANGE[0] <= vtable - base < RDATA_RANGE[1] - 40:
        return None
    getter = pointer(read, vtable + 32)
    if not TEXT_RANGE[0] <= getter - base < TEXT_RANGE[1] - 8:
        return None
    code = read(getter, 8)
    if not code or code[:3] != bytes.fromhex("48 8d 05") or code[7] != 0xc3:
        return None
    descriptor = getter + 7 + struct.unpack_from("<i", code, 3)[0]
    if not DATA_RANGE[0] <= descriptor - base < DATA_RANGE[1] - 16:
        return None
    name = pointer(read, descriptor + 8)
    if not RDATA_RANGE[0] <= name - base < RDATA_RANGE[1] - 80:
        return None
    raw = read(name, 80)
    if raw and b"\x00" in raw:
        return raw.split(b"\x00", 1)[0].decode("ascii", errors="replace")
    return None


def inspect(read, base):
    manager = pointer(read, base + HUD_MENU_ROOT)
    kind = type_name(read, base, manager)
    report = {"manager_type": kind, "gauges": []}
    if kind != "sMhGUI":
        return report
    header = manager + ACTIVE_OBJECTS + 8
    layout = fields(read, header, "II8xQ")
    if not layout:
        return report
    length, capacity, data = layout
    if not 0 < length <= capacity <= 1024:
        return report
    objects = fields(read, data, f"{length}Q")
    if not objects:
        return report
    gauges = []
    for obj in objects:
        if obj and type_name(read, base, obj) == "uGUIHudGauge":
            gauges.append(hex(obj))
    if (fields(read, header, "II8xQ") == layout and fields(read, data, f"{length}Q") == objects
            and pointer(read, base + HUD_MENU_ROOT) == manager):
        report.update(active_objects=length, gauges=gauges)
    return report


if __name__ == "__main__":
    pid = local_game_pid()
    with GameMemory(pid) as game:
        print(json.dumps({"pid": pid, **inspect(game.copy, game.base)}, indent=2))
