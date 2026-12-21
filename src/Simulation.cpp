#include "Simulation.h"
#include "Version.h"

#include "Coop.h"
#include "Notify.h"
#include "Settings.h"
#include "Shops.h"
#include "State.h"

namespace ECO::Simulation
{
	namespace
	{
		std::atomic<bool> g_inGame{ false };

		constexpr std::uint32_t kOpeningHour = 6;    // markets open 06:00
		constexpr std::uint32_t kClosingHour = 22;   // and close 22:00
		constexpr float         kOpenHours = static_cast<float>(kClosingHour - kOpeningHour);
		constexpr std::uint32_t kMaxCatchUpHours = 24 * 60;  // a longer gap only simulates the last 60 days

		// Stand-in for the town's vanilla merchants until they get their own simulation
		// (phase 3): how strongly they compete for each category's customers.
		constexpr float kTownMerchants = 4.0f;

		// Salt values so each kind of roll draws its own random numbers.
		constexpr std::uint64_t kSaltRobbery = 0x5201;
		constexpr std::uint64_t kSaltPick = 0x5202;
		constexpr std::uint64_t kSaltQuantity = 0x5203;

		std::uint32_t CustomersPerDay(const Shop& a_shop)
		{
			switch (a_shop.tier) {
			case Tier::Stall:
				return 6;
			case Tier::Storefront:
				return 15;
			default:
				return a_shop.property.Customers(a_shop.debt);
			}
		}

		float SizeFactor(const Shop& a_shop)
		{
			switch (a_shop.tier) {
			case Tier::Stall:
				return 0.5f;
			case Tier::Storefront:
				return 1.0f;
			default:
				return 1.5f;
			}
		}

		float WeeklyFee(const Shop& a_shop)
		{
			if (a_shop.tier == Tier::ShopBuilding) return static_cast<float>(a_shop.property.Wages());
			return a_shop.tier == Tier::Stall ? static_cast<float>(Shops::kStallWeeklyFee) : 100.0f;
		}

		// How strongly a shop pulls customers (design doc: NPC sales).
		float Attractiveness(const Shop& a_shop, bool a_tending)
		{
			const float reputation = 0.6f + 0.8f * std::clamp(a_shop.reputation, 0.0f, 100.0f) / 100.0f;
			const float price = 100.0f / static_cast<float>(std::max(a_shop.markupPercent, 1));
			const float tending = a_tending ? 3.0f : (a_shop.tier == Tier::Stall ? 0.5f : 1.0f);
			const float draw = a_shop.tier == Tier::ShopBuilding ? a_shop.property.Draw(a_tending, a_shop.debt) : 1.0f;
			return draw * reputation * price * price * SizeFactor(a_shop) * tending;
		}

		// 10% on the first 2,000 gold a week, 15% on the next 3,000, 20% above 5,000.
		std::int32_t WeeklyTax(std::int32_t a_sales)
		{
			const double s = std::max(a_sales, 0);
			const double tax = 0.10 * std::min(s, 2000.0) + 0.15 * std::clamp(s - 2000.0, 0.0, 3000.0) + 0.20 * std::max(s - 5000.0, 0.0);
			return static_cast<std::int32_t>(std::lround(tax));
		}

		void AddXP(std::int32_t a_gold)
		{
			auto&      state = State::Get();
			const auto before = state.CurrentRank().level;
			state.xpProgress += a_gold;
			state.xp += state.xpProgress / 10;  // 1 XP per 10 gold sold
			state.xpProgress %= 10;
			const auto& rank = state.CurrentRank();
			if (rank.level > before) {
				Notify(std::format("Merchant rank {} reached: {}", rank.level, rank.title));
			}
		}

		void AddReputation(Shop& a_shop, float a_delta)
		{
			a_shop.reputation = std::clamp(a_shop.reputation + a_delta, 0.0f, 100.0f);
		}

