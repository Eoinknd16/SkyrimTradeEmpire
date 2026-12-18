# Trade Empire 0.4.1 — multiplayer regression checklist

**Experimental build.** Back up each character's matching .ess and .skse save
before upgrading. Every player must install the exact same 0.4.1 package
(including the ESP). Protocol v2 intentionally cannot talk to v1.

## Setup

- Use separate characters and saves, with distinct, unchanged Skyrim Together
  usernames, and the same mod list. Use a private/trusted server. Trade Empire
  uses the server-wide STRPM broadcast; the current scope is not filtered by
  Skyrim Together party.
- Suggested STRPM baseline: [STR 1.8.4 and STRPM 0.10.1](https://github.com/Caelvanost/STRPluginMessagingAPI).
  Install both STRPM client DLLs and the matching server relay under
  `Data/SkyrimTogetherReborn/resources/strpm-chat-relay/` following upstream
  installation instructions. Confirm the server startup log says
  `[STRPM] Chat relay v4 loaded (authenticated identity payload enabled)`.
- Connect both players and wait up to 30 seconds. In F10 > Party shops,
  check protocol v2, STRPM loaded, connected, a confirmed identity and at least
  one active compatible peer. The session market should have two contributors.

## Two-player ownership and sync

| Test | Expected |
|---|---|
| A creates a stall in Whiterun; B has no stall | A sees the vanilla Whiterun market stand and owner controls. B sees a matching party stall and buyer controls, never Stock, Collect till or Pack up. |
| B creates a separate stall | Both can see two different stalls and manage only their own. Avoid overlapping placement. |
| B buys one item from A | B reserves gold; A's real stock decreases and till increases once. B receives exactly one item after confirmation. |
| A changes the price while B browses | A stale purchase is rejected/refunded; a fresh browse shows the new quote. |
| A packs up and creates a new stall | B's old mirror disappears; new stall appears without changing B's own stall. |
| B disconnects before A packs up | On reconnect, B receives the closure again and sees the replacement. |
| A goes offline | B can request a purchase from the last known listing while connected to the server; gold stays reserved and no goods arrive until A is back and confirms (or refuses and refunds). |
| Both save and reload normally | Owner's inventory/till and outstanding requests are preserved; mirrors are recreated rather than reused blindly. |
| A sells weapons in Whiterun | Both reports eventually reflect the same combined regional pressure if their game days/settings are aligned. |
| Multiplayer off | Owned shops, simulation, market, taxes and licenses still work; remote views disappear. |

If direct activation fails, stand near the stall and use F10 > Party shops as a
fallback. If an owned legacy stall is missing, use My business to restore it.

Additional three-client race test: list exactly one eligible item; have B and C
request it simultaneously. Only one may receive the item. The losing buyer gets
their reserved gold back. Repeat with an NPC sale and a purchase at the same time.
Test a normal save, disconnect, reload and retry of a pending purchase; do not
deliberately roll back one player's save after a confirmed trade.

## Known boundaries

- Not yet verified inside Skyrim. Check actual model placement, collision,
  interaction, STR replication, gold and inventory behaviour on both clients.
  The vanilla asset is referenced, not bundled.
- The owner is the only writer of real shop stock, till and NPC sales. A v2
  purchase requires that owner's confirmation. There is no dedicated durable
  server ledger or rollback protection yet. If a buyer/seller discards or
  rewinds their save, the other participant cannot undo the transaction safely.
  If the owner never returns, reserved purchases remain pending.
- Shop identity is a persistent random ID plus relay-supplied username. Relay
  authentication is connection-scoped, not a durable authenticated account;
  avoid duplicate or renamed usernames and use a trusted server.
- V1 pending purchases cannot be safely reconciled automatically (the old
  protocol delivered goods optimistically). The new version logs them but does
  not replay them. Resolve any outstanding old trades with the seller before
  upgrade. Untracked old world clones may still require manual cleanup.
- Market contributions converge by snapshot/heartbeat, not lockstep. Each
  player's contribution is saved locally, peers' contributions are cached for
  the connected session. Reconnect reconstructs the shared view from online
  clients; contributions from absent players are not recovered until they return.
  Game-clock differences can temporarily change the report.
- Unimplemented systems (offline leader settlement, global event scheduling,
  shared authoritative customer pools, buyouts, etc.) need explicit network
  authority and save/reconnect tests before release.

## Bug reports

Send both clients' `Documents/My Games/Skyrim Special Edition/SKSE/TradeEmpire.log`,
STRPM version, server relay startup log and which test failed. The Trade Empire
log includes protocol connection, authenticated owner, mirror reference, closure
and transaction warnings. F10 > Party shops shows live connection diagnostics.
