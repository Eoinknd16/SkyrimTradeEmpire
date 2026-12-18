#include "Market.h"

#include <cstdlib>
#include <iostream>

namespace
{
	int checks = 0;

	void Check(bool condition, const char* message)
	{
		++checks;
		if (!condition) {
			std::cerr << "FAIL: " << message << '\n';
			std::exit(EXIT_FAILURE);
		}
	}
}

int main()
{
	using namespace ECO;
	using C = Category;
	using H = Hold;
	Market::State market;

	Check(market.Rate(H::Whiterun, C::Weapons) == 12000, "Whiterun weapons premium");
	Check(market.Rate(H::Whiterun, C::Food) == 8000, "Whiterun food discount");
	Check(market.Rate(H::Winterhold, C::Magic) == 13500, "Winterhold magic premium");
	Check(market.Rate(H::Reach, C::Jewellery) == 8000, "Markarth jewellery discount");
	Check(Market::Price(50, market.Rate(H::Whiterun, C::Weapons), 100) == 60, "local price");
	Check(Market::Price(50, market.Rate(H::Whiterun, C::Weapons), 125) == 75, "markup follows local price");
	Check(Market::Discount(75, 25) == 56, "party discount follows markup");
	Check(Market::Price(50, Market::kNormal, 125) == 63, "disabled market uses legacy base price");
	Check(Market::Price(1, 4800, 80) == 1, "minimum gold price");
	Check(Market::Price(0, 12000, 100) == 1, "zero value minimum");
	Check(Market::Price(5, 12000, 125) == 8, "half-up rounding");
	Check(Market::Price(INT32_MAX, 18900, 200) == INT32_MAX, "price saturates instead of overflowing");
	Check(!market.Trade(H::Whiterun, C::Weapons, 0), "zero quantity does nothing");
	Check(market.Trade(H::Whiterun, C::Weapons, 40), "sale changes supply");
	Check(market.Pressure(H::Whiterun, C::Weapons) == 3000, "40 items raise supply by 30%");
	Check(market.Rate(H::Whiterun, C::Weapons) == 8400, "surplus multiplies regional rate");
	Check(market.Rate(H::Whiterun, C::Armour) == 12000, "categories are independent");
	Check(market.Rate(H::Eastmarch, C::Weapons) == 12000, "holds are independent");
	Check(market.Decay(), "daily decay detects changes");
	Check(market.Pressure(H::Whiterun, C::Weapons) == 2700, "10% daily decay");
	Check(market.Rate(H::Whiterun, C::Weapons) == 8760, "rate recovers after one day");
	market.Trade(H::Whiterun, C::Weapons, INT32_MAX);
	Check(market.Pressure(H::Whiterun, C::Weapons) == 4000, "upper pressure cap with very large trade");
	Check(market.Rate(H::Whiterun, C::Weapons) == 7200, "minimum rate is 60% of specialty");
	Check(!market.Trade(H::Whiterun, C::Weapons, 1), "already capped");
	market.Trade(H::Whiterun, C::Weapons, INT32_MIN);
	Check(market.Pressure(H::Whiterun, C::Weapons) == -4000, "lower pressure cap with very large trade");
	Check(market.Rate(H::Whiterun, C::Weapons) == 16800, "maximum rate is 140% of specialty");
	market.Decay();
	Check(market.Pressure(H::Whiterun, C::Weapons) == -3600, "shortages also fade");
	Check(!market.Trade(H::kCount, C::Food, 1), "invalid hold ignored");
	Check(!market.Trade(H::Whiterun, C::kCount, 1), "invalid category ignored");
	Check(market.Rate(H::kCount, C::Food) == Market::kNormal, "invalid market uses normal rate");
	// This is the exact table stored in the co-save. Restoring it should restore rates.
	Market::State restored{market.pressure};
	Check(restored.Rate(H::Whiterun, C::Weapons) == market.Rate(H::Whiterun, C::Weapons), "pressure table round trip");
	for (int day = 0; day < 90; ++day) {
		market.Decay();
		restored.Decay();
	}
	Check(market.pressure == restored.pressure, "identical saved data produces identical recovery");
	Check(market.Pressure(H::Whiterun, C::Weapons) == 0, "pressure returns to zero");
	Check(!market.Decay(), "normal market stays normal");

	// The production table covers all holds/categories and never produces invalid rates.
	for (std::size_t h = 0; h < kHoldCount; ++h) {
		for (std::size_t c = 0; c < kCategoryCount; ++c) {
			const auto hold = static_cast<H>(h);
			const auto category = static_cast<C>(c);
			const auto rate = market.Rate(hold, category);
			Check(rate >= 8000 && rate <= 13500, "valid specialty for every hold/category");
		}
	}
	std::cout << checks << " market checks passed\n";
}
