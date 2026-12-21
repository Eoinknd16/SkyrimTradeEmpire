#include "State.h"
#include "Sites.h"

#include "Settings.h"
#include "Coop.h"

namespace ECO
{
	Shop* State::FindShop(std::uint32_t a_id)
	{
		const auto it = std::ranges::find(shops, a_id, &Shop::id);
		return it != shops.end() ? std::addressof(*it) : nullptr;
	}

	Shop* State::FindShopByUid(std::uint64_t a_uid)
	{
		const auto it = std::ranges::find(shops, a_uid, &Shop::uid);
		return a_uid && it != shops.end() ? std::addressof(*it) : nullptr;
	}

	RemoteShop* State::FindRemote(std::uint64_t a_uid)
	{
		const auto it = std::ranges::find(remoteShops, a_uid, &RemoteShop::uid);
		return a_uid && it != remoteShops.end() ? std::addressof(*it) : nullptr;
	}

	RemoteShop* State::RemoteForCounter(RE::FormID a_counterRef)
	{
		const auto it = std::ranges::find(remoteShops, a_counterRef, &RemoteShop::counterRef);
		return a_counterRef && it != remoteShops.end() ? std::addressof(*it) : nullptr;
	}

	Shop* State::ShopForCounter(RE::FormID a_counterRef)
	{
		if (a_counterRef == 0) {
			return nullptr;
		}
		const auto it = std::ranges::find(shops, a_counterRef, &Shop::counterRef);
		return it != shops.end() ? std::addressof(*it) : nullptr;
	}

	Shop* State::StallOf()
	{
		const auto it = std::ranges::find(shops, Tier::Stall, &Shop::tier);
		return it != shops.end() ? std::addressof(*it) : nullptr;
	}

	const Rank& State::CurrentRank() const
	{
		const Rank* best = &kRanks.front();
		for (const auto& rank : kRanks) {
			if (xp >= rank.xpNeeded) {
				best = &rank;
			}
		}
		return *best;
	}

	const Rank* State::NextRank() const
	{
		for (const auto& rank : kRanks) {
			if (xp < rank.xpNeeded) {
				return &rank;
			}
		}
		return nullptr;
	}

	void State::AddLedger(std::uint32_t a_hour, std::uint32_t a_shopId, std::int32_t a_gold, std::string a_text)
	{
		ledger.push_back({ a_hour, a_shopId, a_gold, std::move(a_text) });
		while (ledger.size() > kLedgerMax) {
			ledger.pop_front();
		}
	}

	std::int32_t ShopPrice(const Shop& a_shop, Category a_category, std::int32_t a_value)
	{
		const auto rate = Settings::Get().regionalPrices ? Coop::MarketRate(a_shop.hold, a_category) : Market::kNormal;
		return Market::Price(a_value, rate, a_shop.markupPercent);
	}

	std::int32_t PartyPrice(const Shop& a_shop, Category a_category, std::int32_t a_value)
	{
		return Market::Discount(ShopPrice(a_shop, a_category, a_value), a_shop.partyDiscount);
	}

	std::uint64_t NewUid()
	{
		static std::mt19937_64 rng{ (static_cast<std::uint64_t>(std::random_device{}()) << 32) ^ std::random_device{}() ^
			static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()) };
		std::uint64_t id = 0;
		while (id == 0) {
			id = rng();
		}
		return id;
	}

	std::string ShopTitle(const Shop& a_shop)
	{
		if (a_shop.venue && a_shop.venue <= 2 && static_cast<unsigned>(a_shop.hold) < Sites::markets.size()) {
			const auto& place = Sites::markets[static_cast<unsigned>(a_shop.hold)][a_shop.venue-1];
			if (a_shop.branch) return std::format("{} branch at {}", CityName(a_shop.hold),place.name);
			if (a_shop.tier == Tier::Stall) return std::format("{} pitch outside {}", CityName(a_shop.hold), place.name);
			return std::format("{} {} at {}", Trader::names[static_cast<unsigned>(a_shop.type)],
				a_shop.tier == Tier::Storefront ? "lease" : "shop", place.name);
		}
		switch (a_shop.tier) {
		case Tier::Stall:
			return std::format("{} market stall", CityName(a_shop.hold));
		case Tier::Storefront:
			return std::format("{} {} storefront", CityName(a_shop.hold), Trader::names[static_cast<unsigned>(a_shop.type)]);
		case Tier::ShopBuilding:
			return std::format("{} merchant shop", CityName(a_shop.hold));
		default:
			return std::format("{} trading house", CityName(a_shop.hold));
		}
	}

	std::uint64_t Mix(std::uint64_t a_value)
	{
		// splitmix64 finalizer
		a_value += 0x9E3779B97F4A7C15ull;
		a_value = (a_value ^ (a_value >> 30)) * 0xBF58476D1CE4E5B9ull;
		a_value = (a_value ^ (a_value >> 27)) * 0x94D049BB133111EBull;
		return a_value ^ (a_value >> 31);
	}

	double Roll(std::uint64_t a_seed, std::uint64_t a_a, std::uint64_t a_b, std::uint64_t a_c)
	{
		const auto h = Mix(Mix(Mix(a_seed ^ Mix(a_a)) ^ Mix(a_b + 0x51ED27ull)) ^ Mix(a_c + 0xA5A5ull));
		return static_cast<double>(h >> 11) * (1.0 / 9007199254740992.0);
	}

	int Poisson(double a_mean, std::uint64_t a_seed, std::uint64_t a_a, std::uint64_t a_b)
	{
		if (a_mean <= 0.0) {
			return 0;
		}
		// Knuth's method; means here are small (a few customers an hour at most).
		const double limit = std::exp(-std::min(a_mean, 30.0));
		double       product = 1.0;
		int          count = -1;
		std::uint64_t step = 0;
		do {
			++count;
			product *= Roll(a_seed, a_a, a_b, step++);
		} while (product > limit && count < 60);
		return count;
	}
}
