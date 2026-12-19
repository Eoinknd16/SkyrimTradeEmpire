#pragma once

#include "Trader.h"

namespace ECO::Contracts
{
	using Hour = std::uint32_t;
	inline constexpr Hour duration = 72;
	struct Festival
	{
		std::string_view name;
		Category first;
		Category second;
		constexpr bool Wants(Category c) const { return first == c || second == c; }
	};
	inline constexpr std::array<Festival, 7> calendar{{
		{ "Guard muster", Category::Weapons, Category::Armour },
		{ "Harvest feast", Category::Food, Category::Misc },
		{ "Alchemists' fair", Category::Ingredients, Category::Potions },
		{ "Smiths' gathering", Category::OreIngots, Category::Jewellery },
		{ "Hunting season", Category::Arrows, Category::Hides },
		{ "Scholars' moot", Category::Books, Category::Magic },
		{ "Masquerade", Category::Clothing, Category::Poisons }
	}};

	// No random state. The same business hour always has the same local calendar.
	constexpr Festival Event(Hold hold, Hour hour)
	{
		return calendar[(hour / duration + 3u * static_cast<unsigned>(hold)) % calendar.size()];
	}

	struct Town
	{
		int prosperity{};
		constexpr void Midnight() { prosperity = std::max(0, prosperity - 1); }
		constexpr void Success() { prosperity = std::min(25, prosperity + 4); }
		constexpr int Demand(bool featured) const { return 100 + prosperity + (featured ? 75 : 0); }
		constexpr bool Valid() const { return prosperity >= 0 && prosperity <= 25; }
	};

	enum class Goal : std::uint8_t { Featured, Volume, Revenue };
	struct Offer
	{
		Goal goal{};
		Category goods{};
		int target{};
		int reward{};
		bool operator==(const Offer&) const = default;
	};

	// A specialist gets a legal fallback if neither festival category is allowed.
	constexpr Category Focus(Hold h, Hour hour, bool specialist, Trader::Type type)
	{
		const auto event = Event(h, hour);
		if (!specialist || Trader::Accepts(type, event.first, 10)) return event.first;
		if (Trader::Accepts(type, event.second, 10)) return event.second;
		for (unsigned i = 0; i < kCategoryCount; ++i) {
			auto c = static_cast<Category>((hour / duration + i) % kCategoryCount);
			if (Trader::Accepts(type, c, 10)) return c;
		}
		return Category::Food;
	}

	constexpr std::array<Offer, 3> Board(Hold h, Hour hour, unsigned tier, Trader::Type type)
	{
		const auto c = Focus(h, hour, tier == 1, type);
		const int scale = tier == 0 ? 1 : (tier == 1 ? 2 : 3);
		return {{
			{ Goal::Featured, c, 4 * scale, 120 * scale },
			{ Goal::Volume, c, 12 * scale, 90 * scale },
			{ Goal::Revenue, c, tier == 0 ? 300 : (tier == 1 ? 1500 : 5000), 160 * scale }
		}};
	}

	struct Notice
	{
		Goal goal{};
		Category goods{};
		int target{};
		int progress{};
		constexpr bool Valid() const
		{
			return goal <= Goal::Revenue && goods < Category::kCount &&
				target > 0 && target <= 5000 && progress >= 0 && progress < target;
		}
	};

