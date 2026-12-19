#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace ECO::Merchant
{
	constexpr float Radius(bool cart) { return cart ? 140.0f : 280.0f; }
	inline constexpr int deed = 10000;
	enum Upgrade : unsigned { Warehouse, Vault, Showroom, Clerk, Count };
	inline constexpr std::array<std::string_view, Count> names{
		"Warehouse", "Vault", "Showroom", "Sales clerk"
	};
	inline constexpr std::array<int, Count> costs{ 2000, 3000, 4000, 1500 };
	inline constexpr std::array<std::string_view, Count> benefits{
		"Expand from 80 to 120 distinct goods.",
		"Protect the entire till against robberies.",
		"Raise the item limit from 2,000 to 5,000 gold and increase customer draw by 25%.",
		"Serve up to 40 customers daily and double unattended draw. Wages cost 150 gold each billing week, starting with the next bill. Unpaid debt pauses the bonus."
	};

	struct Property
	{
		std::uint8_t flags{};
		int lastSales{};
		int lastCharges{};
		constexpr bool Has(unsigned i) const { return i < Count && (flags & (1u << i)); }
		constexpr bool Install(unsigned i)
		{
			if (i >= Count || Has(i)) return false;
			flags |= static_cast<std::uint8_t>(1u << i);
			return true;
		}
		constexpr unsigned Capacity() const { return Has(Warehouse) ? 120 : 80; }
		constexpr int Limit() const { return Has(Showroom) ? 5000 : 2000; }
		constexpr int Wages() const { return Has(Clerk) ? 150 : 0; }
		constexpr unsigned Customers(int debt) const { return Has(Clerk) && !debt ? 40 : 30; }
		constexpr float Draw(bool tending, int debt) const
		{
			return (Has(Showroom) ? 1.25f : 1.0f) * (Has(Clerk) && !tending && !debt ? 2.0f : 1.0f);
		}
		constexpr bool Valid() const { return flags < (1u << Count) && lastSales >= 0 && lastCharges >= 0; }
	};

	constexpr bool Eligible(int xp, std::int64_t sold, float reputation, int debt, bool bypass)
	{
		return debt == 0 && (bypass || (xp >= 1500 && sold >= 5000 && reputation >= 40));
	}
}

namespace ECO::Merchant
{
	// These indices match the objectives generated in tools/make_esp.py.
	constexpr int Objective(bool licensed, bool stall, bool trader, bool leaseAdvice,
		bool leased, bool eligible, bool deedAdvice, bool owned, bool improved)
	{
		if (owned) return improved ? 100 : 90;
		if (leased) return !eligible ? 60 : (deedAdvice ? 80 : 70);
		if (!licensed) return 10;
		if (!stall) return 20;
		if (!trader) return 30;
		return leaseAdvice ? 50 : 40;
	}
}
