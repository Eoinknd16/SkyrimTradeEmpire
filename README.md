# Trade Empire

An SKSE plugin that lets you run your own business in Skyrim, from a market stall up to a trading house. NPC customers buy your stock over game time, and you collect the gold.

> **Status: phase 2a, experimental.** Built for a private group and not yet tested in-game. Back up your saves.

## What's in this version

- **Trade licenses.** Before trading in a hold, buy its trade license from the steward (Proventus Avenicci in Dragonsreach, Jorleif in the Palace of the Kings, Anuriel in Mistveil Keep, Falk Firebeard in the Blue Palace, Raerek in Understone Keep). It costs 1,000 gold, once per hold. Press F10 in the city to be told who to see; when you finish talking to the steward, you're offered the license. If the steward is dead, an MCM option lets you buy it from the menu instead.
- **Market stalls.** With the license, press F10 outdoors in Whiterun, Riften, Windhelm, Solitude or Markarth to set up a stall in front of you. The permit costs 300 gold, plus 25 gold a week.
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
- **Buying from party members (Skyrim Together).** Every player's stall appears in everyone else's world. Activate one and choose Browse: taking an item out buys it at the owner's price, and the gold goes into their till. Purchases made while the owner is offline are delivered the next time you're both online.
- **Party discount.** Under Prices, set how much less party members pay (0%, 10%, 25% or 50%). NPC customers always pay full price.
- **Settings menu.** Esc > Mod Configuration > Trade Empire: menu key, messages, income slider (50% to 200%), and robbery and audit toggles.

Co-op needs [STR Plugin Messaging API](https://www.nexusmods.com/skyrimspecialedition/mods/188907), the same as TogetherSync. Without it, or in single-player, everything else works and the co-op parts stay off.

## Requirements

| | Version |
|---|---|
| Skyrim Special Edition (Steam) | 1.7.104 (1.6.1170 should also work) |
| SKSE64 | 2.3.x for 1.7.104 |
| Address Library for SKSE Plugins | the 1.7.104 version |
| SkyUI + MCM Helper | for the settings menu |
| STR Plugin Messaging API | optional, for buying from party members in Skyrim Together |

## Install

1. Download `TradeEmpire.zip` from the Releases page, or the latest build artifact under Actions.
2. Install it with your mod manager (MO2 / Vortex), or copy its `Data` folder into your Skyrim folder.
3. Enable `TradeEmpire.esp`. It's ESL-flagged, so it doesn't use a load-order slot.

## How it works

- The stall in the world is a counter placed where you set it up. Its stock is kept in a real chest in a hidden cell, so the game saves your stock and the normal container menu works.
- The economy runs on the game clock. Each game hour, each shop's share of the city's customers is rolled for every kind of goods it has in stock. Rolls use a seed saved with your game, so the same save gives the same results.
- Shops, the till, reputation, rank and the ledger are saved in the SKSE co-save.
- In Skyrim Together, each owner sends their shops to the party: where they stand, and a list of their stock. Everyone else keeps a copy in their save. Browsing fills a hidden chest with that list. A purchase goes to the owner's game, which takes the item out of the real stock, puts the gold in the till and confirms it. Unconfirmed purchases are saved and sent again until they are.

## Known limitations

- Not tested in-game yet. Check the log (below) if something doesn't work.
- Stalls can be set up anywhere outdoors in the five market cities, not only in the market square.
- The stall uses a vanilla shop counter model until it has a proper stall model.
- If two players buy the last of an item at the same moment while its owner is offline, both get one. The owner is paid for both.
- If Skyrim Together also copies the owner's stall into your world, you may see two counters in the same spot. Either one works.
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