		void Sell(Shop& a_shop, std::uint32_t a_hour, bool a_tending)
		{
			auto&      state = State::Get();
			const auto perDay = CustomersPerDay(a_shop);
			if (a_shop.customersToday >= perDay || Shops::StockEditing(a_shop.id)) {
				return;
			}
			auto stock = Shops::ReadStock(a_shop);
			if (Shops::StockCount(stock) == 0) {
				return;
			}

			const float mine = Attractiveness(a_shop, a_tending);
			float       rivals = kTownMerchants - 0.5f * state.rivals.DistressedCount(a_shop.hold,a_hour);
			for (const auto& other : state.shops) {
				if (other.id != a_shop.id && other.hold == a_shop.hold) {
					rivals += Attractiveness(other, false);
				}
			}
			const float share = mine / (mine + rivals);
			const float income = static_cast<float>(Settings::Get().incomePercent) / 100.0f;

			const int networkBonus=a_shop.branch ? state.Network().Bonus() : 0;
			for (std::size_t c = 0; c < kCategoryCount; ++c) {
				auto& items = stock[c];
				if (items.empty()) {
					continue;
				}
				const auto category = static_cast<Category>(c);
				const auto featured = Contracts::Event(a_shop.hold, a_hour).Wants(category);
				const auto demand = state.TownFor(a_shop.hold).Demand(featured) + state.rivals.DemandBonus(a_shop.hold) + networkBonus;
				const double mean = CustomerPool(a_shop.hold, category) / kOpenHours * share * income * demand / 100.0;
				const std::uint64_t key = (static_cast<std::uint64_t>(a_shop.id) << 8) | c;
				const int buyers = Poisson(mean, state.seed, a_hour, key);

				for (int b = 0; b < buyers && a_shop.customersToday < perDay; ++b) {
					std::int32_t total = 0;
					for (const auto& item : items) {
						total += item.count;
					}
					if (total <= 0) {
						break;
					}
					// Pick a stack, weighted by how many are in it.
					auto pick = static_cast<std::int32_t>(Roll(state.seed, a_hour, key, kSaltPick + 16ull * b) * total);
					auto it = items.begin();
					for (; it != items.end(); ++it) {
						if (pick < it->count) {
							break;
						}
						pick -= it->count;
					}
					if (it == items.end()) {
						it = std::prev(items.end());
					}
					// Cheap things sell a few at a time.
					const double q = Roll(state.seed, a_hour, key, kSaltQuantity + 16ull * b);
					std::int32_t quantity = it->value <= 5 ? 1 + static_cast<std::int32_t>(q * 5) :
					                        it->value <= 20 ? 1 + static_cast<std::int32_t>(q * 2) : 1;
					quantity = std::clamp(quantity, 1, it->count);
					const auto price = ShopPrice(a_shop, static_cast<Category>(c), it->value) * quantity;

					Shops::RemoveFromStock(a_shop, it->object, quantity);
					it->count -= quantity;
					const std::string name = it->name;
					if (it->count <= 0) {
						items.erase(it);
					}

					a_shop.customersToday += 1;
					const auto what = quantity > 1 ? std::format("{} x{}", name, quantity) : name;
					RecordSale(a_shop, price, a_hour, std::format("Sold {}", what));
					RecordMarketSale(a_shop, category, quantity, price, a_hour);
					Coop::MarkDirty(a_shop.uid);
					if (a_tending && Settings::Get().saleNotifications) {
						Notify(std::format("Sold {} for {} gold", what, GoldText(price)));
					} else {
						a_shop.awaySales += price;
						a_shop.awayItems += quantity;
					}
				}
			}
		}

