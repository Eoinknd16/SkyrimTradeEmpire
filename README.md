# Trade Empire

An SKSE plugin that lets you run your own business in Skyrim, from a market stall up to a trading house. NPC customers buy your stock over game time, and you collect the gold.

> **Status: phase 1, experimental.** Built for a private group and not yet tested in-game. Back up your saves.

## What's in this version

- **Market stalls.** Outdoors in Whiterun, Riften, Windhelm, Solitude or Markarth, press F10 to set up a stall in front of you. The permit costs 300 gold, plus 25 gold a week.
- **Stocking.** Activate your stall and choose Stock to open its stock chest. A stall sells anything worth up to 50 gold that isn't enchanted. Anything else goes back to your inventory, along with gold, keys and quest items.
- **NPC sales.** Every game hour from 06:00 to 22:00, townsfolk buy from your stall. Gold goes into the till. Sleeping, waiting and fast travel catch up the hours you skipped.
- **Competition.** Each city has a set number of customers for each kind of goods, shared between your stall and the town's merchants. Lower prices and better reputation win you a bigger share. Each city has its own specialties: weapons sell well in Whiterun, food in Markarth, and so on.
- **Tending.** While you stand at your stall, it sells 3 times faster and shows each sale. Left alone, it sells at half the rate. Coming back shows what it sold while you were away.
- **Prices.** Set prices from 80% to 200% of what items are worth. Above 150%, reputation slowly drops.
- **Reputation.** It starts at 30 and rises by 1 for every 500 gold sold. It drops if prices are over 150% or the stall sits empty for 3 days.
- **Weekly bill.** Every 7 days the stall pays its permit fee and tax from the till: 10% on the first 2,000 gold of sales, 15% on the next 3,000, and 20% above that. If the till can't cover it, the shop owes the rest.
- **Till robberies.** A till holding over 1,000 gold has a 2% chance a day of losing a quarter of it. Collect your gold often, or turn robberies off in the MCM.
- **Merchant rank.** You earn 1 XP for every 10 gold sold. The ranks are Peddler, Trader (250 XP), Merchant (1,500) and Master merchant (5,000). Higher tiers unlock in later phases.
- **Sales ledger.** The latest sales, bills and robberies for each shop.
- **Settings menu.** Esc > Mod Configuration > Trade Empire: menu key, messages, income slider (50% to 200%), and robbery and audit toggles.

Single-player for now: in Skyrim Together, each player's stall is their own, and other players can't see it or buy from it yet. That comes in phase 2.

## Requirements

| | Version |
|---|---|
| Skyrim Special Edition (Steam) | 1.7.104 (1.6.1170 should also work) |
| SKSE64 | 2.3.x for 1.7.104 |
| Address Library for SKSE Plugins | the 1.7.104 version |
| SkyUI + MCM Helper | for the settings menu |

## Install

1. Download `TradeEmpire.zip` from the Releases page, or the latest build artifact under Actions.
2. Install it with your mod manager (MO2 / Vortex), or copy its `Data` folder into your Skyrim folder.
3. Enable `TradeEmpire.esp`. It's ESL-flagged, so it doesn't use a load-order slot.

## How it works

- The stall in the world is a counter placed where you set it up. Its stock is kept in a real chest in a hidden cell, so the game saves your stock and the normal container menu works.
- The economy runs on the game clock. Each game hour, each shop's share of the city's customers is rolled for every kind of goods it has in stock. Rolls use a seed saved with your game, so the same save gives the same results.
- Shops, the till, reputation, rank and the ledger are saved in the SKSE co-save.

## Known limitations

- Not tested in-game yet. Check the log (below) if something doesn't work.
- Stalls can be set up anywhere outdoors in the five market cities, not only in the market square.
- The stall uses a vanilla shop counter model until it has a proper stall model.
- The town's own merchants are a fixed competitor for now. Their own business simulation, with gold that rises and falls, comes in phase 3.

## Logs

Everything the mod does is written to `Documents/My Games/Skyrim Special Edition/SKSE/TradeEmpire.log`. Please include it with any bug report.

## Building

GitHub Actions builds every push (see `.github/workflows/build.yml`). To build locally on Windows you need Visual Studio 2022 (C++ workload), CMake 3.25+, Ninja and vcpkg (`VCPKG_ROOT` set):

```powershell
git clone --recursive https://github.com/Eoinknd16/SkyrimTradeEmpire
cd SkyrimTradeEmpire
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static-md
cmake --build build
python tools/make_esp.py dist/Data/TradeEmpire.esp
```
