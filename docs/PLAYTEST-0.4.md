# Trade Empire 0.4 development / phase 3a

This is an experimental update. Make a separate backup of both the Skyrim save
and its matching SKSE co-save. Install the same build on all co-op clients.

## Changelog

- Added regional shop rates for all nine holds, using the existing economic categories.
- Added persistent category supply; actual shop sales raise supply, reducing local prices.
- Added daily 10% supply recovery, including skipped game hours.
- Added a market report to the existing merchant/stall menus; no new ESP records.
- Added an MCM switch to restore base-value shop prices (default: regional prices on).
- Party listings publish the owner's calculated rate, including markup and discount.
  Buyers keep the listed quote they browsed even if a newer listing arrives.
- Appended supply data to co-save schema v4; v1–3 records remain readable.
- Added standalone market regression tests to normal builds.

## In-game tests (not yet verified)

1. On a copied save from V0.3, load with the updated DLL and MCM files. Confirm
   existing stall, inventory, till, licenses, rank and ledger are intact. Check
   TradeEmpire.log for errors. New regional supply should start at zero.
2. On a new game with no trade license or stall, press F10 and open Market report.
   View both pages of holds and both pages of goods. Whiterun weapons should
   show 120%, food 80%, Markarth jewellery 80%, Winterhold magic 135%.
3. Stock a Whiterun stall with eligible cheap weapons, set markup to 100%, tend
   it during trading hours and watch sales. Check the ledger/till and report;
   only Whiterun weapons should decline. For a base value of 10 the opening
   rate gives 12 gold; the exact next prices depend on the quantity sold.
4. Save/reload, confirm regional supply is preserved, then wait several game
   days (empty the stock first to isolate decay). The rate should move toward
   its normal regional level. No additional sales should occur if out of stock.
5. Turn Regional shop prices off in MCM. Check the report shows 100% and the
   stall uses base value times markup. Turn it back on and verify listing rates
   return to the market rate.
6. In Skyrim Together with STRPM, open another player's stall, buy an item,
   confirm the quoted cost, item removal and owner's till. Verify the owner
   gets the local supply change once, not again when a purchase message retries.
   While browsing, have the owner adjust prices and publish a new listing;
   the current browse session should retain the initial quote.
7. Save both clients, reload, and confirm the stall state, pending purchases and
   local regional supply are retained. Test existing offline purchase behaviour
   on disposable saves only; the simultaneous last-item race remains unresolved.
8. Check that vanilla merchants retain their original price behaviour, and that
   the existing license and weekly-tax paths still function.

## Not in this update

Shared party-market authority, purchase-driven shortages, vanilla barter hooks,
individual merchant business health and gold, prosperity/world events, physical
market-report notes, wanted boards and partnerships remain future work. The initial
75 basis points per sold unit and the category-wide specialties need playtesting.

No new interior or placement records, Papyrus changes, or network protocol version
changes are required by this update. Do not downgrade upgraded co-saves.
