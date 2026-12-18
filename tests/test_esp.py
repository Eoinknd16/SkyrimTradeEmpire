"""Regression test: an upgrade retains existing forms and has distinct stall roles."""
import importlib.util
from pathlib import Path
import struct
import unittest

spec = importlib.util.spec_from_file_location("make_esp", Path(__file__).parents[1] / "tools/make_esp.py")
esp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(esp)

def records(data):
    pos = 0
    while pos < len(data):
        sig, size = struct.unpack_from("<4sI", data, pos)
        if sig == b"GRUP":
            yield from records(data[pos + 24:pos + size])
            pos += size
        else:
            form = struct.unpack_from("<I", data, pos + 12)[0]
            yield sig, form, data[pos + 24:pos + 24 + size]
            pos += size + 24
    assert pos == len(data)

class EspTests(unittest.TestCase):
    def test_console_requests(self):
        forms = {form & 0xFFFFFF: (sig, payload) for sig, form, payload in records(esp.build()) if form}
        for index,name in enumerate(("TE_SetXP","TE_SetRep","TE_AdvanceDays","TE_UnlockTier")):
            sig, payload = forms[0x821 + index]
            self.assertEqual(sig, b"GLOB")
            self.assertIn(name.encode()+b"\0", payload)
            self.assertEqual(struct.unpack("<f",payload[-4:])[0], -1)
        self.assertEqual(len(forms), 18)

    def test_stall_roles(self):
        forms = {form & 0xFFFFFF: (sig, payload) for sig, form, payload in records(esp.build()) if form}
        self.assertEqual(forms[0x801][0], b"ACTI")
        self.assertEqual(forms[0x804][0], b"ACTI")
        self.assertIn(b"TradeEmpire_MarketStall\0", forms[0x801][1])
        self.assertIn(b"TradeEmpire_PartyMarketStall\0", forms[0x804][1])
        model = b"Architecture\\Whiterun\\WRBuildings\\WRMarketStand01.nif\0"
        self.assertIn(model, forms[0x801][1])
        self.assertIn(model, forms[0x804][1])
        for form in range(0x810, 0x818):
            self.assertEqual(forms[form][0], b"REFR")
        self.assertEqual(forms[0x820][0], b"REFR")
        self.assertEqual(forms[0x803][0], b"CELL")

if __name__ == "__main__":
    unittest.main()