		void NewDay(Shop& a_shop, std::uint32_t a_day)
		{
			auto& state = State::Get();
			a_shop.customersToday = 0;

			// Robbery: a till over 1,000 gold has a 2% chance a day of losing a quarter.
			if (!a_shop.property.Has(Merchant::Vault) && Settings::Get().robberies && a_shop.till > 1000 && Roll(state.seed, a_day, a_shop.id, kSaltRobbery) < 0.02) {
				const auto lost = a_shop.till / 4;
				a_shop.till -= lost;
				state.AddLedger(a_day * 24, a_shop.id, -lost, "Thieves robbed the till");
				Notify(std::format("Thieves robbed your {} of {} gold", ShopTitle(a_shop), GoldText(lost)));
			}

			if (a_shop.markupPercent > 150) {
				AddReputation(a_shop, -1.0f);
			}
			if (Shops::StockCount(Shops::ReadStock(a_shop)) == 0) {
				if (++a_shop.emptyDays >= 3) {
					a_shop.emptyDays = 0;
					AddReputation(a_shop, -2.0f);
				}
			} else {
				a_shop.emptyDays = 0;
			}
		}

		void WeeklyBill(Shop& a_shop, std::uint32_t a_day)
		{
			if (a_day <= a_shop.openedDay) {
				return;  // opened today: the first bill comes next week
			}
			auto&      state = State::Get();
			const auto tax = WeeklyTax(a_shop.weekSales);
			const auto fee = static_cast<std::int32_t>(WeeklyFee(a_shop));
			a_shop.property.lastSales = a_shop.weekSales;
			a_shop.property.lastCharges = tax + fee;
			const auto bill = tax + fee + a_shop.debt;
			const auto paid = std::min(bill, std::max(a_shop.till, 0));
			a_shop.till -= paid;
			a_shop.debt = bill - paid;

			std::string text = std::format("Weekly bill: {} gold tax on {} gold of sales", GoldText(tax), GoldText(a_shop.weekSales));
			if (fee > 0) {
				text += std::format(", {} gold {}", fee, a_shop.tier == Tier::ShopBuilding ? "wages" : (a_shop.tier == Tier::Storefront ? "rent" : "permit fee"));
			}
			state.AddLedger(a_day * 24, a_shop.id, -paid, text);
			if (a_shop.debt > 0) {
				Notify(std::format("Your {} couldn't cover its weekly bill and owes {} gold", ShopTitle(a_shop), GoldText(a_shop.debt)));
			} else if (a_shop.weekSales > 0) {
				Notify(std::format("{}: sold {} gold this week, paid {} gold in tax and fees", ShopTitle(a_shop), GoldText(a_shop.weekSales), GoldText(tax + fee)));
			}
			a_shop.weekSales = 0;
		}

		void Deliver(std::uint32_t hour)
		{
			auto& state = State::Get();
			auto& trip = state.trip;
			if (!trip.due || trip.due > hour) return;
			auto* shop = state.OwnedShop();
			if (!shop) return;
			const bool lost = !trip.guarded && Roll(state.seed, trip.due, shop->id, 0xCA70) < 0.10;
			const int paid = trip.Arrive(hour, lost);
			// Return principal to the till without counting it as taxable sales or XP.
			const int gain = std::max(0, paid - trip.cost);
			shop->till += paid;
			shop->weekSales += gain;
			shop->lifetimeSales += gain;
			AddXP(gain);
			if (Settings::Get().regionalPrices && state.market.Trade(trip.destination, trip.goods,
				lost ? Caravan::units / 2 : Caravan::units)) Coop::MarkMarketDirty();
			const auto note = std::format("{} caravan to {}. Margin {:+} gold",
				lost ? "Raided" : "Delivered", CityName(trip.destination), paid - trip.cost);
			state.AddLedger(hour, shop->id, paid, note);
			Notify(std::format("{}. {} gold in your shop till.", note, paid));
		}

