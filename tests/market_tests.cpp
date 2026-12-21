#include "Enterprise.h"
#include "Rivals.h"
#include "Sites.h"
#include "Contracts.h"
#include <cstring>
#include <vector>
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
	void TestGuild()
	{
		using namespace ECO;
		using namespace ECO::Contracts;
		for (unsigned h = 0; h < kHoldCount; ++h) {
			auto hold = static_cast<Hold>(h);
			std::array<bool, kCategoryCount> seen{};
			for (unsigned period = 0; period < calendar.size(); ++period) {
				const auto hour = duration * period;
				auto event = Event(hold, hour);
				Check(event.name == Event(hold, hour + 71).name && event.name != Event(hold, hour + 72).name, "event boundaries");
				seen[static_cast<unsigned>(event.first)] = true;
				seen[static_cast<unsigned>(event.second)] = true;
				for (unsigned t = 0; t < Trader::names.size(); ++t) {
					const auto type = static_cast<Trader::Type>(t);
					const auto offers = Board(hold, hour, 1, type);
					Check(Trader::Accepts(type, offers[0].goods, 10), "legal specialist offer");
				}
			}
			Check(std::ranges::all_of(seen, [](bool value){return value;}), "calendar covers every category");
		}
		for (unsigned tier = 0; tier < 3; ++tier) {
			for (auto o : Board(Hold::Whiterun, 0, tier, Trader::Type::General)) {
				Job job;
				Check(job.Start(o, 100) && !job.Start(o, 101), "single active contract");
				Check(!job.Sale(99, o.goods, 1, 1) && job.progress == 0, "no retroactive credit");
				if (o.goal == Goal::Featured)
					Check(!job.Sale(110, Category::Food, 20, 200) && !job.progress, "wrong category");
				Check(job.Sale(112, o.goods, 1, 2) == 0 && job.progress == (o.goal == Goal::Revenue ? 2 : 1), "partial sale");
				std::vector<std::uint8_t> bytes;
				const Job& saved = job;
				Job::Fields(saved, [&](const auto& value) {
					auto* begin = reinterpret_cast<const std::uint8_t*>(&value);
					bytes.insert(bytes.end(), begin, begin + sizeof(value));
					return true;
				});
				std::size_t offset = 0;
				auto read = [&](auto& value) {
					if (offset + sizeof(value) > bytes.size()) return false;
					std::memcpy(&value, bytes.data()+offset, sizeof(value));
					offset += sizeof(value);
					return true;
				};
				Job restored;
				Check(Job::Fields(restored,read) && offset == bytes.size() && restored.Valid() &&
					restored.offer == o && restored.due == 172 && restored.progress == job.progress, "job round trip");
				bytes.pop_back();
				offset = 0;
				Job truncated;
				Check(!Job::Fields(truncated,read), "truncated job");
				Check(restored.Sale(171, o.goods, 1000, 10000) == o.reward, "late sale succeeds");
				Check(!restored.Sale(171, o.goods, 1000, 10000) && restored.bonuses == o.reward &&
					restored.completed == 1 && restored.Valid(), "no duplicate award");
				Check(!restored.Start(o,194) && restored.Start(o,195), "24h cooldown");
				Check(!job.Sale(172, o.goods, 100, 10000) && job.Expire(172) && !job.Expire(173) &&
					job.missed == 1 && job.Start(o,173), "expiry and retry");
			}
		}
		Job bad;
		Check(!bad.Start({Goal::Revenue,Category::Food,1,9999},100), "forged reward");
		Check(!Notice{static_cast<Goal>(8),Category::Food,10,0}.Valid() &&
			!Notice{Goal::Featured,Category::kCount,10,0}.Valid() &&
			!Notice{Goal::Volume,Category::Food,10,10}.Valid(), "invalid party notice");
		Town town;
		for (int i=0;i<10;++i) town.Success();
		Check(town.Valid() && town.Demand(true)==200 && town.Demand(false)==125, "prosperity cap");
		for (int i=0;i<30;++i) town.Midnight();
		Check(town.prosperity==0 && town.Demand(false)==100, "prosperity decay");
		Stake stake;
		Check(stake.Buy(22) && !stake.Buy(23) && stake.Valid(), "one stake per industry");
		Check(!stake.Credit(189, 80) && stake.Credit(190, 80) && !stake.Credit(190, 80), "weekly accrual");
		Check(stake.Collect(false)==80 && !stake.Collect(false), "no double withdrawal");
		Check(stake.Credit(358, 90) && stake.Collect(true)==1890 && !stake.Collect(true) && stake.Valid(), "dividends at sale");
		Check(stake.Buy(1000) && !stake.Credit(1001,90) && stake.Credit(2000,90) && stake.due>2000 &&
			stake.balance==90, "catch-up with capped gap");
		Check(Dividend(10000,0,false)==80 && Dividend(10000,25,true)==160 &&
			Dividend(0,0,false)==0 && Dividend(20000,25,true)==240, "dividend rates");
	}
}

