# Trade Empire

An SKSE plugin that lets you run your own business in Skyrim, from a market stall up to a trading house. NPC customers buy your stock over game time, and you collect the gold.

> **Status: 0.11.0 By Road and River beta, experimental.** Built for a private group and not yet tested in-game. Back up your saves.

## Quick start for the Market Sites beta

Install the entire inner TradeEmpire.zip on each PC, including the updated ESP. Back up the .ess and matching .skse before testing. This version reads older saves and writes schema 13. Restore both backups to roll back. Use matching builds in co-op.

## By Road and River in 0.11.0

A buyout now lets you open a working counter inside that business. Each branch has its own persistent stock room, sales ledger, price and party discount, till, debts, guild contracts, improvements and optional furniture. Up to ten branches can operate alongside a stall, a rented storefront and your main deed. A branch is permanent and stays at its registered location. Your main deed remains the caravan headquarters.

**First branch.** For an existing buyout, stand outside its entrance. Open **F10 > Trade > Rival houses > My holdings**, select the house and choose **Open branch**. Enter and end a conversation with the keeper, or choose **Sign papers** in F10. A new outright purchase inside can go straight to signing. One unsigned branch can be tracked at a time. **File later** clears the pending marker and keeps your ownership.

**Existing rooms.** A lease in that exact room converts in place when you sign. Its inventory, till, debts, sales history, contract and furniture remain. Rent stops and the lease slot becomes available. A room with your main deed already has a counter. Relocate the main deed before registering a separate branch there. A pitch outside can coexist with the indoor shop. A changed load order may require **Find door** from outside the same building.

**Run the business.** Inside the shop, use the F10 shortcut for stock, prices and collection. Open **Premises** for staff, improvements, furniture and supplies. Party members can use **Party shops** inside the same room. The original keeper, vanilla goods, property permissions, locks and quests remain in place. Sales through your branch and weekly house profits have separate accounts.

**Empire.** Open **F10 > Businesses > Empire** to review progress, order supplies and collect clerk remittances. **By Road and River** tracks your first registration, 1,000 in combined branch sales, a branch improvement, expansion to a second city, 10,000 in sales and branches across all five cities. Branches gain 10 demand points at two cities or 20 at five. The journal suggests a counter while selling and points to the entrance for a pending expansion. Choose which city to expand into yourself.

**Supply orders.** Choose a receiving branch, then a source stall, lease or main shop and one category. Every 24 game hours the sender tries to transfer up to ten items of one type from its actual inventory. Keep at least five of the item at the sender and no more than twenty in the receiving category. A local delivery costs 5 gold and an intercity delivery 20 from the sender’s till. Leave money in that till. Enchanted, specially marked or restricted stacks stay put. Editing stock postpones delivery. Missing stock, full shelves or insufficient funds incur no fee. Check the last result in **Supply orders**. Closing a source requires choosing another one. Transfers earn no XP, sales or challenge credit.

**Clerks.** Hire one at a branch through **Premises > Improvements**. **Remit gold** draws surplus takings from debt-free staffed branches, leaving 150 in each till for wages. Taxes and theft still apply. Collect weekly ownership profits separately through **Rival houses > Collect all**.

**Receivership.** Every gold sold locally in an independent rival's specialty adds one pressure point, even outside a challenge. Pressure falls by 100 each midnight. At 3,000 the rival spends seven days in receivership, reducing local competition and taking another ten percentage points off the initial acquisition price. Reach 6,000 influence during that window for a combined 30% discount. The 3,000 influence negotiation requirement still applies. The effect is simulated in this save. The vanilla shop stays accessible.

## Rival Houses

**F10 > Trade > Rival houses > Find rivals** lists ten businesses across Whiterun, Windhelm, Riften, Solitude and Markarth. Your first challenge requires 250 merchant XP, a counter anywhere and a license in the target city. Challenges are free. Only one can run at a time.