		void RunHour(std::uint32_t a_hour, bool a_canTend)
		{
			auto&      state = State::Get();
			Deliver(a_hour);
			const auto hourOfDay = a_hour % 24;
			const auto day = a_hour / 24;
			// Global per-save market tick, not once per shop (including days with no shops).
			if (hourOfDay == 0) {
				for (auto& town : state.towns) town.Midnight();
				for (auto& firm : state.rivals.competition) firm.Midnight(a_hour);
			}
			if (state.rivals.Expire(a_hour)) {
				state.rivalDoor=state.rivalCell=0;
				Notify("Your rival kept the market. Start another challenge under Trade > Rival houses.");
			}
			for (unsigned i=0; i<Rivals::none; ++i) {
				auto& b=state.rivals.branches[i];
				if (!b.due || a_hour<b.due) continue;
				const auto hold=Rivals::City(i);
				const auto goods=Rivals::firms[i].goods;
				const int rate=Settings::Get().regionalPrices ? Coop::MarketRate(hold,goods) : Market::kNormal;
				const auto roll=Roll(state.seed,b.due,i,0xF113) < 0.25 ? 0u : 1u;
				const int amount=b.Payout(i,state.TownFor(hold).prosperity,Contracts::Event(hold,a_hour).Wants(goods),rate,roll);
				if (b.Credit(a_hour,amount)) {
					const auto name=Sites::markets[i/2][i%2].name;
					state.AddLedger(a_hour,0,0,std::format("{}: {} gold credited to branch",name,b.last));
					if (b.balance==Rivals::vault) Notify(std::format("{} vault full. Collect profits under Rival houses.",name));
				}
			}
			for (unsigned i = 0; i < state.stakes.size(); ++i) {
				auto& stake = state.stakes[i];
				if (!stake.due || a_hour < stake.due) continue;
				if (stake.Credit(a_hour, EstimateDividend(i, a_hour))) {
					state.AddLedger(a_hour, 0, 0, std::format("{} dividend available: {} gold", Contracts::industries[i].name, stake.last));
				}
			}
			if (hourOfDay == 0 && state.market.Decay()) {
				Coop::MarkMarketDirty();
			}
			// Deliver before any counter sells, regardless of vector order.
			for (auto& shop:state.shops) if (shop.branch && shop.order.source) Shops::Supply(shop,a_hour);
			for (auto& shop : state.shops) {
				if (shop.job.Expire(a_hour)) {
					state.AddLedger(a_hour, shop.id, 0, "Contract expired");
					Coop::MarkDirty(shop.uid);
					Notify(std::format("{} contract expired. New offers under F10.", ShopTitle(shop)));
				}
				if (hourOfDay == 0) {
					NewDay(shop, day);
					if (shop.tier != Tier::Stall ? (day>shop.openedDay && (day-shop.openedDay)%7==0) : day%7==0) {
						WeeklyBill(shop, day);
					}
				}
				if (hourOfDay >= kOpeningHour && hourOfDay < kClosingHour) {
					Sell(shop, a_hour, a_canTend && Shops::IsTending(shop));
				}
			}
		}

		void ShowAwaySales()
		{
			for (auto& shop : State::Get().shops) {
				if (shop.awayItems > 0) {
					Notify(std::format("Your {} sold {} item{} for {} gold while you were away", ShopTitle(shop), shop.awayItems,
						shop.awayItems == 1 ? "" : "s", GoldText(shop.awaySales)));
				}
				shop.awayItems = 0;
				shop.awaySales = 0;
			}
		}
	}

	int EstimateDividend(unsigned index, std::uint32_t hour)
	{
		if (index >= Contracts::industries.size()) return 0;
		const auto hold = static_cast<Hold>(index);
		const auto category = Contracts::industries[index].goods;
		const auto rate = Settings::Get().regionalPrices ? Coop::MarketRate(hold, category) : Market::kNormal;
		return Contracts::Dividend(rate, State::Get().TownFor(hold).prosperity, Contracts::Event(hold, hour).Wants(category));
	}