static void TestRivals()
{
	using namespace ECO;
	using namespace ECO::Rivals;
	Book book;
	Check(book.Valid() && !book.Start(none,1),"empty and invalid rival");
	for (unsigned i=0;i<none;++i) {
		auto& branch=book.branches[i];
		const auto city=City(i);
		const auto goods=firms[i].goods;
		const auto away=city==Hold::Whiterun?Hold::Rift:Hold::Whiterun;
		auto other=goods==Category::Misc?Category::Food:Category::Misc;
		Check(book.Start(i,100) && !book.Start(i,101),"one challenge");
		Check(!book.Sale(100,city,goods,-1) && !book.points,"no negative sales");
		Check(!book.Sale(101,away,other,100) && book.points==100,"export sales");
		Check(!book.Sale(102,city,other,100) && book.points==300,"local boost");
		Check(!book.Sale(102,away,goods,150) && book.points==600,"specialty boost");
		Check(!book.Quote(i,Share::Partner,102),"no early shares");
		Check(book.Sale(103,city,goods,800) && book.points==goal,"local specialty");
		Check(book.Quote(i,Share::Owner,103)==firms[i].price,"standard price");
		Check(!book.Sale(104,city,goods,INT32_MAX) && book.points==cap,"cap influence and notify once");
		Check(!book.Sign(i,Share::Owner,104,firms[i].price),"reject stale price");
		Check(!book.Quote(i,Share::Owner,book.deadline) && book.Expire(book.deadline),"deadline exclusive");
		Check(book.Start(i,500) && book.Sale(500,city,goods,2000),"retry");
		const auto cost=book.Quote(i,Share::Partner,501);
		Check(cost==firms[i].price*24/100 && book.Sign(i,Share::Partner,501,cost),"discounted stake");
		Check(book.target==none && !book.Start(i,502) && book.Valid(),"partner is persistent");
		Check(!branch.Credit(501,1) && branch.Credit(501+week,branch.Payout(i,0,false,10000,0)),"first week");
		Check(branch.balance==firms[i].weekly/4 && !branch.Credit(501+week,9),"no duplicate payment");
		Check(book.Start((i+1)%none,800)==(i+1<none),"parallel negotiation");
		const int rest=book.Quote(i,Share::Owner,800);
		Check(rest==firms[i].price*7/10 && book.Sign(i,Share::Owner,800,rest),"purchase remainder");
		Check(!book.Sign(i,Share::Owner,800,rest) && book.target==(i+1<none?i+1:none),"preserve other challenge");
		book.Clear();
		Check(branch.Collect()==firms[i].weekly/4 && !branch.Collect(),"collect once");
		Check(branch.Manage(Policy::Speculate,800) && !branch.Manage(Policy::Network,801),"policy locked until next payment");
		Check(!branch.Payout(i,25,true,12500,0) && branch.Payout(i,25,true,12500,1)>firms[i].weekly,"risk reward");
		Check(branch.Credit(840,0) && branch.Manage(Policy::Network,841),"new cycle unlocks management");
		Check(branch.Payout(i,0,false,10000,1)==firms[i].weekly/2,"network cost");
		Check(book.DemandBonus(city)==20*(1+int(i%2)),"local demand only");
		branch.balance=vault-5;
		Check(branch.Credit(9000,100) && branch.balance==vault && branch.last==5 && branch.due>9000,"cap and skipped periods");
		Check(book.Valid(),"complete valid book");
	}
	Book bad;
	bad.target=999;
	Check(!bad.Valid(),"invalid city");
	bad.Clear();
	bad.branches[3].policy=Policy::Speculate;
	Check(!bad.Valid(),"independent management");
	Book direct;
	Check(direct.Start(0,100) && direct.Sale(101,Hold::Whiterun,Category::Misc,2000) &&
		direct.Sign(0,Share::Owner,102,8000) && direct.DemandBonus(Hold::Whiterun)==5,"direct buyout");
}

