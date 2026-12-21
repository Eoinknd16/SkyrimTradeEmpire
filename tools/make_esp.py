"""Builds TradeEmpire.esp, the in-game objects the DLL works with:

- 0x800  QUST  The quest that gives the mod its Mod Configuration page (MCM Helper).
- 0x801  ACTI  The market stall counter. The DLL places one in the world when a player
               sets up a stall, and opens the shop menu when it's activated.
- 0x804  ACTI  Separate read-only party stall, same model, never grants owner controls.
- 0x805 / 0x806  ACTI  Single-width starter cart and its party mirror.
- 0x802  CONT  The stock chest base.
- 0x803  CELL  A small interior cell nobody can reach, holding the stock chests.
- 0x810+ REFR  Stock chests, one per shop slot (STOCK_SLOTS of them). Shops keep their
               stock in a real chest so the game saves it and the normal container menu
               works for stocking.
- 0x820  REFR  The browse chest: a party member's shop is copied into it while you
               browse it in Skyrim Together (taking an item out buys it).

The plugin is ESL-flagged, so it doesn't use a load order slot. Record layouts follow
xEdit's definitions (wbDefinitionsTES5.pas). Same approach as TogetherSync's make_esp.py.

Usage: python make_esp.py <output path>
"""

import os
import struct
import sys

PLUGIN_NAME = "TradeEmpire"
MASTERS = ["Skyrim.esm"]
SELF_INDEX = len(MASTERS)               # our own forms use the index after our masters
QUEST_ID = (SELF_INDEX << 24) | 0x800   # first FormID available to an ESL
STALL_BASE_ID = (SELF_INDEX << 24) | 0x801
REMOTE_STALL_BASE_ID = (SELF_INDEX << 24) | 0x804
CHEST_BASE_ID = (SELF_INDEX << 24) | 0x802
STORAGE_CELL_ID = (SELF_INDEX << 24) | 0x803
FIRST_CHEST_REF = 0x810                  # the DLL looks these up as "TradeEmpire.esp|810" and up
STOCK_SLOTS = 18                          # must match Shops.cpp kStockSlots
MIRROR_CHEST_REF = 0x820                 # Coop.cpp kMirrorChestLocal
PLAYER_REF = 0x00000014                  # Skyrim.esm "Player" reference (master index 0)
FORM_VERSION = 44                        # Skyrim SE records

# Vanilla Whiterun market stand; resolve it from the installed game assets.
# No model files are redistributed.
CART_MODEL = r"Architecture\Whiterun\WRBuildings\WRMarketStand03.nif"
STALL_MODEL = r"Architecture\Whiterun\WRBuildings\WRMarketStand01.nif"


def zstring(text):
    return text.encode("cp1252") + b"\0"


def lenstring(text):
    data = text.encode("cp1252")
    return struct.pack("<H", len(data)) + data


def subrecord(sig, data):
    assert len(sig) == 4 and len(data) < 0x10000
    return sig.encode("ascii") + struct.pack("<H", len(data)) + data


def record(sig, form_id, payload, flags=0):
    header = sig.encode("ascii") + struct.pack("<IIIHHHH", len(payload), flags, form_id, 0, 0, FORM_VERSION, 0)
    return header + payload


def group(label, records):
    body = b"".join(records)
    header = b"GRUP" + struct.pack("<I", 24 + len(body)) + label.encode("ascii") + struct.pack("<iHHI", 0, 0, 0, 0)
    return header + body


def typed_group(label_bytes, group_type, records):
    body = b"".join(records)
    return b"GRUP" + struct.pack("<I", 24 + len(body)) + label_bytes + struct.pack("<iHHI", group_type, 0, 0, 0) + body


def script_entry(name):
    # ScriptName, Flags (0 = local), property count (0)
    return lenstring(name) + struct.pack("<BH", 0, 0)