	void RecordSale(Shop& a_shop, std::int32_t a_gold, std::uint32_t a_hour, std::string a_ledgerText)
	{
		a_shop.till += a_gold;
		a_shop.weekSales += a_gold;
		a_shop.lifetimeSales += a_gold;
		a_shop.repProgress += a_gold;
		while (a_shop.repProgress >= 500) {  // +1 reputation per 500 gold sold
			a_shop.repProgress -= 500;
			AddReputation(a_shop, 1.0f);
		}
		AddXP(a_gold);
		State::Get().AddLedger(a_hour, a_shop.id, a_gold, std::move(a_ledgerText));
	}

	void RecordMarketSale(Shop& a_shop, Category a_category, std::int32_t a_count, std::int32_t gold, std::uint32_t hour)
	{
		auto& state = State::Get();
		for (unsigned i=0; a_count>0 && i<Rivals::none; ++i) {
			if (Rivals::City(i)!=a_shop.hold || Rivals::firms[i].goods!=a_category ||
				state.rivals.branches[i].share!=Rivals::Share::Independent) continue;
			if (state.rivals.competition[i].Compete(hour,gold)) {
				const auto text=std::format("{} in receivership for seven days. Initial offers 10% cheaper.",Sites::markets[i/2][i%2].name);
				state.AddLedger(hour,0,0,text);
				Notify(text);
			}
		}
		if (a_count>0 && state.rivals.Sale(hour,a_shop.hold,a_category,gold)) {
			const auto i=state.rivals.target;
			const auto& place=Sites::markets[i/2][i%2];
			Notify(std::format("{} will negotiate. Visit {} inside before the deadline.",place.keeper,place.name));
			state.AddLedger(hour,0,0,std::format("{} will discuss a buyout",place.name));
		}
		const int reward = a_shop.job.Sale(hour, a_category, a_count, gold);
		if (reward > 0) {
			// A guild grant is separate from sales and therefore never feeds another contract.
			a_shop.till += reward;
			AddXP(reward);
			AddReputation(a_shop, 2.0f);
			state.TownFor(a_shop.hold).Success();
			state.AddLedger(hour, a_shop.id, reward, "Merchant contract completed");
			Notify(std::format("{} contract: +{} gold in till, +{} XP, +2 reputation.", ShopTitle(a_shop), reward, reward / 10));
		}
		if (a_count <= 0 || !Settings::Get().regionalPrices ||
			!state.market.Trade(a_shop.hold, a_category, a_count)) {
			return;
		}
		// Publish only our own supply contribution; peers combine snapshots without
		// re-applying each other's sales.
		Coop::MarkMarketDirty();
	}

	std::uint32_t CurrentHour()
	{
		auto* calendar = RE::Calendar::GetSingleton();
		const float hours = calendar ? calendar->GetHoursPassed() : 0.0f;
		return (hours > 0.0f ? static_cast<std::uint32_t>(std::floor(hours)) : 0u) + State::Get().extraDays*24u;
	}

	// Skyrim "set" globals are one-shot requests. Consume only on the game thread.
	static void Commands()
	{
		auto* data=RE::TESDataHandler::GetSingleton();
		if (!data) return;
		auto& state=State::Get();
		for (int i=0;i<4;++i) {
			auto* g=data->LookupForm<RE::TESGlobal>(0x821+i,kPluginFile);
			if (!g || g->value==-1.0f) continue;
			auto raw=g->value;
			g->value=-1.0f;
			if (!Trader::Valid(i,raw)) { Notify("Invalid Trade Empire command value"); continue; }
			auto v=static_cast<int>(raw);
			if (i==0) {
				state.xp=v;
				state.xpProgress=0;
				Notify(std::format("Trade Empire: {} XP, {}",v,state.CurrentRank().title));
			} else if (i==1) {
				for (auto& s : state.shops) {
					s.reputation=static_cast<float>(v);
					s.repProgress=0;
					Coop::MarkDirty(s.uid);
				}
				Notify(std::format("Reputation set to {} for {} owned shops",v,state.shops.size()));
			} else if (i==2) {
				if (state.extraDays+v>100000 || std::ranges::any_of(state.shops,[](const Shop& s){ return Shops::StockEditing(s.id); })) {
					Notify("Can't advance the business clock right now");
					continue;
				}
				state.extraDays+=v;
				Notify(std::format("Simulating {} additional business days",v));
			} else {
				state.bypassStorefront = v >= 2;
				state.bypassDeed = v == 3;
				Notify(state.bypassDeed ? "Lease and deed milestones bypassed. Costs and debt still apply." : state.bypassStorefront ? "Storefront milestones bypassed. License and rent still required." : "Normal storefront milestones restored");
			}
		}
	}

