"""Build a bounded timer panel from one verified local-player sample."""

from dataclasses import dataclass
import math

from .timer_probe import GAME_PROFILE


MANTLES = {
    1: ("temporal-mantle", "Temporal Mantle"),
    3: ("rocksteady-mantle", "Rocksteady Mantle"),
}


@dataclass(frozen=True)
class TimerRow:
    effect: str
    label: str
    state: str
    remaining_seconds: float

    @property
    def time_text(self):
        minutes, seconds = divmod(math.ceil(self.remaining_seconds), 60)
        return f"{minutes}:{seconds:02d}"


def valid_timer(value):
    return value is not None and math.isfinite(value) and value >= 0


def timer_rows(profile, reading):
    """Return visible rows in equipped-slot order, followed by Might Seed."""
    if profile != GAME_PROFILE or reading is None:
        return ()
    quest, state, stage = (reading[key] for key in ("quest", "state", "stage"))
    active_quest = quest > 0 and state == 2
    guiding_lands = quest == -1 and state == 0 and stage == 109
    if not (active_quest or guiding_lands):
        return ()

    equipped = {tool["slot"]: tool for tool in reading["tools"] or ()}
    rows = []
    for slot in (1, 2):
        tool = equipped.get(slot)
        if tool is None or tool["id"] not in MANTLES:
            continue
        active, cooldown = tool["active_raw"], tool["cooldown_raw"]
        if not valid_timer(active):
            continue
        effect, label = MANTLES[tool["id"]]
        if active > 0:
            rows.append(TimerRow(effect, label, "active", active))
        elif valid_timer(cooldown) and cooldown > 0:
            rows.append(TimerRow(effect, label, "cooldown", cooldown))

    buff = reading["consumables"]
    if buff and buff["attack_variant"] == 10:
        attack = buff["attack_raw"]
        if valid_timer(attack) and attack > 0:
            rows.append(TimerRow("might-seed", "Might Seed", "active", attack))
    return tuple(rows)