def quest_vmad():
    out = struct.pack("<hh", 5, 2)                      # version 5, object format 2
    out += struct.pack("<H", 1) + script_entry(PLUGIN_NAME + "_MCM")
    # Script fragments: extra bind data version, fragment count, file name (empty)
    out += struct.pack("<bH", 2, 0) + lenstring("")
    # Alias scripts
    out += struct.pack("<H", 1)
    out += struct.pack("<HhI", 0, 0, QUEST_ID)           # object v2: unused, alias 0, owning quest
    out += struct.pack("<hh", 5, 2)
    out += struct.pack("<H", 1) + script_entry("SKI_PlayerLoadGameAlias")
    return out


def quest():
    flags = 0x0001 | 0x0100                              # Start Game Enabled, Run Once
    dnam = struct.pack("<HBB4sI", flags, 0, 0, b"\0" * 4, 0)
    payload = b"".join([
        subrecord("EDID", zstring(PLUGIN_NAME + "_MCMQuest")),
        subrecord("VMAD", quest_vmad()),
        subrecord("DNAM", dnam),
        subrecord("NEXT", b""),
        subrecord("ANAM", struct.pack("<I", 1)),         # next alias ID
        subrecord("ALST", struct.pack("<I", 0)),
        subrecord("ALID", zstring("PlayerAlias")),
        subrecord("FNAM", struct.pack("<I", 0)),
        subrecord("ALFR", struct.pack("<I", PLAYER_REF)),
        subrecord("ALED", b""),
    ])
    return record("QUST", QUEST_ID, payload)


def stall_base(remote=False, cart=False):
    form_id = REMOTE_STALL_BASE_ID if remote else STALL_BASE_ID
    editor_id = "_PartyMarketStall" if remote else "_MarketStall"
    if cart:
        form_id = (SELF_INDEX << 24) | (0x806 if remote else 0x805)
        editor_id += "Cart"
    half_width = 64 if cart else 128
    return record("ACTI", form_id, b"".join([
        subrecord("EDID", zstring(PLUGIN_NAME + editor_id)),
        subrecord("OBND", struct.pack("<6h", -half_width, -128, 0, half_width, 128, 256)),
        subrecord("FULL", zstring("Party Market Stall" if remote else "Market Stall")),
        subrecord("MODL", zstring(CART_MODEL if cart else STALL_MODEL)),
    ]))


def hall(remote):
    return record("ACTI", (SELF_INDEX << 24) | (0x808 if remote else 0x807), b"".join([
        subrecord("EDID", zstring("TE_PartyHall" if remote else "TE_MerchantHall")),
        subrecord("OBND", struct.pack("<6h", -183, -182, -34, 183, 182, 306)),
        subrecord("FULL", zstring("Party Shop" if remote else "Merchant Shop")),
        subrecord("MODL", zstring(r"TradeEmpire\Hall.nif")),
    ]))


def fixture(stand, plain=False, table=False):
    # Separate activators. These contain no inventory and are safe to remove.
    name, local, bounds = ("MarketDesk", 0x826, (-35, -18, 0, 35, 18, 82)) if stand else (
        "CountingBox", 0x827, (-14, -11, 0, 14, 10, 17))
    if table:
        local = 0x82A
    elif plain:
        local += 2
    return record("ACTI", (SELF_INDEX << 24) | local, b"".join([
        subrecord("EDID", zstring(("TE_Table" if table else "TE_Plain" if plain else "TE_") + name)),
        subrecord("OBND", struct.pack("<6h", *bounds)),
        subrecord("FULL", zstring("Merchant's Stand" if stand else "Merchant's Till")),
        subrecord("MODL", zstring("TradeEmpire\\" + name + ".nif")),
        subrecord("RNAM", zstring("Tend" if stand else "Manage")),
    ]))