1. Stand outside the chosen business, for example Belethor’s in Whiterun, and choose **Challenge**. Track **A Rival’s Price** in the journal. The game checks the entrance and linked interior before the clock starts.
2. Within 14 game days, earn 3,000 influence **and sign**. Every gold of NPC or confirmed party sales at your counters earns one point. Add another for selling locally and another for matching the firm's specialty. For instance, 1,000 gold of miscellaneous goods in Whiterun earns 3,000 against Belethor. Grants, shipments and dividends earn none. The marker suggests a counter, but sales elsewhere count too.
3. At 3,000 influence, the marker switches to the entrance. Talk to the keeper inside and close dialogue. For replacement keepers or translated names open **Trade > Rival houses > Active rival** inside. If a changed load order broke the marker, use **Find door** outside. Further sales earn up to 20% off the opening price at 6,000. Withdrawing or missing the deadline loses this challenge’s points. You can try again.
4. Sign for a partnership at 30% of list price to earn a quarter of weekly profits, or buy outright at 1,500 XP. A partner can purchase the rest later for 70% of list price at 1,500 XP through **My holdings**. The first deal's discount applies only to that payment. Agreements are permanent.
5. The first payment is due 168 game hours after signing. Town prosperity and events can raise profits. **Collect all** sends balances to your purse. Each branch holds up to 50,000 gold. Excess earnings are lost if the vault fills. Check **Ledger** for entries.

Owners can change policy once per payout cycle. **Steady** pays normal profits. **Local network** pays half and adds 20 points to demand at your own counters in that city, up from 5 for other policies. **Speculation** risks a 25% chance of zero payout for 1.7 times profits adjusted for regional rates. Upgrading a partnership keeps its payout date and balance.

Ownership covers the business income and management within Trade Empire. The existing keeper still runs the vanilla shop. Building access, vanilla stock, NPCs, quest records and your separate counter leases are unchanged unless you convert a lease. Challenges and ownership are local to each save. Two co-op players can acquire the same business independently. Install the same build on both machines.

## F10 and furniture

The first shortcut opens the business you are tending. **Businesses** lists your counters, available permits and lease papers. **Merchant quest** guides progression. **Trade** contains market reports, guild contracts, investments and caravans. **Party shops** lists nearby friends’ shops.

At your counter, use **Stock**, **Collect gold**, **Prices** or **Sales ledger** for daily work. **Premises** handles furniture, moving a stall, deeds, improvements and ending a business. Prices are grouped by range. The ledger shows four entries at a time, newest first.

**Invisible stand on an existing save**. Stand outside the registered entrance. Open **F10 > My stall > Premises > Furniture > Change style**. Try **Market table** or **Barrel**. Both use a model from the installed game. The indoor alternative is **Strongbox**. Only compatible options appear. A table must fit the placement area at a usable size. No new permit or location survey is needed to change style. The mod creates its own activator and leaves the original object and inventory alone.

The Furniture screen checks whether the reference has loaded 3D and active geometry. This cannot tell whether the graphics driver drew the model. Opening that screen writes a Furniture line in the SKSE plugin log. **Rebuild here** replaces the piece in its current style. **Move** keeps that style at a new position. **Pack furniture** removes the obstruction while keeping the business open.

## Market furnishings

Install the updated ESP, DLL, meshes and textures together. Your existing 0.9.1 pitch or lease qualifies without another permit. Furniture is optional and free.

- **Shared pitch**. Stand outside the registered door. Under **F10 > My stall > Premises > Furniture**, choose a style, then one of up to six fixed positions. Left and right face out from the door. Move away from the intended spot if you are standing on it. Merchant stand is the custom version with a daybook and cashbox.
- **Rented or owned space**. Go inside, stand directly in front of an empty, level counter and face it squarely. Choose **F10 > My storefront** or **My shop**, then **Premises > Furniture**. Choose a style and depth. Activate the cashbox to open the shop menu.
- **Rearrange**. Use **Premises > Furniture** again to move the piece or choose **Pack furniture**. The second option keeps your business, stock and money intact. Moving the business itself packs the piece too. Existing carts and timber halls keep their built-in controls.
- **Placement limits**. The survey checks support and clearance at the moment of placement. It cannot verify NPC routes or every loose object. Pack the piece if it obstructs someone. F10 still works if no surface qualifies. The SKSE log records blocked approaches, range, overlap and support failures.
- **Co-op**. Furniture is local to the owner. Visitors use **Party shops** at the registered venue. The game saves the owner’s activator separately from the hidden stock chest. The host’s furniture and doors remain untouched.

