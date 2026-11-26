import math
import struct
import unittest

from tools import timer_probe


BASE, QUEST, ZONE = 0x140000000, 0x100000, 0x200000
ROOT, ACTOR, EFFECTS = 0x300000, 0x400000, 0x500000


class Fixture:
    def __init__(self):
        self.fields = {}
        self.put(BASE + timer_probe.QUEST_ROOT, "Q", QUEST)
        self.put(BASE + timer_probe.ZONE_ROOT, "Q", ZONE)
        self.put(QUEST + 0x4C, "i4xi", 502, 2)
        self.put(ZONE + 0xAED0, "i", 101)
        self.put(BASE + timer_probe.PLAYER_ROOT, "Q", ROOT)
        self.put(ROOT + 0x50, "Q", ACTOR)
        self.put(ACTOR + 0x7D20, "Q", EFFECTS)
        self.put(EFFECTS + 0x690, "f12xfi28xf", 110.0, 80.0, 10, 52.0)
        weapon = self.chain(ACTOR + 0xC0, (0x8, 0x78, 0x2E8), 0x600000)
        equipment = self.chain(ACTOR + 0x80, (0x80, 0x18, 0x460), 0x700000)
        self.put(weapon + 0x34, "2i", 6, -1)
        timers = [0.0] * 40
        cooldowns = [0.0] * 40
        timers[6], timers[26] = 32.0, 90.0
        cooldowns[6], cooldowns[26] = 100.0, 300.0
        self.put(equipment + 0xA8C, "40f", *timers)
        self.put(equipment + 0x99C, "40f", *cooldowns)
        self.weapon = weapon

    def put(self, address, fmt, *values):
        data = struct.pack("<" + fmt, *values)
        self.fields[address, len(data)] = data

    def chain(self, address, offsets, first):
        for index, offset in enumerate(offsets):
            pointer = first + index * 0x10000
            self.put(address, "Q", pointer)
            address = pointer + offset
        return address

    def read(self, address, size):
        return self.fields.get((address, size))


class TimerProbeTest(unittest.TestCase):
    def test_reads_raw_fields_and_only_valid_equipped_ids(self):
        fixture = Fixture()
        sample = timer_probe.sample(fixture.read, BASE)
        self.assertEqual(sample["consumables"], {
            "attack_raw": 80.0, "attack_variant": 10,
            "dash_juice_raw": 110.0, "demon_powder_raw": 52.0,
        })
        self.assertEqual(sample["tools"], [{
            "slot": 1, "id": 6, "active_raw": 32.0, "active_max_raw": 90.0,
            "cooldown_raw": 100.0, "cooldown_max_raw": 300.0,
        }])

    def test_town_clears_timers_and_expedition_reads_them(self):
        fixture = Fixture()
        fixture.put(QUEST + 0x4C, "i4xi", -1, 0)
        fixture.put(ZONE + 0xAED0, "i", 305)
        sample = timer_probe.sample(fixture.read, BASE)
        self.assertIsNone(sample["consumables"])
        self.assertIsNone(sample["tools"])
        fixture.put(ZONE + 0xAED0, "i", 109)
        self.assertIsNotNone(timer_probe.sample(fixture.read, BASE)["consumables"])

    def test_drops_sample_across_a_transition(self):
        fixture = Fixture()
        def read(address, size):
            if address == EFFECTS + 0x690:
                fixture.put(QUEST + 0x4C, "i4xi", 502, 3)
            return fixture.read(address, size)
        sample = timer_probe.sample(read, BASE)
        self.assertIsNone(sample["consumables"])
        self.assertIsNone(sample["tools"])

    def test_rejects_tool_swap_and_preserves_other_group(self):
        fixture = Fixture()
        def read(address, size):
            if address == 0x720460 + 0xA8C:
                fixture.put(fixture.weapon + 0x34, "2i", 7, -1)
            return fixture.read(address, size)
        sample = timer_probe.sample(read, BASE)
        self.assertIsNone(sample["tools"])
        self.assertIsNotNone(sample["consumables"])

    def test_nonfinite_fields_and_unreadable_pointer(self):
        fixture = Fixture()
        fixture.put(EFFECTS + 0x690, "f12xfi28xf", 0.0, math.nan, 10, math.inf)
        sample = timer_probe.sample(fixture.read, BASE)
        self.assertIsNone(sample["consumables"]["attack_raw"])
        self.assertIsNone(sample["consumables"]["demon_powder_raw"])
        fixture.put(ACTOR + 0x7D20, "Q", 7)
        self.assertIsNone(timer_probe.sample(fixture.read, BASE)["consumables"])

    def test_inventory_is_opt_in_and_preserves_discriminators(self):
        fixture = Fixture()
        fixture.put(EFFECTS + 0x38, "75f", 42.0, *([0.0] * 74))
        base = timer_probe.INVENTORY_START
        block = bytearray(timer_probe.INVENTORY_END - base)
        struct.pack_into("<f", block, 0x6B0 - base, 30.5)
        struct.pack_into("<i", block, 0x6BC - base, 1)
        struct.pack_into("<f", block, 0x76C - base, math.inf)
        fixture.put(EFFECTS + base, f"{len(block)}s", bytes(block))
        reads = []

        def read(address, size):
            reads.append(address)
            return fixture.read(address, size)

        basic = timer_probe.sample(read, BASE)["consumables"]
        self.assertNotIn("inventory", basic)
        self.assertNotIn(EFFECTS + base, reads)
        self.assertNotIn(EFFECTS + 0x38, reads)
        extended = timer_probe.sample(read, BASE, inventory=True)["consumables"]["inventory"]
        self.assertEqual(extended["song_and_orchestra_raw"][0], 42.0)
        self.assertEqual(extended["effect_fields_raw"]["defense_item"], 30.5)
        self.assertEqual(extended["discriminators"]["defense_pill"], 1)
        self.assertIsNone(extended["effect_fields_raw"]["protective_polish"])

    def test_inventory_discards_replaced_effect_object(self):
        fixture = Fixture()

        def read(address, size):
            if address == EFFECTS + timer_probe.INVENTORY_START:
                fixture.put(ACTOR + 0x7D20, "Q", EFFECTS + 0x1000)
            return fixture.read(address, size)

        sample = timer_probe.sample(read, BASE, inventory=True)
        self.assertIsNone(sample["consumables"])
        self.assertIsNotNone(sample["tools"])


if __name__ == "__main__":
    unittest.main()