static void TestEnterprise()
{
	using namespace ECO;
	using namespace ECO::Enterprise;
	for (unsigned i=0;i<slots;++i) {
		Check(Chest(i)!=0 && Chest(i)!=0x820,"stock isolated from party preview");
		for (unsigned j=0;j<i;++j) Check(Chest(i)!=Chest(j),"unique chest");
	}
	Check(!Chest(slots) && Chest(0)==0x810 && Chest(7)==0x817 && Chest(17)==0x839,"stable stock room IDs");
	for (int stock=0;stock<=25;++stock) for (int available=0;available<=35;++available) {
		const int moved=Load(available,stock,true);
		Check(moved>=0 && moved<=10 && (!moved || (available-moved>=5 && stock+moved<=20)) &&
			!Load(available,stock,false),"delivery capacity, reserve and cap");
	}
	Check(Load(50,0,true)==10 && Load(13,0,true)==8 && Load(100,19,true)==1,"shipment size");
	Check(Fee(Hold::Rift,Hold::Rift)==5 && Fee(Hold::Rift,Hold::Reach)==20,"freight");
	Order r{4,Category::Food,50};
	Check(r.Valid(),"open order");
	r.Finish(50,Report::Delivered,10);
	Check(r.Valid() && r.due==74 && r.last==10,"delivery cadence");
	r.Finish(75,Report::Funds);
	Check(r.Valid() && r.due==99 && !r.last,"failed delivery retries");
	r.status=static_cast<Report>(77);
	Check(!r.Valid(),"reject unknown status");
	Reach network;
	Check(network.Step()==10,"start network");
	network.Include(Hold::Whiterun,5,false);
	Check(network.Step()==20,"first branch");
	network.Include(Hold::Whiterun,995,false);
	Check(network.Step()==30 && network.Cities()==1 && !network.Bonus(),"same city");
	network.upgrades=1;
	Check(network.Step()==40,"improved branch");
	network.Include(Hold::Eastmarch,1000,false);
	Check(network.Step()==50 && network.Bonus()==10,"regional network");
	network.Include(Hold::Rift,8000,false);
	Check(network.Step()==60,"network revenue");
	network.Include(Hold::Haafingar,0,false);
	network.Include(Hold::Reach,0,false);
	Check(network.Step()==100 && network.Bonus()==20,"five city network");
	for (unsigned i=0;i<Rivals::none;++i) {
		Check(House(Rivals::City(i),1+i%2)==i,"branch venue mapping");
		Rivals::Book b;
		auto& c=b.competition[i];
		Check(!c.Compete(1,2700),"pressure accumulates");
		c.Midnight(24);
		Check(c.pressure==2600 && c.Compete(25,400) && !c.Compete(26,3000),"cooling and receivership");
		Check(b.DistressedCount(Rivals::City(i),26)==1 && !b.DistressedCount(Rivals::City(i),193),"end time");
		Check(b.Start(i,25) && b.Sale(25,Rivals::City(i),Rivals::firms[i].goods,2000),"influence window");
		const auto quote=b.Quote(i,Rivals::Share::Owner,26);
		Check(quote==Rivals::firms[i].price*7/10 && !b.Sign(i,Rivals::Share::Owner,193,quote),"discount and stale offers");
		Check(b.Sign(i,Rivals::Share::Owner,30,quote) && !c.until && b.Valid(),"purchase restores house");
	}
}

