#pragma once

#include "State.h"
#include "Sites.h"

// The world side of shops: stalls in towns, stock chests, gold, and the stock rules.
namespace ECO::Shops
{
	inline constexpr std::uint32_t kStockSlots = Enterprise::slots;     // stock chests in the plugin (make_esp.py STOCK_SLOTS)
	inline constexpr std::int32_t  kLicenseCost = 1000; // trade license, once per hold, from its steward
	inline constexpr std::int32_t  kStallPermit = 300;  // gold to set up a market stall
	inline constexpr std::int32_t  kStallWeeklyFee = 25;
	inline constexpr std::int32_t  kStallValueCap = 50; // most a single item can be worth on a stall
	inline constexpr float         kTendDistance = 450.0f;  // game units (about 6 metres)

	// Call once data is loaded: event sinks for the menu key, activating stalls and stocking.
	void Install();
	std::uint8_t GuideCity();
	int GuideStep();
	void GuideTick();
	bool LocateRival(unsigned index);
	bool AtRival(unsigned index);
	bool SurveyBranch(unsigned index);
	bool InsideBranch(unsigned index);
	std::uint32_t Commission(unsigned index);
	void Supply(Shop& destination, std::uint32_t hour);
	void Remit();
	bool CanPurchase(const Shop& shop);
	// Call after a save loads or a new game starts.
	void OnGameReady();

	RE::TESBoundObject* StallBase();
	RE::TESBoundObject* RemoteStallBase();
	RE::TESBoundObject* CounterBase(Tier tier, bool party);
	struct Site
	{
		RE::FormID door;
		unsigned anchor, plot;
		RE::NiPoint3 position;
		float yaw;
		RE::FormID cell{}; // nonzero for an existing venue

	};
	std::vector<Site> AvailableSites(Hold hold, Tier tier, std::uint64_t moving = 0);
	RE::TESObjectREFR* Address(const Shop& shop);
	void RequestLease(Hold city, Trader::Type type, const Site& site);
	bool ReviewLease(std::string_view speaker = {});
	void CancelLease();
	struct FixtureSite {
		unsigned index{};
		RE::NiPoint3 position{};
		float yaw{};
	};
	std::vector<FixtureSite> FixtureSites(const Shop& shop);
	bool Fit(std::uint64_t uid, const FixtureSite& site, Sites::Style style);
	Sites::Style CurrentStyle(const Shop& shop);
	bool TableAvailable();
	std::string FixtureStatus(const Shop& shop);
	bool PlainAvailable(bool stand);
	void Rebuild(std::uint64_t uid, Sites::Style style);
	void Stow(std::uint64_t uid);
	void RestoreStall(std::uint64_t uid, const Site& site);
	RE::TESObjectREFR* StockChest(const Shop& a_shop);
	RE::TESObjectREFR* Counter(const Shop& a_shop);
	bool               IsTending(const Shop& a_shop);

	// One line per stack in the stock chest, grouped by category.
	struct StockItem
	{
		RE::TESBoundObject* object{ nullptr };
		std::int32_t        count{ 0 };
		std::int32_t        value{ 0 };  // value of one, including improvements and enchantments
		std::string         name;
	};
	using StockByCategory = std::array<std::vector<StockItem>, kCategoryCount>;
	StockByCategory ReadStock(const Shop& a_shop);
	std::int32_t    StockCount(const StockByCategory& a_stock);

	// Takes a_count of an item out of the shop's stock (it's been sold).
	void RemoveFromStock(const Shop& a_shop, RE::TESBoundObject* a_object, std::int32_t a_count);

	// Player actions (game thread). Each one shows its own messages.
	void SetUpStall(Hold a_hold, std::optional<Trader::Type> type, const Site& site);
	std::string LeaseRequirements(bool& ready);
	void BuyLicense(Hold a_hold);
	void OpenStock(std::uint32_t a_shopId);
	bool StockEditing(std::uint32_t id);
	void CollectTill(std::uint32_t a_shopId);
	void PackUp(std::uint32_t a_shopId);

	// Why an item can't go on sale in this shop, or nothing if it can.
	std::optional<std::string> RejectReason(const Shop& a_shop, RE::InventoryEntryData& a_entry);

	std::int32_t PlayerGold();
	void         GivePlayerGold(std::int32_t a_amount);
	bool         TakePlayerGold(std::int32_t a_amount);
}
