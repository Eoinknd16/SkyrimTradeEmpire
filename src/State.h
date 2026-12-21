#pragma once

#include "Catalog.h"
#include "Trader.h"
#include "Merchant.h"
#include "Caravan.h"
#include "Contracts.h"
#include "Rivals.h"
#include "Enterprise.h"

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
		Merchant::Property property;
		bool branch{};
		Enterprise::Order order{};
		unsigned HouseIndex() const { return Enterprise::House(hold,venue); }
		Contracts::Job job;
		Trader::Type type{ Trader::Type::General };
		std::uint32_t id{ 0 };              // local id (menus, ledger)
		std::uint64_t uid{ 0 };             // party-wide id other players use to buy from it
		Tier          tier{ Tier::Stall };
		Hold          hold{ Hold::Whiterun };
		// Borrowed references are read-only. Only counterRef belongs to the plugin.
		RE::FormID venueDoor{}, venueCell{};
		std::uint8_t venue{}; // 0 = free-standing, 1..2 = city landmark
		RE::FormID    counterRef{ 0 };      // the stall/counter in the world (created reference)
		std::uint8_t  stockSlot{ 0 };       // which stock chest in the storage cell
		std::int32_t  till{ 0 };            // gold waiting to be collected
		std::int32_t  debt{ 0 };            // unpaid tax and fees
		std::int32_t  markupPercent{ 100 }; // price as a percentage of item value
		std::int32_t  partyDiscount{ 0 };   // percent off for party members (0-50)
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

	// One stack in someone else's shop, as its owner last described it.
	struct Listing
	{
		std::string  key;        // ItemCodec key
		std::int32_t count{ 0 };
		std::int32_t price{ 0 }; // per item, party discount included
	};

	// A party member's shop, copied into this save so it can be browsed (even while they're offline).
	struct RemoteShop
	{
		bool walkIn{};
		Contracts::Notice notice;  // display only, refreshed by the owner
		std::uint64_t        uid{ 0 };
		std::uint64_t        rev{ 0 };            // owner's revision: newer listings replace older ones
		std::string          owner;       // their Skyrim Together name
		std::string          title;       // "Whiterun market stall"
		Hold                 hold{ Hold::Whiterun };
		Tier                 tier{ Tier::Stall };
		std::int32_t         markupPercent{ 100 };
		std::int32_t         partyDiscount{ 0 };
		std::string          world;       // portable worldspace FormKey (v5); legacy saves used editor ID
		RE::NiPoint3         position;
		float                angle{ 0.0f };
		std::vector<Listing> stock;
		RE::FormID           counterRef{ 0 };  // our local copy of their stall (created reference)
		bool                 trusted{ false }; // received via authenticated v2 transport, not legacy cache
	};

	// Something we bought from a party member's shop that they haven't confirmed yet.
	struct PendingPurchase
	{
		std::uint64_t id{ 0 };
		std::uint64_t shopUid{ 0 };
		std::string   key;
		std::int32_t  count{ 0 };
		std::int32_t  paid{ 0 };
		std::string   owner;  // empty means legacy optimistic v1 purchase; never replay as v2
	};

	struct PurchaseReceipt
	{
		std::uint64_t id{ 0 };
		std::uint64_t shopUid{ 0 };
		std::string buyer;
		std::int32_t accepted{ 0 }; // number actually removed at the owner's shop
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

	struct LeaseDraft
	{
		Hold city;
		Trader::Type type;
		unsigned anchor;
		RE::FormID door, cell;
	};

	struct State
	{
		std::array<Contracts::Town, kHoldCount> towns{};
		Contracts::Town& TownFor(Hold hold) { return towns.at(static_cast<std::size_t>(hold)); }
		std::array<Contracts::Stake, Contracts::industries.size()> stakes{};
		Caravan::Trip trip;
		Rivals::Book rivals;
		RE::FormID rivalDoor{}, rivalCell{};
		std::uint32_t extraDays{};
		bool bypassStorefront{};
		bool bypassDeed{};
		std::uint8_t guideCity{ 255 }; // inactive until selected in F10
		std::uint8_t advice{};
		std::optional<LeaseDraft> draft;
		unsigned opening{Rivals::none};
		RE::FormID openingDoor{}, openingCell{};
		void ClearOpening() { opening=Rivals::none; openingDoor=openingCell=0; }
		Shop* BranchAt(unsigned i)
		{
			if (i<Rivals::none)
				for (auto& shop:shops) if (shop.branch && shop.HouseIndex()==i) return &shop;
			return nullptr;
		}
		Enterprise::Reach Network() const
		{
			Enterprise::Reach result;
			for (const auto& shop:shops)
				if (shop.branch) result.Include(shop.hold,shop.lifetimeSales,shop.property.flags!=0);
			return result;
		}
		Shop* OwnedShop()
		{
			for (auto& s : shops) if (s.tier == Tier::ShopBuilding && !s.branch) return &s;
			return nullptr;
		}
		Shop* Storefront()
		{
			for (auto& s : shops) if (s.tier==Tier::Storefront) return &s;
			return nullptr;
		}
		std::uint64_t           seed{ 0 };        // shared randomness (sales rolls, events)
		std::uint32_t           lastHour{ 0 };    // last game hour the simulation ran for
		bool                    started{ false }; // lastHour is valid
		std::int32_t            xp{ 0 };
		std::int32_t            xpProgress{ 0 };  // gold sold toward the next XP point
		std::uint32_t           nextShopId{ 1 };
		std::uint16_t           licenses{ 0 };        // bit per hold: trade license bought
		std::uint16_t           licenseAsked{ 0 };    // bit per hold: told where to buy one (offer it after talking to them)
		Market::State           market;           // regional supply, independent of loaded cells
		std::vector<Shop>       shops;
		std::deque<LedgerLine>  ledger;           // newest last
		std::vector<RemoteShop> remoteShops;
		std::vector<PendingPurchase> pending;     // our purchases waiting for the owner
		std::deque<std::uint64_t>    applied;     // purchases from others already applied to our shops
		std::vector<PurchaseReceipt> receipts; // durable v2 decisions; duplicate requests replay the same result
		std::map<std::uint64_t, std::string> remoteClosed; // authenticated closure tombstones
		std::deque<std::uint64_t>    closedShops; // our packed-up shops, so late purchases can still be settled

		static State& Get() noexcept
		{
			static State singleton;
			return singleton;
		}

		void Reset() { *this = State{}; }

		bool HasLicense(Hold a_hold) const { return (licenses >> static_cast<int>(a_hold)) & 1; }
		Shop*       FindShop(std::uint32_t a_id);
		Shop*       FindShopByUid(std::uint64_t a_uid);
		RemoteShop* FindRemote(std::uint64_t a_uid);
		RemoteShop* RemoteForCounter(RE::FormID a_counterRef);
		Shop*       ShopForCounter(RE::FormID a_counterRef);
		Shop*       StallOf();  // the player's market stall, if they have one
		const Rank& CurrentRank() const;
		const Rank* NextRank() const;
		void        AddLedger(std::uint32_t a_hour, std::uint32_t a_shopId, std::int32_t a_gold, std::string a_text);
	};

	inline constexpr std::size_t kLedgerMax = 60;

	// Price a shop charges for one of an item worth a_value.
	std::int32_t ShopPrice(const Shop& a_shop, Category a_category, std::int32_t a_value);

	// "Whiterun market stall"
	std::string ShopTitle(const Shop& a_shop);

	// Price for a party member: the shop price with the party discount taken off.
	std::int32_t PartyPrice(const Shop& a_shop, Category a_category, std::int32_t a_value);

	// A new random 64-bit id (never 0).
	std::uint64_t NewUid();

	// ---- deterministic randomness: same seed + same inputs = same result on every machine ----
	std::uint64_t Mix(std::uint64_t a_value);
	double        Roll(std::uint64_t a_seed, std::uint64_t a_a, std::uint64_t a_b = 0, std::uint64_t a_c = 0);  // [0, 1)
	int           Poisson(double a_mean, std::uint64_t a_seed, std::uint64_t a_a, std::uint64_t a_b);
}
