#pragma once

#include "State.h"

// The economy clock: NPC sales every game hour, then daily and weekly upkeep.
namespace ECO::Simulation
{
	// Hours since the game started (whole game hours).
	std::uint32_t CurrentHour();

	// Call regularly on the game thread. Runs every game hour that has passed since the last
	// call, including hours skipped by sleeping, waiting and fast travel.
	void Tick();
	int EstimateDividend(unsigned index, std::uint32_t hour);

	// Call after a save loads or a new game starts.
	void OnGameReady();

	// Books a sale: gold into the till, this week's sales, reputation, rank XP and the ledger.
	void RecordSale(Shop& a_shop, std::int32_t a_gold, std::uint32_t a_hour, std::string a_ledgerText);

	// A completed (not merely quoted) sale puts goods into its hold. The
	// owner is the only one who records this for a co-op sale.
	void RecordMarketSale(Shop& a_shop, Category a_category, std::int32_t a_count,
		std::int32_t gold, std::uint32_t hour);

	// Pauses the clock while a save is loading.
	void SetInGame(bool a_inGame);

	// Starts a background timer that queues Tick() on the game thread twice a second.
	void StartTimer();
}
