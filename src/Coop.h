#pragma once

#include "State.h"

// Trade Empire's own shop protocol, separate from STR's vanilla object sync.
// Local owner references and read-only party mirrors are never interchangeable.
namespace ECO::Coop
{
	void Install();
	void OnGameLoading();
	void OnGameReady();
	void Tick();
	void MarkDirty(std::uint64_t uid);
	void MarkMarketDirty();
	int MarketPressure(Hold hold, Category category);
	int MarketRate(Hold hold, Category category);
	void ShopClosed(std::uint64_t uid);
	bool CanBrowse(const RemoteShop& shop);
	std::int32_t Available(const RemoteShop& shop, const Listing& listing);
	void RequestPurchase(std::uint64_t uid, std::string key, std::int32_t count, std::int32_t quotedPrice);
	std::vector<std::uint64_t> NearbyShops();
	bool PositionOccupied(const RE::TESObjectREFR* context, const RE::NiPoint3& position, float radius);
	std::string Status();
	std::string RemoteTitle(const RemoteShop& shop);
}