	struct Job
	{
		Offer offer{};
		Hour due{};
		Hour available{};
		int progress{};
		int completed{};
		int missed{};
		int bonuses{};
		constexpr Notice Status() const { return { offer.goal, offer.goods, offer.target, progress }; }
		constexpr bool Valid() const
		{
			if (completed < 0 || completed > 10000000 || missed < 0 || missed > 10000000 || bonuses < 0 || bonuses > 1000000000) return false;
			if (!due) return progress == 0 && !offer.target && !offer.reward;
			if (due < duration || available || !Status().Valid()) return false;
			for (unsigned tier = 0; tier < 3; ++tier) {
				const auto expected = Board(Hold::Whiterun, 0, tier, Trader::Type::General)[static_cast<unsigned>(offer.goal)];
				if (offer.target == expected.target && offer.reward == expected.reward) return true;
			}
			return false;
		}
		constexpr bool Start(Offer quote, Hour now)
		{
			if (due || now < available || now > UINT32_MAX - duration) return false;
			auto next = *this;
			next.offer = quote;
			next.due = now + duration;
			next.available = 0;
			if (!next.Valid()) return false;
			*this = next;
			return true;
		}
		constexpr void Clear()
		{
			offer = {};
			due = 0;
			progress = 0;
		}
		constexpr bool Expire(Hour now)
		{
			if (!due || now < due) return false;
			Clear();
			++missed;
			return true;
		}
		constexpr int Sale(Hour now, Category c, int quantity, int gold)
		{
			if (!due || now < due - duration || now >= due || quantity <= 0 || gold <= 0 ||
				c >= Category::kCount || (offer.goal == Goal::Featured && c != offer.goods)) return 0;
			const int amount = offer.goal == Goal::Revenue ? gold : quantity;
			progress += std::min(amount, offer.target - progress);
			if (progress < offer.target) return 0;
			const int reward = offer.reward;
			++completed;
			bonuses += reward;
			available = now + std::min<Hour>(24, UINT32_MAX - now);
			Clear();
			return reward;
		}

		// Shared ordering for SKSE read, write and round-trip tests. No struct padding.
		template <class Self, class IO>
		static bool Fields(Self& job, IO io)
		{
			return io(job.offer.goal) && io(job.offer.goods) && io(job.offer.target) && io(job.offer.reward) &&
				io(job.due) && io(job.available) && io(job.progress) && io(job.completed) && io(job.missed) && io(job.bonuses);
		}
	};
}

namespace ECO::Contracts
{
	struct Industry
	{
		std::string_view name;
		Category goods;
	};
	inline constexpr std::array<Industry, 5> industries{{
		{ "Whiterun grain mill", Category::Food },
		{ "Windhelm tannery", Category::Hides },
		{ "Riften fishery", Category::Food },
		{ "Solitude clothiers", Category::Clothing },
		{ "Markarth smelter", Category::OreIngots }
	}};
	inline constexpr int capital = 2000;
	inline constexpr int resale = 1800;
	inline constexpr Hour week = 168;
	constexpr int Dividend(int rate, int prosperity, bool featured)
	{
		// 80 gold at a neutral market. Surpluses reduce the next payment.
		return std::clamp(80 + (std::clamp(rate, 0, 20000) - 10000) / 100 +
			std::clamp(prosperity, 0, 25) * 2 + (featured ? 30 : 0), 0, 240);
	}

	struct Stake
	{
		Hour due{};
		int balance{};
		int last{};
		constexpr bool Buy(Hour hour)
		{
			if (due || hour > UINT32_MAX - week) return false;
			due = hour + week;
			return true;
		}
		constexpr bool Credit(Hour hour, int amount)
		{
			if (!due || hour < due || amount < 0 || amount > 240) return false;
			// A gap beyond the simulation cap skips past weeks, never backdates a new stake.
			const std::uint64_t next = std::uint64_t(due) + (std::uint64_t(hour - due) / week + 1) * week;
			if (next > UINT32_MAX) return false;
			due = static_cast<Hour>(next);
			last = amount;
			balance += amount;
			return true;
		}
		constexpr int Collect(bool sell)
		{
			if (!due) return 0;
			const int payout = balance + (sell ? resale : 0);
			balance = 0;
			if (sell) *this = {};
			return payout;
		}
		constexpr bool Valid() const
		{
			return balance >= 0 && balance <= 1000000000 && last >= 0 && last <= 240 &&
				(due ? due >= week : balance == 0 && last == 0);
		}
	};
}