For a test save, verify activation, save and reload, re-site, pack and set out again. Check the stock and till after each step. Try moving the business and ending a lease. Ensure the old furniture disappears and the host still trades. Repeat with a friend browsing.

## Merchants’ Guild

Open **F10 > Trade > Guild contracts** for the counter directory. Choose any counter, including a starter stall, to take a sales contract. The directory identifies active jobs. Each counter can work independently. Choose one of three goals for the next 72 business hours.

| Goal | Starter stall | Storefront | Owned shop |
| --- | --- | --- | --- |
| Specific goods | 4 units for 120g | 8 for 240g | 12 for 360g |
| Any goods | 12 units for 90g | 24 for 180g | 36 for 270g |
| Sales revenue | 300g for 160g | 1,500g for 320g | 5,000g for 480g |

Stock your shop as usual. NPC sales and confirmed party purchases count from acceptance until the deadline. The owner sees progress in the shop menu, and a nearby friend sees the goal before browsing. Caravan deliveries and dividends are separate. A win pays the till automatically and gives 1 XP per 10 bonus gold, +2 reputation and +4 local prosperity. Bonuses are untaxed and do not inflate sales milestones. After a win, wait 24 business hours for another job. Expired contracts can be replaced immediately. Closing a counter cancels its job.

**F10 > Trade > Market report** shows current and upcoming events. Every 72 business hours, each hold rotates to a new pair of categories. Those goods attract 75% extra NPC demand and up to 15% extra on new caravan import quotes within the regional price cap. Customer limits still apply. A specialist receives a compatible goal even when the event goods cannot be sold there. Prosperity adds up to 25% demand across categories and loses one point at midnight. Events are simulated through Trade Empire. Each save uses its business clock and local prosperity.

**F10 > Trade > Investments** opens at Trader rank (250 XP). A 2,000 gold stake requires a license in that city. Choose Whiterun grain, Windhelm hides, Riften fish, Solitude cloth or Markarth metal. One stake per industry earns 0–240 gold every seven business days based on market rates, events and prosperity. Return here to collect accumulated dividends or sell for 1,800 gold plus outstanding dividends. The Guild ledger shows recent transactions. Holdings belong to the local player.

### Beta smoke test

Back up both save files. Load a 0.7 business, accept a volume job and sell part of the target. Save, reload and verify progress. Have a party member buy the final items and check for one payout. Try **set TE_AdvanceDays to 3** on a test save to cross an event change, and seven days for investment income. Check the existing stall, shop upgrades and caravan after reloading.

## Starter cart and trading house

For a first business, choose **F10 > Merchant quest** and visit the named steward. Finish the conversation to receive a charter offer. Menu licenses also support **Visit steward**. Outside a listed market entrance, choose **Open stall** to buy a share of the frontage. Stand near the door and select **My stall** to handle goods. Shared pitches use existing market space without adding a cart. A separate cart is offered only on clear ground.

For the Whiterun beta test, with a license and lease eligibility, stand outside Belethor’s or the Bannered Mare. Open **F10 > Businesses > Rent storefront**, choose a specialty, **View offers** and **Inspect premises**. No gold is taken yet. Enter normally, speak to Belethor or Hulda and close dialogue. Use **Review lease** inside if a different keeper is on duty. Sign once for 2,000 gold or withdraw. You can save the offer and return later. Opening **Review lease** elsewhere lets you withdraw and choose again.

Manage stock and collect proceeds through **My storefront** inside the chosen premises. Friends use **Party shops** there. On purchase the deed gives permanent trading rights to your own shop within the building. Vanilla stock, ownership, locks, hours and NPC schedules remain intact. Respect the host’s opening hours. The leased space shares the host’s room. Existing timber halls on older saves remain usable.

**Upgrading an existing business**. Go to the original city's market. Choose **F10 > Businesses > Counters**, select the business and choose **Choose site** (under **Premises** when tending a stall). This works even if the old counter is buried. The move is free and keeps the shop ID, inventory, till, lease dates, active contract and upgrades. Stand outside before moving a building. Both players need the full new package with the mesh and textures.

