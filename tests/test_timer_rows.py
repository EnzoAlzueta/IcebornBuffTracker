import json
from pathlib import Path
import unittest

from tools.timer_probe import GAME_PROFILE
from tools.timer_rows import timer_rows


CAPTURES = Path(__file__).resolve().parents[1] / "tests" / "fixtures"


class TimerRowsTest(unittest.TestCase):
    def load_capture(self, filename):
        with (CAPTURES / filename).open(encoding="utf-8") as source:
            profile = json.loads(next(source))["profile"]
            samples = (json.loads(line) for line in source)
            return {
                sample["elapsed_ms"]: timer_rows(profile, sample["reading"])
                for sample in samples
            }

    def test_guiding_lands_replay(self):
        rows = self.load_capture("guiding-lands.jsonl")
        self.assertEqual(rows[133281], ())
        self.assertEqual(
            [(row.effect, row.state) for row in rows[307542]],
            [("rocksteady-mantle", "active"), ("temporal-mantle", "cooldown"),
             ("might-seed", "active")],
        )
        self.assertEqual(rows[357063][-1].time_text, "3:00")
        self.assertNotIn("might-seed", [row.effect for row in rows[541820]])
        self.assertTrue(rows[568429])
        self.assertEqual(rows[568630], ())

    def test_quest_replay(self):
        rows = self.load_capture("quest.jsonl")
        self.assertEqual(rows[1171708], ())
        self.assertEqual(
            [(row.effect, row.state, row.time_text) for row in rows[1257830]],
            [("temporal-mantle", "active", "1:55"), ("might-seed", "active", "3:00")],
        )
        self.assertEqual(rows[1321592][0].time_text, "0:13")
        self.assertEqual(rows[1321795][0].state, "cooldown")
        self.assertEqual(rows[1321795][0].time_text, "5:00")
        self.assertEqual(rows[1442697][-1].time_text, "0:01")
        self.assertEqual([row.effect for row in rows[1442898]], ["temporal-mantle"])
        self.assertTrue(rows[1706966])
        self.assertEqual(rows[1707167], ())
        self.assertEqual(rows[1762586], ())

    def test_unknown_active_value_cannot_be_inferred_from_cooldown(self):
        reading = {
            "quest": 30001, "state": 2, "stage": 105,
            "tools": [{"slot": 1, "id": 1, "active_raw": None, "cooldown_raw": 300.0}],
            "consumables": {"attack_variant": 25, "attack_raw": 20.0},
        }
        self.assertEqual(timer_rows(GAME_PROFILE, reading), ())
        reading["tools"][0].update(active_raw=0.0, cooldown_raw=0.0)
        self.assertEqual(timer_rows(GAME_PROFILE, reading), ())
        reading["tools"][0]["active_raw"] = 90.0
        self.assertTrue(timer_rows(GAME_PROFILE, reading))
        self.assertEqual(timer_rows(0, reading), ())
        reading["tools"][0]["id"] = 6
        self.assertEqual(timer_rows(GAME_PROFILE, reading), ())
