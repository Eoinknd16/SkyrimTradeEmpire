#pragma once

#include "State.h"

// Buying from each other's shops in Skyrim Together (through STR Plugin Messaging API).
// Does nothing in single-player or when STRPM isn't installed.
//
// Each owner broadcasts their shops (where they are, and a listing of their stock).
// Everyone else keeps a copy in their save, puts a copy of the stall in their world,
// and can browse it. Buying takes the gold straight away and sends the purchase to the
// owner, whose game takes the item out of the real stock and puts the gold in the till.
// Purchases made while the owner is offline wait in the buyer's save and are sent when
// the owner is next online.
namespace ECO::Coop
{
	// Call once data is loaded.
	void Install();
	// Call after a save loads or a new game starts.
	void OnGameReady();
	// Call from the simulation tick (game thread, about twice a second).
	void Tick();

	// Our own shop changed (stock, prices, position): tell the party soon.
	void MarkDirty(std::uint64_t a_shopUid);
	// Our own shop was packed up.
	void ShopClosed(std::uint64_t a_shopUid);

	// Opens a party member's shop to browse: taking an item out buys it.
	void Browse(std::uint64_t a_uid);
	// A stall we don't know by its reference (e.g. Skyrim Together copied the owner's): the
	// party member's shop standing at the same spot, if any.
	RemoteShop* RemoteNear(const RE::TESObjectREFR* a_counter);

	std::string RemoteTitle(const RemoteShop& a_shop);
}