| Market | Landmarks |
| --- | --- |
| Whiterun | Belethor’s General Goods, The Bannered Mare |
| Riften | The Pawned Prawn, The Bee and Barb |
| Solitude | Bits and Pieces, Radiant Raiment |
| Windhelm | The White Phial, Sadri’s Used Wares |
| Markarth | Arnleif and Sons, Silver-Blood Inn |

Market offers use the actual linked interior of the nearby doors. Monitoring the proposal through the merchant quest gives a door marker once detected. Buildings with changed names or disconnected entrances may be unavailable. Physical carts still use surveyed positions. The log shows venue and cart counts separately with range, overlap and ground exclusions. No new streets or navigation edits are required.

**Regression checks in game**. Test both Whiterun doors when no cart plots pass. Withdraw and verify the gold balance. Try signing in the wrong building, then save and reload in the chosen one. Sign once, stock, leave, re-enter and browse on the other client. Transfer and close a test lease, confirming the original door still works and that stock is returned. Repeat in each supported city. Simulated buyers do not physically visit the premises.

At 5,000 XP, own a debt-free shop with at least one improvement and open **F10 > Trade > Caravans**. Choose from eight destinations, ranked by expected margin. The best wholesale cargo for each route depends on current prices. The contract locks the payout at dispatch. The player funds the cargo and freight separately from shop inventory. An optional 150 gold escort prevents a 10% chance of losing half the cargo.

One simulated shipment can travel at a time. Delivery takes 48 business hours to a market city or 72 to a smaller capital. Check F10 for time remaining and lifetime margins. The full payment goes into the owned shop till. Only positive margin counts for tax and XP. Purchases reduce local supply and deliveries increase destination supply when regional prices are active. Routes run on the business clock and include time spent waiting. Wagons are simulated.

## A Merchant's Charter

Choose **F10 > Merchant quest** and select a market. The journal follows your current business, so existing merchants skip completed steps. Enable tracking in the journal to see markers. End the steward conversation for the license offer or papers. Choose a frontage or cart first, then inspect a market shop when eligible. The other objectives point to the steward or your counter. Check the F10 quest page for live requirements. If the steward is missing or displaced by the civil war, enable menu licenses in the MCM to skip steward visits. Direct F10 trading stays available without the quest.

At rank 3 (1,500 XP), earn 5,000 gold through your rented storefront, reach 40 reputation there and settle outstanding debts. Stand at it and choose **Premises > Buy shop**. The permanent 10,000 gold deed keeps the same building, stock, till, sales, reputation, prices and tax cycle. It removes rent and specialty restrictions. Deeds cannot be resold. Keep the stall and rent a second counter if you still meet the lease requirements.

**Premises > Improvements** shows last week's sales less charges, before stock costs or theft. Start with 80 distinct goods, 2,000 gold per item and up to 30 customers daily. Buy a warehouse for 120 types, a vault to prevent theft, a showroom for a 5,000 limit and 25% higher draw, or a clerk for 40 customers and double unattended draw. Clerk wages of 150 gold begin at the next bill and continue even while debt pauses the bonus. The first improvement completes the charter.

## Developer testing

Open the Skyrim console, type a command, close the console and resume gameplay. Wait for the notification or check F10. Each setting is consumed once. These change the local business on the current save and can affect party listings and prices.

| Console command | Result |
|---|---|
| `set TE_SetXP to 250` | Sets total merchant XP and clears partial XP. Range 0 to 1,000,000. Does not fabricate stall revenue. |
| `set TE_SetRep to 80` | Sets reputation on every locally owned shop. Range 0 to 100. |
| `set TE_AdvanceDays to 7` | Adds 1 to 30 days to this save's business clock. Runs sales, fees, tax, robbery rolls and market decay. Does not change Skyrim time. Test on a separate save. |
| `set TE_UnlockTier to 2` | Bypasses rank, sales, speech and stall age for renting. Set to 1 to restore normal checks. No change to XP, licenses, gold or other players. |
| `set TE_UnlockTier to 3` | Bypass lease and deed milestones. Still requires gold, a license, a rented counter and no debt. Reset with 1. |

## Renting a storefront