	void Tick()
	{
		if (!g_inGame) {
			return;
		}
		static auto lastSettingsCheck = std::chrono::steady_clock::now();
		if (const auto now = std::chrono::steady_clock::now(); now - lastSettingsCheck > std::chrono::seconds(2)) {
			lastSettingsCheck = now;
			if (Settings::Get().ReloadIfChanged()) {
				for (const auto& shop : State::Get().shops) {
					Coop::MarkDirty(shop.uid);
				}
			}
		}

		auto* ui = RE::UI::GetSingleton();
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!ui || ui->GameIsPaused() || !player || !player->Is3DLoaded()) {
			return;
		}

		Coop::Tick();
		Shops::GuideTick();

		auto&      state = State::Get();
		auto now = CurrentHour();
		if (!state.started || now < state.lastHour) {
			// New game, first load with the mod, or a save from before the clock was set.
			state.started = true;
			state.lastHour = now;
		}
		Commands();
		now = CurrentHour();

		// Coming back to a shop shows what it sold while you were gone.
		static std::set<std::uint32_t> tendingBefore;
		for (auto& shop : state.shops) {
			const bool tending = Shops::IsTending(shop);
			if (tending && !tendingBefore.contains(shop.id) && shop.awayItems > 0) {
				Notify(std::format("While you were away your {} sold {} item{} for {} gold", ShopTitle(shop), shop.awayItems,
					shop.awayItems == 1 ? "" : "s", GoldText(shop.awaySales)));
				shop.awayItems = 0;
				shop.awaySales = 0;
			}
			if (tending) {
				tendingBefore.insert(shop.id);
			} else {
				tendingBefore.erase(shop.id);
			}
		}

		if (now == state.lastHour) {
			return;
		}
		auto       from = state.lastHour + 1;
		const auto gap = now - state.lastHour;
		if (gap > kMaxCatchUpHours) {
			from = now - kMaxCatchUpHours + 1;
		}
		// Normal play moves one hour at a time; a bigger jump is sleeping, waiting or travel,
		// and nobody tends a shop through that.
		const bool canTend = gap == 1;
		for (auto hour = from; hour <= now; ++hour) {
			RunHour(hour, canTend);
		}
		state.lastHour = now;
		if (!canTend) {
			ShowAwaySales();
		}
	}

	void OnGameReady()
	{
		auto& state = State::Get();
		if (state.seed == 0) {
			std::random_device device;
			state.seed = (static_cast<std::uint64_t>(device()) << 32) ^ device() ^ 0xEC0ull;
		}
		g_inGame = true;
	}

	void StartTimer()
	{
		static std::once_flag once;
		std::call_once(once, []() {
			std::thread([]() {
				for (;;) {
					std::this_thread::sleep_for(std::chrono::milliseconds(500));
					if (g_inGame) {
						if (auto* tasks = SKSE::GetTaskInterface()) {
							tasks->AddTask([]() { Tick(); });
						}
					}
				}
			}).detach();
		});
	}

	void SetInGame(bool a_inGame)
	{
		g_inGame = a_inGame;
	}
}