int main()
{
	TestEnterprise();
	TestRivals();
	TestGuild();
	using namespace ECO::Sites;
	for (const auto* name : {"commontable01.nif", "commontablesquare02.nif", "nobletable.nif", "farmtable03.nif"})
		Check(TableModel(name), "plain table model accepted");
	for (const auto* name : {"", ".nif", "commontable01.dds", "commontablebroken01.nif", "alchemytable.nif", "commontable01.nif.bak"})
		Check(!TableModel(name), "reject unrelated table assets");
	Check(ModelScale(true,true,-32,-18,0,32,18,65)==1.f, "normal table fits unchanged");
	Check(!ModelScale(false,true,-32,-18,0,32,18,65), "no outdoor table in a till slot");
	Check(!ModelScale(true,true,-150,-80,0,150,80,65), "avoid toy sized table");
	Check(!ModelScale(true,false,3,4,0,3,7,10), "ignore malformed bounds");
	for (int x : {18,32,44,55,72,90}) for (int y : {15,20,28,40,58}) {
		const float scale = ModelScale(true,true,-x,-y,-3,x-5,y,68);
		Check(!scale || (x*scale<=34.001f && y*scale<=18.001f && 71*scale>=34.f &&
			71*scale<=81.001f && scale<=1.f), "table fits the footprint and remains usable");
	}
	for (const auto& bay : bays) {
		const float span=std::hypot(bay.side,bay.forward);
		Check(InReach(true,span,span) && std::abs(bay.side)>120.f,"stand remains near door outside entry lane");
		for (float angle : {0.f,1.3f,3.8f}) {
			auto point = Offset({70,100,0},angle,bay.side,bay.forward);
			Check(std::abs(std::hypot(point.x-70,point.y-100)-span)<.01f,"bay rotates with local street");
		}
	}
	for (float d : reaches) Check(InReach(false,d,0),"cashbox placement depth");
	Check(!InReach(true,55,222) && !InReach(true,260,90) && !InReach(true,450,255),"reject player overlap and doorway");
	Check(Support(true,-12,-8) && !Support(true,-15,-9) && !Support(true,65,66),"stand support");
	Check(Support(false,68,69) && !Support(false,0,0) && !Support(false,68,70) && !Support(false,109,110),"till must rest on table");
	Check(!Support(false,68,67) && !Support(true,3,-1),"invalid sample range");

	for (unsigned i=0; i<markets.size(); ++i) {
		for (unsigned j=0; j<2; ++j) {
			const auto& place = markets[i][j];
			Check(!place.keeper.empty() && !place.pitch.empty(), "each venue has a keeper and frontage");
			Check(Available(i,j,0x1A6F5,42), "no ground survey needed for existing premises");
			Check(!Available(i,j,0,42) && !Available(i,j,1,0), "need exterior and destination");
		}
		Check(markets[i][0].key != markets[i][1].key, "two distinct market landmarks");
		for (unsigned j=0; j<plots.size(); ++j) {
			auto plot = plots[j];
			Check(Valid(0,j) && Valid(1,j) && !Valid(2,j), "market plot index");
			auto point = Offset({100,200,30},0,plot.side,plot.forward);
			Check(point.x == 100+plot.side && point.y == 200+plot.forward && point.z==30, "fixed landmark offsets");
			Check(std::abs(plot.side)>=350 && plot.forward>=300, "door clearance");
			auto turned = Offset({0,0,0},1.57079633f,plot.side,plot.forward);
			Check(std::abs(turned.x-plot.forward)<0.01f && std::abs(turned.y+plot.side)<0.01f, "rotated market");
		}
	}
	Check(!Available(5,0,5,6) && !Available(0,2,5,6), "unsupported venue");
	Check(AtVenue(true,true,false,5,6,450) && !AtVenue(true,true,false,5,6,451), "frontage distance");
	Check(!AtVenue(true,false,false,5,6,1) && !AtVenue(true,true,true,6,6,1), "pitch only in correct exterior");
	Check(AtVenue(false,false,true,6,6,-1) && !AtVenue(false,false,true,5,6,0), "sign or stock only in exact interior");
	Check(!AtVenue(false,true,false,6,6,1) && !AtVenue(false,false,true,0,0,1), "no door or missing cell access");
	Check(Occupied(false,15,15,false) && !Occupied(false,15,15,true) && !Occupied(false,15,11,false), "separate pitch and shop rights");
	Check(!Valid(0,6) && Level(50,55,false) && !Level(50,56,false), "cart slope limits");
	Check(Level(-100,-90,true) && !Level(0,11,true) && !Level(1,0,true), "building slope limits");
	Check(Inside(0,0,9,0) && !Inside(153,0,9,0) && !Inside(0,0,220,0), "counter indoors");
	Check(!Inside(148,0,9,1.57079633f) && Inside(0,148,9,1.57079633f), "turned shop entrance");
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