Choose **F10 > Businesses > Rent storefront** to see progress. Reach 250 XP, sell 2,500 gold through your current stall, keep it seven days and reach Speech 30. Go to one of the five licensed markets. Choose a specialty and inspect the premises before signing inside for 2,000 gold. The city trade license is still required. Rent of 100 gold plus tax is collected every seven business days from opening. F10 > My storefront and F10 > My stall manage separate counters, tills and stock. Ending the lease returns stock and settles debts without refunding the fee.

The storefront occupies a walk-in shop. Eight specialties use broad item categories. The counter accepts 40 distinct base item types worth up to 500 gold each, including enchanted items within that limit. Check returned stock when closing the chest. Customers are capped at 15 per day and sales continue at full rate while away.

For a co-op test, rent one counter beside an existing business with enough room between them. Stock both. Verify the other player sees Browse only, buy the last item, check the correct till and reconnect. End the lease and confirm only the rented counter disappears. Repeat with the other player as owner.

## What's in this version

- **Trade licenses.** Before trading in a hold, buy its trade license from the steward (Proventus Avenicci in Dragonsreach, Jorleif in the Palace of the Kings, Anuriel in Mistveil Keep, Falk Firebeard in the Blue Palace, Raerek in Understone Keep). It costs 1,000 gold, once per hold. Press F10 in the city to be told who to see; when you finish talking to the steward, you're offered the license. If the steward is dead, an MCM option lets you buy it from the menu instead.
- **Market stalls.** With the license, use F10 > Open stall outdoors in Whiterun, Riften, Windhelm, Solitude or Markarth to choose an available market plot. The permit costs 300 gold, plus 25 gold a week.
- **Stocking.** Activate your stall and choose Stock to open its stock chest. A stall sells anything worth up to 50 gold that isn't enchanted. Anything else goes back to your inventory, along with gold, keys and quest items.
- **NPC sales.** Every game hour from 06:00 to 22:00, townsfolk buy from your stall. Gold goes into the till. Sleeping, waiting and fast travel catch up the hours you skipped.
- **Competition.** Each city has a set number of customers for each kind of goods, shared between your stall and the town's merchants. Lower prices and better reputation win you a bigger share. Each city has its own specialties: weapons sell well in Whiterun, food in Markarth, and so on.
- **Tending.** While you stand at your stall, it sells 3 times faster and shows each sale. Left alone, it sells at half the rate. Coming back shows what it sold while you were away.
- **Regional prices.** Each of the nine holds has different rates for item categories. In Whiterun weapons and armour start at 120% of base value, food at 80%; Winterhold magic items start at 135%. Your shop markup (80% to 200%) applies to the local rate, then party discounts apply to that quote. The absolute base-value pricing can be restored in the MCM.
- **Supply and demand (first pass).** Each completed player-shop sale adds to the hold and category's supply. Forty items move supply by 30%; the price effect is capped at 40% of the hold's normal rate and fades by 10% of the remaining adjustment each game day. Cheap goods still sell for at least one gold.
- **Market report.** Press F10, choose Trade > Market report, and pick a hold. See rates by category and any surplus. Available without a trade license or shop. This is free for now; innkeeper notes are planned later.
- **Reputation.** It starts at 30 and rises by 1 for every 500 gold sold. It drops if prices are over 150% or the stall sits empty for 3 days.
- **Weekly bill.** Every 7 days the stall pays its permit fee and tax from the till: 10% on the first 2,000 gold of sales, 15% on the next 3,000, and 20% above that. If the till can't cover it, the shop owes the rest.
- **Till robberies.** A till holding over 1,000 gold has a 2% chance a day of losing a quarter of it. Collect your gold often, or turn robberies off in the MCM.
- **Merchant rank.** You earn 1 XP for every 10 gold sold. The ranks are Peddler, Trader (250 XP), Merchant (1,500) and Master merchant (5,000). Trader opens the storefront path. Merchant opens shop ownership. Master merchant unlocks the caravan desk.
- **Sales ledger.** The latest sales, bills and robberies for each shop.
- **Buying from party members (Skyrim Together).** Every player's stall appears in everyone else's world. Activate one and choose Browse: pick an item and quantity at the owner’s quoted price. Gold is reserved, and the owner confirms the sale before you receive the goods. Requests while the owner is offline wait until they reconnect.
- **Party discount.** Under Prices, set how much less party members pay (0%, 10%, 25% or 50%). NPC customers always pay full price.
- **Settings menu.** Esc > Mod Configuration > Trade Empire: menu key, messages, income slider (50% to 200%), regional pricing, and robbery and audit toggles.

