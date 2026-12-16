#pragma once

// The economy clock: NPC sales every game hour, then daily and weekly upkeep.
namespace ECO::Simulation
{
	// Hours since the game started (whole game hours).
	std::uint32_t CurrentHour();

	// Call regularly on the game thread. Runs every game hour that has passed since the last
	// call, including hours skipped by sleeping, waiting and fast travel.
	void Tick();

	// Call after a save loads or a new game starts.
	void OnGameReady();

	// Pauses the clock while a save is loading.
	void SetInGame(bool a_inGame);

	// Starts a background timer that queues Tick() on the game thread twice a second.
	void StartTimer();
}