def chest_base():
    return record("CONT", CHEST_BASE_ID, b"".join([
        subrecord("EDID", zstring(PLUGIN_NAME + "_StockChest")),
        subrecord("OBND", struct.pack("<6h", -40, -25, 0, 40, 25, 50)),
        subrecord("FULL", zstring("Shop Stock")),
        subrecord("COCT", struct.pack("<I", 0)),
        subrecord("DATA", struct.pack("<Bf", 0, 0.0)),   # never respawns, weight 0
    ]))


def chest_ref(index, local_id=None, editor_id=None):
    form_id = (SELF_INDEX << 24) | (local_id if local_id is not None else FIRST_CHEST_REF + index)
    return record("REFR", form_id, b"".join([
        subrecord("EDID", zstring(editor_id or f"{PLUGIN_NAME}_StockChest{index + 1:02d}")),
        subrecord("NAME", struct.pack("<I", CHEST_BASE_ID)),
        subrecord("DATA", struct.pack("<6f", 100.0 * index, 0, 0, 0, 0, 0)),
    ]), flags=0x400)                                     # persistent, so it always exists


def storage_cell_tree():
    cell = record("CELL", STORAGE_CELL_ID, b"".join([
        subrecord("EDID", zstring(PLUGIN_NAME + "_StorageCell")),
        subrecord("FULL", zstring("Shop Storage")),
        subrecord("DATA", struct.pack("<H", 0x0001)),    # interior
    ]))
    refs = [chest_ref(i) for i in range(8)]
    refs.extend(chest_ref(i+1, 0x830+i-8, f"TE_BranchChest{i-7:02d}") for i in range(8, STOCK_SLOTS))
    refs.append(chest_ref(8, MIRROR_CHEST_REF, PLUGIN_NAME + "_BrowseChest"))
    obj = STORAGE_CELL_ID & 0xFFFFFF
    persistent = typed_group(struct.pack("<I", STORAGE_CELL_ID), 8, refs)
    children = typed_group(struct.pack("<I", STORAGE_CELL_ID), 6, [persistent])
    subblock = typed_group(struct.pack("<i", (obj // 10) % 10), 3, [cell, children])
    block = typed_group(struct.pack("<i", obj % 10), 2, [subblock])
    return typed_group(b"CELL", 0, [block])


COMMANDS = ("TE_SetXP", "TE_SetRep", "TE_AdvanceDays", "TE_UnlockTier")


def command_globals():
    return group("GLOB", [
        record("GLOB", (SELF_INDEX << 24) | (0x821 + index),
               subrecord("EDID", zstring(name)) + subrecord("FNAM", b"f") +
               subrecord("FLTV", struct.pack("<f", -1.0)))
        for index, name in enumerate(COMMANDS)
    ])


GUIDE = [
    (10, "Speak to the steward about a trade license (1,000 gold)", True),
    (20, "Obtain a pitch at the market through F10 > Open stall (300 gold)", True),
    (30, "Run the stall for 7 days, sell 2,500 gold and reach 250 XP and Speech 30", True),
    (40, "Speak to the steward about a storefront lease", True),
    (50, "Inspect a market shop and sign the lease inside (2,000 gold)", True),
    (60, "Reach 1,500 XP, 5,000 storefront sales and 40 reputation. Clear debts", True),
    (70, "Speak to the steward about buying your shop", True),
    (80, "Buy the deed at your rented counter (10,000 gold)", True),
    (90, "Install an improvement at your shop", True),
]


RIVAL_GUIDE = [
    (10, "Win 3,000 influence through sales. Check F10 > Trade > Rival houses", True),
    (20, "Visit the rival inside and negotiate before the deadline", True),
]


NETWORK_GUIDE = [
    (10, "Register a fully owned house under F10 > Businesses > Empire and sign inside", True),
    (20, "Sell 1,000 gold of goods through your branches", True),
    (30, "Install an improvement at a branch", True),
    (40, "Open a branch in a second city", True),
    (50, "Reach 10,000 gold in combined branch sales", True),
    (60, "Establish a branch in all five major cities", True),
]


def merchant_quest(rival=False, network=False):
    script = script_entry("TradeEmpire_Guide")
    if network:
        script = script[:-2] + struct.pack("<H", 1) + lenstring("Network") + struct.pack("<BBB", 5, 1, 1)
    elif rival:
        # One local boolean property on a separate, repeatable quest instance.
        script = script[:-2] + struct.pack("<H", 1) + lenstring("Rival") + struct.pack("<BBB", 5, 1, 1)
    vmad = struct.pack("<hhh", 5, 2, 1) + script
    vmad += struct.pack("<bH", 2, 0) + lenstring("") + struct.pack("<H", 0)
    payload = subrecord("EDID", zstring("TE_FiveCities" if network else "TE_RivalHouses" if rival else "TE_MerchantCharter"))
    payload += subrecord("VMAD", vmad)
    payload += subrecord("FULL", zstring("By Road and River" if network else "A Rival's Price" if rival else "A Merchant's Charter"))
    # Side quest started explicitly from the DLL, including on upgraded saves.
    payload += subrecord("DNAM", struct.pack("<HBB4sI", 0x100, 30, 0, bytes(4), 8))
    payload += subrecord("NEXT", b"")
    for step, text, marker in (NETWORK_GUIDE if network else RIVAL_GUIDE if rival else GUIDE):
        payload += subrecord("QOBJ", struct.pack("<H", step))
        payload += subrecord("FNAM", bytes(4))
        payload += subrecord("NNAM", zstring(text))
        if marker:
            payload += subrecord("QSTA", struct.pack("<iB3x", 0, 0))
    payload += subrecord("ANAM", struct.pack("<I", 1))
    payload += subrecord("ALST", bytes(4))
    payload += subrecord("ALID", zstring("GuideTarget"))
    payload += subrecord("FNAM", struct.pack("<I", 0x202))  # optional, allow reserved
    payload += subrecord("ALED", b"")
    return record("QUST", (SELF_INDEX << 24) | (0x82C if network else 0x82B if rival else 0x825), payload)


def header(num_records):
    next_id = 0x83A
    payload = subrecord("HEDR", struct.pack("<fII", 1.71, num_records, next_id))
    payload += subrecord("CNAM", zstring("Eoinknd16"))
    payload += subrecord("SNAM", zstring("Player shops and a living economy"))
    for master in MASTERS:
        payload += subrecord("MAST", zstring(master)) + subrecord("DATA", b"\0" * 8)
    payload += subrecord("INTV", struct.pack("<I", 1))
    return record("TES4", 0, payload, flags=0x200)      # 0x200 = light (ESL)


def build():
    # Top-level groups in the game's usual order: ACTI, CONT, QUST, CELL.
    activators = group("ACTI", [stall_base(remote, cart) for cart in (False, True) for remote in (False, True)] + [hall(False), hall(True), fixture(True), fixture(False), fixture(True, True), fixture(False, True), fixture(True, table=True)])
    containers = group("CONT", [chest_base()])
    quests = group("QUST", [quest(), merchant_quest(), merchant_quest(True), merchant_quest(network=True)])
    cells = storage_cell_tree()
    # Records (ACTI, CONT, QUST, CELL, stock chests, browse chest) + groups (4 top-level + block, sub-block,
    # cell children, persistent children).
    num_records = 16 + STOCK_SLOTS + 1 + 4 + 4
    return header(num_records + len(COMMANDS) + 2) + command_globals() + activators + containers + quests + cells


if __name__ == "__main__":
    os.makedirs(os.path.dirname(os.path.abspath(sys.argv[1])), exist_ok=True)
    with open(sys.argv[1], "wb") as f:
        f.write(build())
    from shop_textures import generate
    generate(os.path.join(os.path.dirname(sys.argv[1]), "Textures", "TradeEmpire"))
