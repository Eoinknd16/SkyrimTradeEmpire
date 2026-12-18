#pragma once

// Pure economic model: no game API, clock, random state or platform dependencies.
// Keep enum order stable: it is used by save data and multiplayer listings.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace ECO
{
	enum class Category : std::uint8_t
	{
		Weapons, Armour, Arrows, Potions, Poisons, Ingredients, Food, OreIngots,
		Hides, Jewellery, Clothing, Magic, Books, Misc, kCount
	};
	inline constexpr std::size_t kCategoryCount = static_cast<std::size_t>(Category::kCount);

	enum class Hold : std::uint8_t
	{
		Whiterun, Eastmarch, Rift, Haafingar, Reach, Falkreath, Pale, Hjaalmarch, Winterhold, kCount
	};
	inline constexpr std::size_t kHoldCount = static_cast<std::size_t>(Hold::kCount);

	namespace Market
	{
		// 10,000 basis points = the unmodified value. Positive supply lowers prices.
		inline constexpr int kNormal = 10000;
		inline constexpr int kMaxPressure = 4000;  // +/- 40% of the hold's normal rate
		inline constexpr int kPressurePerItem = 75; // 40 items move supply by 30%

		constexpr bool Valid(Hold a_hold, Category a_category)
		{
			return static_cast<std::size_t>(a_hold) < kHoldCount &&
			       static_cast<std::size_t>(a_category) < kCategoryCount;
		}

		// Shared by the regional price and customer-demand models. Fish, mead and
		// individual ores are currently represented by their broader categories.
		constexpr int Specialty(Hold a_hold, Category a_category)
		{
			using C = Category;
			const auto is = [a_category](auto... categories) { return ((a_category == categories) || ...); };
			switch (a_hold) {
			case Hold::Whiterun:
				return is(C::Weapons, C::Armour) ? 12000 : is(C::Food) ? 8000 : kNormal;
			case Hold::Eastmarch:
				return is(C::Weapons, C::Armour, C::Food) ? 12000 : is(C::Hides, C::OreIngots) ? 8000 : kNormal;
			case Hold::Rift:
				return is(C::OreIngots) ? 12000 : is(C::Ingredients) ? 8000 : kNormal;
			case Hold::Haafingar:
				return is(C::Clothing, C::Jewellery) ? 12000 : kNormal;
			case Hold::Reach:
				return is(C::Food) ? 12000 : is(C::Jewellery) ? 8000 : kNormal;
			case Hold::Falkreath:
				return is(C::Potions) ? 12000 : is(C::Hides, C::Arrows) ? 8000 : kNormal;
			case Hold::Pale:
				return is(C::Food, C::Clothing) ? 12000 : is(C::OreIngots) ? 8000 : kNormal;
			case Hold::Hjaalmarch:
				return is(C::Weapons, C::Potions) ? 12000 : is(C::Ingredients) ? 8000 : kNormal;
			case Hold::Winterhold:
				return is(C::Food) ? 12000 : is(C::Magic) ? 13500 : kNormal;
			default:
				return kNormal;
			}
		}

		struct State
		{
			using PressureTable = std::array<std::array<std::int32_t, kCategoryCount>, kHoldCount>;
			PressureTable pressure{}; // serialized explicitly, in enum order

			constexpr int Pressure(Hold a_hold, Category a_category) const
			{
				if (!Valid(a_hold, a_category)) {
					return 0;
				}
				return std::clamp<int>(pressure[static_cast<std::size_t>(a_hold)][static_cast<std::size_t>(a_category)],
					-kMaxPressure, kMaxPressure);
			}

			constexpr int Rate(Hold a_hold, Category a_category) const
			{
				if (!Valid(a_hold, a_category)) {
					return kNormal;
				}
				return Specialty(a_hold, a_category) * (kNormal - Pressure(a_hold, a_category)) / kNormal;
			}

			// Positive quantity = goods sold into the hold; negative = goods bought
			// from it. Only completed player-shop sales are fed into this in phase 3a.
			constexpr bool Trade(Hold a_hold, Category a_category, std::int32_t a_quantity)
			{
				if (!Valid(a_hold, a_category)) {
					return false;
				}
				auto& supply = pressure[static_cast<std::size_t>(a_hold)][static_cast<std::size_t>(a_category)];
				const auto next = std::clamp<std::int64_t>(static_cast<std::int64_t>(Pressure(a_hold, a_category)) +
					static_cast<std::int64_t>(a_quantity) * kPressurePerItem, -kMaxPressure, kMaxPressure);
				const bool changed = supply != next;
				supply = static_cast<std::int32_t>(next);
				return changed;
			}

			// The supply level moves 10% toward normal at each in-game midnight.
			constexpr bool Decay()
			{
				bool changed = false;
				for (auto& hold : pressure) {
					for (auto& supply : hold) {
						const auto next = std::clamp<int>(supply, -kMaxPressure, kMaxPressure) * 9 / 10;
						changed |= next != supply;
						supply = next;
					}
				}
				return changed;
			}
		};

		// Shared market snapshots are separate owner contributions. Sum first and
		// clamp once; iteration order cannot change the effective regional price.
		constexpr int CombinedPressure(std::int64_t a_total)
		{
			return static_cast<int>(std::clamp<std::int64_t>(a_total, -kMaxPressure, kMaxPressure));
		}

		constexpr int RateForPressure(Hold hold, Category category, std::int64_t total)
		{
			return Valid(hold, category) ? Specialty(hold, category) *
				(kNormal - CombinedPressure(total)) / kNormal : kNormal;
		}

		constexpr int AgedPressure(int pressure, std::uint32_t elapsedDays)
		{
			pressure = CombinedPressure(pressure);
			// A capped pressure always reaches zero quickly; don't loop years.
			for (std::uint32_t day = 0; pressure && day < elapsedDays; ++day) pressure = pressure * 9 / 10;
			return pressure;
		}

		// Integer arithmetic with half-up rounding keeps price quotes consistent,
		// even for very cheap goods. Multiply in 64 bits before narrowing.
		constexpr std::int32_t Price(std::int32_t a_base, int a_rate, int a_markup)
		{
			const auto numerator = static_cast<std::int64_t>(std::max(a_base, 0)) *
				std::clamp(a_rate, 0, 20000) * std::clamp(a_markup, 1, 200);
			return static_cast<std::int32_t>(std::clamp<std::int64_t>((numerator + 500000) / 1000000,
				1, std::numeric_limits<std::int32_t>::max()));
		}

		constexpr std::int32_t Discount(std::int32_t a_price, int a_discount)
		{
			const auto numerator = static_cast<std::int64_t>(std::max(a_price, 1)) * (100 - std::clamp(a_discount, 0, 90));
			return static_cast<std::int32_t>(std::max<std::int64_t>(1, (numerator + 50) / 100));
		}
	}
}