Co-op needs [STR Plugin Messaging API](https://github.com/Caelvanost/STRPluginMessagingAPI) on both clients and its matching server relay. Everyone must use the same Trade Empire version. Use distinct STR usernames on a trusted private server; the protocol currently broadcasts server-wide. See the [multiplayer playtest checklist](docs/PLAYTEST-COOP.md). Without it, or in single-player, everything else works and the co-op parts stay off.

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

- The stall uses Skyrim’s existing Whiterun market stand model. Owned stalls and party mirrors use distinct activator records, even though they look the same. Its stock is kept in a real chest in a hidden cell, so the game saves your stock and the normal container menu works.
- The economy runs on the game clock. Each game hour, each shop's share of the city's customers is rolled for every kind of goods it has in stock. Rolls use a seed saved with your game, so the same save gives the same results.
- Shops, the till, reputation, rank, regional supply and the ledger are saved in the SKSE co-save. Version 1–3 co-saves load with normal regional supply. Schema v5 preserves existing shops and v4 supply while adding authenticated listings, transaction receipts and closure records. Do not downgrade a save written by the newer DLL.
- In Skyrim Together, each owner sends their shops to the party: where they stand, and a list of their stock. Receivers create their own read-only mirror using the authenticated sender and a persistent shop ID, never a remote runtime FormID. Browsing uses a quoted item menu instead of a mirrored inventory chest. The owner alone removes real stock and credits the till; the buyer receives the accepted quantity only after a confirmation. Saved pending requests and receipts support idempotent retry. Heartbeats replay listings, closures and market snapshots.

## Known limitations

- Not tested in-game yet. Check the log (below) if something doesn't work.
- Only the five named city markets have approved plot candidates.
- Existing saves may contain untracked legacy stall duplicates. The migration only removes known safe mirrors; use F10 > Party shops if activation fails.
- The town's own merchants are a fixed competitor for now. Their own business simulation, with gold that rises and falls, is still planned.
- Connected clients exchange their regional supply contributions and calculate a combined rate. This converges through snapshots, not a persistent server ledger. Differences in game clocks and offline clients can lead to different rates. Vanilla merchant transactions and buying-driven shortages are not implemented yet.
- Purchases from stale listings are rejected/refunded. An offline owner must return before reserved gold can settle; independent save rollback is not supported. V1 and v2 cannot trade with each other. The full in-game multiplayer test is pending.
- Regional prices only affect Trade Empire shops in this version. Vanilla barter, physical market reports and NPC merchant gold/restocking are future phases.

## Logs

Everything the mod does is written to `Documents/My Games/Skyrim Special Edition/SKSE/TradeEmpire.log`. Please include it with any bug report.

## Building

The hall mesh is checked into package/Meshes. To regenerate it, compile tools/shop_mesh.cpp as C++17 against nifly 108d7d6168aae5dbbc4bd7169b70fbdc8fa5f515 and pass the output NIF path. The ESP generator builds the matching DDS textures.

GitHub Actions builds pushes to main and pull requests (see `.github/workflows/build.yml`). To build locally on Windows you need Visual Studio 2022 (C++ workload), CMake 3.25+, Ninja and vcpkg (`VCPKG_ROOT` set):

```powershell
git clone --recursive https://github.com/Eoinknd16/SkyrimTradeEmpire
cd SkyrimTradeEmpire
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static-md
cmake --build build
python tools/make_esp.py dist/Data/TradeEmpire.esp
```

### Market model tests

The pure C++ market model can be built and tested independently of Windows, SKSE or CommonLib. Normal GitHub Actions builds also run the checks.

```sh
cmake -S . -B build-market -DTRADE_EMPIRE_TESTS_ONLY=ON
cmake --build build-market
ctest --test-dir build-market --output-on-failure
```

See [regional market tests](docs/PLAYTEST-0.4.md) and [the multiplayer playtest checklist](docs/PLAYTEST-COOP.md) before upgrading an important save.
