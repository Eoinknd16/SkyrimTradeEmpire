#pragma once

#include "Catalog.h"

// Everything the mod keeps in the save (SKSE co-save). Game thread only.
namespace ECO
{
	enum class Tier : std::uint8_t
	{
		Stall,
		Storefront,
		ShopBuilding,
		TradingHouse
	};

	struct Shop
	{
		std::uint32_t id{ 0 };
		Tier          tier{ Tier::Stall };
		Hold          hold{ Hold::Whiterun };
		RE::FormID    counterRef{ 0 };      // the stall/counter in the world (created reference)
		std::uint8_t  stockSlot{ 0 };       // which stock chest in the storage cell
		std::int32_t  till{ 0 };            // gold waiting to be collected
		std::int32_t  debt{ 0 };            // unpaid tax and fees
		std::int32_t  markupPercent{ 100 }; // price as a percentage of item value
		float         reputation{ 30.0f };  // 0-100
		std::int32_t  weekSales{ 0 };       // gold sold since the last weekly bill
		std::int64_t  lifetimeSales{ 0 };
		std::int32_t  repProgress{ 0 };     // gold sold toward the next +1 reputation
		std::uint32_t openedDay{ 0 };       // game day the shop opened
		std::uint32_t emptyDays{ 0 };       // days in a row with nothing in stock
		std::uint32_t customersToday{ 0 };
		std::int32_t  awaySales{ 0 };       // gold sold while untended, for the "while you were away" note
		std::int32_t  awayItems{ 0 };
	};

	struct LedgerLine
	{
		std::uint32_t hour{ 0 };    // game hour (hours since the game started)
		std::uint32_t shopId{ 0 };
		std::int32_t  gold{ 0 };    // positive = earned, negative = paid
		std::string   text;
	};

	struct Rank
	{
		int              level;      // 1-4
		std::string_view title;
		std::int32_t     xpNeeded;   // total XP to reach this rank
	};

	inline constexpr std::array<Rank, 4> kRanks{ {
		{ 1, "Peddler", 0 },
		{ 2, "Trader", 250 },
		{ 3, "Merchant", 1500 },
		{ 4, "Master merchant", 5000 },
	} };

	struct State
	{
		std::uint64_t           seed{ 0 };        // shared randomness (sales rolls, events)
		std::uint32_t           lastHour{ 0 };    // last game hour the simulation ran for
		bool                    started{ false }; // lastHour is valid
		std::int32_t            xp{ 0 };
		std::int32_t            xpProgress{ 0 };  // gold sold toward the next XP point
		std::uint32_t           nextShopId{ 1 };
		std::vector<Shop>       shops;
		std::deque<LedgerLine>  ledger;           // newest last

		static State& Get() noexcept
		{
			static State singleton;
			return singleton;
		}

		void Reset() { *this = State{}; }

		Shop*       FindShop(std::uint32_t a_id);
		Shop*       ShopForCounter(RE::FormID a_counterRef);
		Shop*       StallOf();  // the player's market stall, if they have one
		const Rank& CurrentRank() const;
		const Rank* NextRank() const;
		void        AddLedger(std::uint32_t a_hour, std::uint32_t a_shopId, std::int32_t a_gold, std::string a_text);
	};

	inline constexpr std::size_t kLedgerMax = 60;

	// Price a shop charges for one of an item worth a_value.
	std::int32_t ShopPrice(const Shop& a_shop, std::int32_t a_value);

	// "Whiterun market stall"
	std::string ShopTitle(const Shop& a_shop);

	// ---- deterministic randomness: same seed + same inputs = same result on every machine ----
	std::uint64_t Mix(std::uint64_t a_value);
	double        Roll(std::uint64_t a_seed, std::uint64_t a_a, std::uint64_t a_b = 0, std::uint64_t a_c = 0);  // [0, 1)
	int           Poisson(double a_mean, std::uint64_t a_seed, std::uint64_t a_a, std::uint64_t a_b);
}
