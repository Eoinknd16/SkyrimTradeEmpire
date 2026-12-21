"""Inspect the actual serialized quest, objectives, targets and ESL record count."""
import struct
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import make_esp


def records(data):
    pos = 0
    while pos < len(data):
        sig, size, _, form = struct.unpack_from("<4sIII", data, pos)
        end = pos + size + (0 if sig == b"GRUP" else 24)
        assert pos + 24 <= end <= len(data)
        payload = data[pos+24:end]
        yield sig, form, payload
        if sig == b"GRUP":
            yield from records(payload)
        pos = end


def test_charter():
    entries = list(records(make_esp.build()))
    assert struct.unpack_from("<II", entries[0][2], 10) == (len(entries)-1, 0x83A)
    refs = [fid & 0xFFFFFF for sig, fid, data in entries if sig == b"REFR"]
    assert sorted(refs) == [*range(0x810,0x818),0x820,*range(0x830,0x83A)]
    counters = {fid: data for sig, fid, data in entries if sig == b"ACTI"}
    assert len(counters) == 11
    assert b"TE_TableMarketDesk" in counters[0x100082A]
    for local, name, bounds in [(0x826, "MarketDesk", (-35, -18, 0, 35, 18, 82)),
                                 (0x827, "CountingBox", (-14, -11, 0, 14, 10, 17))]:
        record = counters[0x1000000 | local]
        assert ("TradeEmpire\\" + name + ".nif").encode() + bytes(1) in record
        assert struct.pack("<6h", *bounds) in record
        asset = (Path(__file__).resolve().parents[1] / "package/Meshes/TradeEmpire" / (name + ".nif")).read_bytes()
        assert asset.startswith(b"Gamebryo File Format") and b"bhkCollisionObject" in asset
        assert b"bhkConvexVerticesShape" in asset and b"BSTriShape" in asset
        assert b"BSFadeNode" in asset and b"BSLightingShaderProperty" in asset
        assert asset.count(struct.pack("<II", 0x80000301,0x19)) == (5 if local == 0x826 else 3)
        assert b"TE_Plain" + name.encode() in counters[0x1000000 | (local+2)]
        assert b"brass.dds" in asset and b"oak.dds" in asset
    for local in (0x807, 0x808):
        assert b"TradeEmpire\\Hall.nif" in counters[0x1000000 | local]
    mesh = (Path(__file__).resolve().parents[1] / "package/Meshes/TradeEmpire/Hall.nif").read_bytes()
    assert mesh.startswith(b"Gamebryo File Format") and b"bhkListShape" in mesh
    assert b"bhkConvexVerticesShape" in mesh and b"BSTriShape" in mesh
    for local in (0x801, 0x804, 0x805, 0x806):
        record = counters[0x1000000 | local]
        width = 64 if local >= 0x805 else 128
        model = b"WRMarketStand03.nif" if local >= 0x805 else b"WRMarketStand01.nif"
        assert model + bytes(1) in record
        assert struct.pack("<6h", -width, -128, 0, width, 128, 256) in record
    quests = {fid: data for sig, fid, data in entries if sig == b"QUST"}
    assert sorted(quests) == [0x1000800, 0x1000825, 0x100082B, 0x100082C]
    network = quests[0x100082C]
    assert b"Network" + bytes([5,1,1]) in network and b"By Road and River" in network
    assert network.count(b"QOBJ") == network.count(b"QSTA") == 6
    rival = quests[0x100082B]
    assert b"TradeEmpire_Guide" in rival and b"Rival" + bytes([5,1,1]) in rival
    assert rival.count(b"QOBJ") == rival.count(b"QSTA") == 2
    assert b"A Rival's Price" in rival and b"TE_RivalHouses" in rival
    data = quests[0x1000825]
    objectives, markers = [], []
    while data:
        tag, size = struct.unpack_from("<4sH", data)
        field, data = data[6:6+size], data[6+size:]
        assert len(field) == size
        if tag == b"VMAD":
            assert b"TradeEmpire_Guide" in field
        if tag == b"QOBJ":
            objectives.append(int.from_bytes(field, "little"))
        if tag == b"QSTA":
            assert field == bytes(8)
            markers.append(objectives[-1])
    assert objectives == list(range(10, 100, 10))
    assert markers == list(range(10, 100, 10))


if __name__ == "__main__":
    test_charter()
