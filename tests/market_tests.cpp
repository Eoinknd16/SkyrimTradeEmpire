#include "Caravan.h"
#include "Market.h"
#include "Trader.h"
#include "Merchant.h"
#include "CoopRules.h"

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
	Check(Merchant::Radius(true)*2 == Merchant::Radius(false), "single-width starter placement");
	Check(Caravan::Eligible(5000,true,0) && !Caravan::Eligible(4999,true,0) &&
		!Caravan::Eligible(5000,false,0) && !Caravan::Eligible(5000,true,1), "caravan requirements");
	for (unsigned h=0; h<5; ++h) {
		for (unsigned d=0; d<kHoldCount; ++d) {
			auto home = static_cast<Hold>(h);
			auto dest = static_cast<Hold>(d);
			auto quote = Caravan::Best(home, dest, Market::Specialty);
			if (home == dest) {
				Check(quote.hours == 0, "no local caravan");
				continue;
			}
			Check(quote.hours == (d>=5 ? 72u : 48u), "journey time");
			Check(quote.destination == dest && quote.Margin() > 0, "profitable default route");
			for (bool guarded : {false,true}) {
				Caravan::Trip trip;
				Check(trip.Depart(quote, guarded, 50), "dispatch");
				Check(!trip.Depart(quote, guarded, 50), "one active trip");
				Check(trip.Arrive(trip.due-1,false)==0, "no early payment");
				auto restored = trip;
				const int gold = restored.Arrive(trip.due+24,true);
				Check(gold==(guarded ? quote.payout : quote.payout/2), "ambush");
				Check(restored.profit==gold-quote.cost-(guarded ? 150 : 0), "margin and guards");
				Check(restored.Arrive(trip.due+48,false)==0 && restored.completed==1, "no double settlement");
				Check(restored.Depart(quote,false,200) && restored.Arrive(300,false)==quote.payout &&
					restored.completed==2 && restored.Valid(), "repeat contract");
			}
		}
	}
	Caravan::Trip bad;
	bad.destination=Hold::kCount;
	Check(!bad.Valid(), "invalid route rejected");

	Check(Merchant::Eligible(1500,5000,40,0,false), "deed milestones");
	Check(!Merchant::Eligible(1499,5000,40,0,false), "rank gate");
	Check(!Merchant::Eligible(1500,4999,40,0,false), "sales gate");
	Check(!Merchant::Eligible(1500,5000,39,0,false), "reputation gate");
	Check(!Merchant::Eligible(1500,5000,40,1,true), "debt survives override");
	Check(Merchant::Eligible(0,0,0,0,true), "developer deed override");
	for (unsigned mask=0; mask<16; ++mask) {
		Merchant::Property property;
		for (unsigned i=0; i<4; ++i) {
			if (mask & (1u<<i)) {
				Check(property.Install(i), "install upgrade");
				Check(!property.Install(i), "no duplicate charge");
			}
		}
		Check(property.Valid() && !property.Install(4), "valid property");
		Check(property.Capacity()==((mask&1)?120:80), "storage");
		Check(property.Has(Merchant::Vault)==bool(mask&2), "vault");
		Check(property.Limit()==((mask&4)?5000:2000), "value limit");
		Check(property.Wages()==((mask&8)?150:0), "wages");
		Check(property.Customers(0)==((mask&8)?40:30) && property.Customers(1)==30, "clerk debt");
		Check(property.Draw(false,0)==((mask&4)?1.25f:1.f)*((mask&8)?2.f:1.f), "away draw");
		Check(property.Draw(false,1)==property.Draw(true,0), "clerk suspension");
	}
	Check(!Merchant::Property{16}.Valid(), "unknown upgrade");
	for (int n=0; n<=9; ++n)
		Check(Merchant::Objective(n>=1,n>=2,n>=3,n>=4,n>=5,n>=6,n>=7,n>=8,n>=9)==10*(n+1), "charter path");
	Check(Merchant::Objective(false,false,false,false,true,false,false,false,false)==60, "existing lease");
	Check(Merchant::Objective(false,false,false,false,false,false,false,true,false)==90, "existing deed");

	Check(Trader::Eligible(250,2500,30,7),"trader milestones");
	Check(!Trader::Eligible(249,2500,30,7) && !Trader::Eligible(250,2499,30,7) &&
		!Trader::Eligible(250,2500,29,7) && !Trader::Eligible(250,2500,30,6),"each milestone required");
	Check(Trader::Valid(0,250) && Trader::Valid(0,0) && !Trader::Valid(0,2.5f),"xp commands");
	Check(Trader::Valid(1,100) && !Trader::Valid(1,101) && !Trader::Valid(1,-2),"reputation bounds");
	Check(Trader::Valid(2,30) && !Trader::Valid(2,31) && !Trader::Valid(2,0),"day bounds");
	Check(Trader::Valid(3,2) && Trader::Valid(3,3) && !Trader::Valid(3,4) && !Trader::Valid(3,0),"implemented tiers");
	constexpr Category examples[]={Category::Misc,Category::Armour,Category::Ingredients,Category::Magic,
		Category::Jewellery,Category::Arrows,Category::Clothing,Category::Food};
	for (unsigned i=0;i<Trader::names.size();++i) {
		const auto type=static_cast<Trader::Type>(i);
		Check(Trader::Accepts(type,examples[i],500) && !Trader::Accepts(type,examples[i],501),"specialty and price cap");
		Check(!Trader::Accepts(type,examples[(i+2)%8],500),"wrong specialty");
	}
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
	// Shared rates depend on the sum, not who publishes first or which player is local.
	Check(Market::RateForPressure(H::Whiterun, C::Weapons, 1000 + 3000) == 7200, "combined party pressure");
	Check(Market::RateForPressure(H::Whiterun, C::Weapons, 3000 + 1000) == 7200, "peer order independent");
	Check(Market::CombinedPressure(4000 + 4000) == 4000, "party pressure cap");
	Check(Market::AgedPressure(3000, 1) == 2700, "offline contribution fades");
	Check(Market::AgedPressure(-4000, 100000) == 0, "offline catchup bounded");
	using namespace CoopRules;
	Check(StallAccess(true, false, true, false, false) == Access::Owner, "owned record only");
	Check(StallAccess(false, true, false, true, true) == Access::Buyer, "party stall buyer only");
	Check(StallAccess(true, false, false, true, true) == Access::None, "legacy wrong base fails closed");
	Check(StallAccess(true, false, true, true, true) == Access::None, "ambiguous ref fails closed");
	Check(StallAccess(false, true, true, false, true) == Access::None, "remote base cannot grant owner controls");
	Check(StallAccess(false, true, false, true, false) == Access::None, "disconnected or out of range");
	Check(StallAccess(true, false, false, false, true) == Access::None, "unregistered stall has no owner controls");
	Check(AcceptSender(1, 2, "Friend"), "authenticated peer accepted");
	Check(!AcceptSender(1, 1, "Self"), "loopback rejected");
	Check(!AcceptSender(1, 0, "Unknown"), "anonymous sender rejected");
	Check(!AcceptSender(1, 2, ""), "missing authenticated name rejected");
	Check(OwnerMatches("Eoin", "Eoin"), "only owner can update listing");
	Check(!OwnerMatches("Eoin", "Friend"), "different owner rejected");
	Check(!OwnerMatches("", ""), "legacy pending cannot settle");
	Check(FreshRevision(11, 10, true), "new listing on same connection");
	Check(!FreshRevision(9, 10, true), "stale listing rejected");
	Check(!FreshRevision(10, 10, true), "duplicate listing rejected");
	Check(FreshRevision(1, 100, false), "new connection accepts fresh listing after reconnect");
	Check(Cost(3, 10) == 30, "buy total");
	Check(Cost(1001, 1) == 0, "bounded purchase quantity");
	Check(Cost(1000, INT32_MAX) == 0, "overflow rejected");
	Check(CanSettle(1, 10, 1, 10), "first buyer takes last item");
	Check(!CanSettle(1, 10, 0, 10), "second buyer cannot duplicate last item");
	Check(!CanSettle(1, 10, 1, 12), "changed price rejected");
	Check(Refund(100, 10, 7) == 30, "partial settlement refunds difference");
	Check(Refund(100, 10, 0) == 100, "rejected purchase refunds all escrow");
	Check(Refund(100, 10, 10) == 0, "full settlement keeps gold");
	Check(Refund(100, 10, 11) < 0, "invalid settlement rejected");
	Check(Refund(100, 3, 2) < 0, "invalid nonintegral quote rejected");

	std::cout << checks << " market and co-op rule checks passed\n";
}
