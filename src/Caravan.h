#pragma once
#include "Market.h"

namespace ECO::Caravan
{
	inline constexpr int escort = 150;
	inline constexpr int units = 20;
	constexpr bool Eligible(int xp, bool improved, int debt)
	{
		return xp >= 5000 && improved && debt == 0;
	}

	struct Offer
	{
		Hold destination{};
		Category goods{};
		int cost{};
		int payout{};
		std::uint32_t hours{};
		constexpr int Margin() const { return payout - cost; }
		bool operator==(const Offer&) const = default;
	};

	// Price one wholesale lot. Remote capitals take an extra day.
	template <class Rate>
	constexpr Offer Best(Hold home, Hold destination, Rate rate)
	{
		if (home == destination || !Market::Valid(home, Category::Food) ||
			!Market::Valid(destination, Category::Food)) return {};
		const bool distant = static_cast<unsigned>(destination) >= 5;
		Offer best{};
		for (unsigned i = 0; i < kCategoryCount; ++i) {
			auto c = static_cast<Category>(i);
			const int buy = Market::Price(2000, rate(home, c), 100);
			const int sell = Market::Price(2000, rate(destination, c), 110);
			Offer lot{ destination, c, buy + (distant ? 180 : 100), sell, distant ? 72u : 48u };
			if (!best.hours || lot.Margin() > best.Margin()) best = lot;
		}
		return best;
	}

	struct Trip
	{
		std::uint32_t due{};
		Hold destination{};
		Category goods{};
		std::int32_t cost{};
		std::int32_t payout{};
		std::uint8_t guarded{};
		std::uint32_t completed{};
		std::int64_t profit{};
		constexpr bool Valid() const
		{
			return Market::Valid(destination, goods) && guarded <= 1 &&
				cost >= 0 && cost <= 4330 && payout >= 0 && payout <= 4400 &&
				(!due || (cost > 0 && payout > 0)) && completed <= 10000000 &&
				profit >= -44000000000LL && profit <= 44000000000LL;
		}
		constexpr bool Depart(const Offer& offer, bool hire, std::uint32_t now)
		{
			if (due || !offer.hours || offer.hours > UINT32_MAX - now) return false;
			Trip next{ now + offer.hours, offer.destination, offer.goods,
				offer.cost + (hire ? escort : 0), offer.payout, static_cast<std::uint8_t>(hire), completed, profit };
			if (!next.Valid()) return false;
			*this = next;
			return true;
		}
		constexpr int Arrive(std::uint32_t now, bool ambush)
		{
			if (!due || now < due) return 0;
			const int gold = ambush && !guarded ? payout / 2 : payout;
			due = 0;
			++completed;
			profit += gold - cost;
			return gold;
		}
	};
}
