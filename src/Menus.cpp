#include "Menus.h"

#include "Coop.h"
#include "ItemCodec.h"
#include "Notify.h"
#include "Settings.h"
#include "Shops.h"
#include "Simulation.h"
#include "State.h"

namespace ECO::Menus
{
	namespace
	{
		class Callback final : public RE::IMessageBoxCallback
		{
		public:
			explicit Callback(std::function<void(std::uint8_t)> a_onButton) :
				_onButton(std::move(a_onButton))
			{}

			void operator()(std::uint8_t a_button) override
			{
				// Run after the message box has closed, so the next one can open.
				SKSE::GetTaskInterface()->AddTask([fn = _onButton, a_button]() { fn(a_button); });
			}

		private:
			std::function<void(std::uint8_t)> _onButton;
		};

		// Shows a message box; a_onButton gets the index of the button pressed.
		// The last button is what Esc / Tab picks.
		void Show(const std::string& a_body, const std::vector<std::string>& a_buttons, std::function<void(std::uint8_t)> a_onButton)
		{
			RE::BSTArray<RE::BSString> buttons;
			for (const auto& button : a_buttons) {
				buttons.push_back(RE::BSString(button.c_str()));
			}
			const RE::BSTSmartPointer<RE::IMessageBoxCallback> callback{ new Callback(std::move(a_onButton)) };
			// Button offset 0: the callback gets the button's index in a_buttons.
			if (!RE::MessageBoxMenu::Create(RE::BSString(a_body.c_str()), callback, 0, RE::WARNING_TYPES::kDefault,
					RE::UI_DEPTH_PRIORITY::kMessage, buttons)) {
				SKSE::log::error("Couldn't open a message box");
			}
		}

		// Keep optional buttons together with their actions. A hidden option
		// cannot shift a destructive action onto a different label.
		struct Choices {
			std::vector<std::string> labels;
			std::vector<std::function<void()>> actions;

			void Add(std::string label, std::function<void()> action)
			{
				labels.push_back(std::move(label));
				actions.push_back(std::move(action));
			}

			void Open(const std::string& body)
			{
				Show(body, labels, [handlers = std::move(actions)](std::uint8_t n) {
					if (n < handlers.size()) handlers[n]();
				});
			}
		};

		void Businesses();
		void OpenStall();
		void Trade();
		void Premises(std::uint32_t id);

		std::string RankLine()
		{
			const auto& state = State::Get();
			const auto& rank = state.CurrentRank();
			if (const auto* next = state.NextRank()) {
				return std::format("Merchant rank {}, {} ({} / {} XP)", rank.level, rank.title, GoldText(state.xp), GoldText(next->xpNeeded));
			}
			return std::format("Merchant rank {}, {} ({} XP)", rank.level, rank.title, GoldText(state.xp));
		}

		void ShowMarketHolds(bool a_secondPage = false);

		std::string NoticeText(const Contracts::Notice& n)
		{
			if (!n.Valid()) return {};
			const std::string_view label = n.goal == Contracts::Goal::Featured ? CategoryName(n.goods) :
				(n.goal == Contracts::Goal::Volume ? "Items sold" : "Sales in gold");
			return std::format("{} {}/{}", label, n.progress, n.target);
		}

		std::string Outlook(Hold hold, std::uint32_t hour)
		{
			auto event = Contracts::Event(hold, hour);
			const auto left = Contracts::duration - hour % Contracts::duration;
			auto next = Contracts::Event(hold, hour + left);
			return std::format("{} ({}h left)\n{} and {}: +75% demand\nLocal prosperity: +{}% demand\nNext: {} ({} and {})",
				event.name, left, CategoryName(event.first), CategoryName(event.second),
				State::Get().TownFor(hold).prosperity, next.name, CategoryName(next.first), CategoryName(next.second));
		}

		void Venture(unsigned index)
		{
			if (index >= Contracts::industries.size()) return;
			auto& state = State::Get();
			const auto hold = static_cast<Hold>(index);
			const auto industry = Contracts::industries[index];
			const auto& stake = state.stakes[index];
			const auto hour = Simulation::CurrentHour();
			const int estimate = Simulation::EstimateDividend(index, hour);
			auto body = std::format("{}\n{} market. Estimated payment at today's rates: {} gold.\n",
				industry.name, CategoryName(industry.goods), estimate);
			if (!stake.due) {
				body += std::format("Trader rank (250 XP) and {} license required.\nPay 2,000 gold for one stake. Weekly dividends vary with prices, prosperity and events. Resale: 1,800 gold.", CityName(hold));
				if (!state.HasLicense(hold) || state.xp < 250) {
					Show(body, {"Close"}, [](std::uint8_t){});
					return;
				}
				Show(body, {"Invest 2000", "Cancel"}, [index, hold](std::uint8_t n) {
					auto& s = State::Get();
					auto copy = s.stakes[index];
					const auto now = Simulation::CurrentHour();
					if (n || !s.HasLicense(hold) || s.xp < 250 || !copy.Buy(now)) return;
					if (!Shops::TakePlayerGold(Contracts::capital)) { Notify("You need 2,000 gold."); return; }
					s.stakes[index] = copy;
					s.AddLedger(now, 0, -Contracts::capital, std::format("Invested in {}", Contracts::industries[index].name));
					Notify("Stake purchased. Your first payment is due in seven business days.");
				});
				return;
			}
			body += std::format("Last payment: {} gold. Available: {}.\nNext payment in {}h. Selling returns 1,800 plus outstanding dividends.",
				stake.last, stake.balance, stake.due > hour ? stake.due - hour : 0u);
			Show(body, {"Collect", "Sell stake", "Close"}, [index, due = stake.due](std::uint8_t n) {
				if (n > 1) return;
				auto settle = [index, due, sell = n == 1](std::uint8_t answer) {
					auto& s = State::Get();
					auto& current = s.stakes[index];
					if (answer || current.due != due || !RE::PlayerCharacter::GetSingleton()) return;
					const int amount = current.Collect(sell);
					if (amount <= 0) { Notify("No dividends due yet."); return; }
					Shops::GivePlayerGold(amount);
					s.AddLedger(Simulation::CurrentHour(), 0, amount, std::format("{}: {}", Contracts::industries[index].name, sell ? "sold stake" : "dividends"));
					Notify(std::format("Collected {} gold.", amount));
				};
				if (n == 0) settle(0);
				else Show("Sell for 1,800 gold plus outstanding dividends? This ends the current payment cycle.", {"Sell", "Keep"}, settle);
			});
		}

		void Houses();
		void ShowLedger(std::uint32_t a_shopId, std::size_t offset = 0, bool rival = false);

		void Investments()
		{
			std::vector<std::string> buttons;
			for (unsigned i = 0; i < Contracts::industries.size(); ++i) {
				const auto& stake = State::Get().stakes[i];
				auto name = Contracts::industries[i].name;
				if (stake.due) buttons.push_back(std::format("{} ({}g)", name, stake.balance));
				else buttons.emplace_back(name);
			}
			buttons.emplace_back("Guild ledger");
			buttons.emplace_back("Back");
			Show("Local investments\nChoose a business. Amounts in brackets are ready to collect.", buttons,
				[](std::uint8_t n) { if (n == Contracts::industries.size()) ShowLedger(0); else if (n < Contracts::industries.size()) Venture(n); else Trade(); });
		}

		void Jobs(std::uint64_t uid)
		{
			auto& state = State::Get();
			auto* shop = state.FindShopByUid(uid);
			if (!shop) return;
			const auto hour = Simulation::CurrentHour();
			const auto& job = shop->job;
			auto body = std::format("{}\n{}\nCompleted: {}   Missed: {}   Earned: {}g\n", ShopTitle(*shop), Outlook(shop->hold, hour),
				job.completed, job.missed, job.bonuses);
			if (job.due || job.available > hour) {
				if (job.due) body += std::format("{}   {}h left\nReward: {} gold, {} XP and 2 reputation.", NoticeText(job.Status()),
					job.due > hour ? job.due - hour : 0u, job.offer.reward, job.offer.reward / 10);
				else body += std::format("New contracts in {} hours.", job.available - hour);
				Show(body, {"Manage shop", "Close"}, [uid](std::uint8_t n) {
					if (auto* s = State::Get().FindShopByUid(uid); !n && s) OpenShop(s->id);
				});
				return;
			}
			const auto offers = Contracts::Board(shop->hold, hour, static_cast<unsigned>(shop->tier), shop->type);
			body += "Choose a 72-hour contract. Only new sales count.";
			std::vector<std::string> buttons{
				std::format("{} x{} (+{}g)", CategoryName(offers[0].goods), offers[0].target, offers[0].reward),
				std::format("{} items (+{}g)", offers[1].target, offers[1].reward),
				std::format("{}g sales (+{}g)", offers[2].target, offers[2].reward), "Close"};
			Show(body, buttons, [uid, offers](std::uint8_t n) {
				if (n >= offers.size()) return;
				auto o = offers[n];
				auto terms = std::format("{}\nSell within 72 business hours. NPC and confirmed party sales count. Earn {} gold in the till, {} XP, 2 reputation and 4 local prosperity. No penalty for missing the deadline.",
					NoticeText({o.goal, o.goods, o.target, 0}), o.reward, o.reward / 10);
				Show(terms, {"Accept", "Cancel"}, [uid, o, n](std::uint8_t answer) {
					auto& s = State::Get();
					auto* current = s.FindShopByUid(uid);
					if (answer || !current) return;
					const auto now = Simulation::CurrentHour();
					const auto fresh = Contracts::Board(current->hold, now, static_cast<unsigned>(current->tier), current->type);
					if (fresh[n] != o || !current->job.Start(o, now)) { Notify("Contract unavailable. Check the board again."); return; }
					s.AddLedger(now, current->id, 0, "Accepted: " + NoticeText(current->job.Status()));
					Coop::MarkDirty(uid);
					Notify("Contract accepted. Check F10 > Trade > Guild contracts for progress.");
				});
			});
		}

		void Guild();
		void Empire();
		void Logistics(std::uint64_t uid);

		void ShowMarketReport(Hold a_hold, bool a_secondPage = false)
		{
			const bool enabled = Settings::Get().regionalPrices;
			std::string body = std::format("{} market report\n\n", CityName(a_hold));
			body += enabled ? "Current shop selling rates (100% = base value).\n" :
			                  "Regional pricing is disabled; all rates are 100%.\n";
			const std::size_t first = a_secondPage ? 7 : 0;
			const std::size_t last = std::min(first + 7, kCategoryCount);
			for (auto i = first; i < last; ++i) {
				const auto category = static_cast<Category>(i);
				const auto rate = enabled ? Coop::MarketRate(a_hold, category) : Market::kNormal;
				const auto pressure = enabled ? Coop::MarketPressure(a_hold, category) : 0;
				body += std::format("\n{}: {}%", CategoryName(category), (rate + 50) / 100);
				if (pressure >= 100) {
					body += std::format(" (surplus {}%)", (pressure + 50) / 100);
				} else if (pressure <= -100) {
					body += std::format(" (shortage {}%)", (-pressure + 50) / 100);
				}
			}
			body += "\n\n" + Outlook(a_hold, Simulation::CurrentHour());
			Show(body, { a_secondPage ? "Previous goods" : "More goods", "Other holds", "Close" },
				[a_hold, a_secondPage](std::uint8_t a_button) {
					if (a_button == 0) {
						ShowMarketReport(a_hold, !a_secondPage);
					} else if (a_button == 1) {
						ShowMarketHolds();
					}
				});
		}

		void ShowMarketHolds(bool a_secondPage)
		{
			const std::size_t first = a_secondPage ? 5 : 0;
			const std::size_t last = a_secondPage ? kHoldCount : 5;
			std::vector<std::string> buttons;
			for (auto i = first; i < last; ++i) {
				buttons.emplace_back(CityName(static_cast<Hold>(i)));
			}
			buttons.emplace_back(a_secondPage ? "Other cities" : "More cities");
			buttons.emplace_back("Back");
			Show("Market report\n\nChoose a hold to see current player-shop prices. Sales create local surpluses that fade over time.", buttons,
				[first, last, a_secondPage](std::uint8_t a_button) {
					const auto index = first + a_button;
					if (index < last) {
						ShowMarketReport(static_cast<Hold>(index));
					} else if (index == last) {
						ShowMarketHolds(!a_secondPage);
					} else if (index == last + 1) Trade();
				});
		}

		std::string ShopSummary(const Shop& a_shop)
		{
			const auto stock = Shops::StockCount(Shops::ReadStock(a_shop));
			std::string text = ShopTitle(a_shop) + "\n\n";
			if (a_shop.venue && Shops::IsTending(a_shop) && !Shops::Counter(a_shop))
				text += "Set up under Premises > Furniture.\n";
			text += std::format("Till: {} gold", GoldText(a_shop.till));
			if (a_shop.debt > 0) {
				text += std::format("   Owed: {} gold", GoldText(a_shop.debt));
			}
			text += std::format("\nIn stock: {} item{}", stock, stock == 1 ? "" : "s");
			text += std::format("\nSold this week: {} gold", GoldText(a_shop.weekSales));
			text += std::format("\nReputation: {}   Prices: {}% of {}", static_cast<int>(a_shop.reputation), a_shop.markupPercent,
				Settings::Get().regionalPrices ? "local rate" : "base value");
			if (a_shop.partyDiscount > 0) {
				text += std::format("\nParty discount: {}%", a_shop.partyDiscount);
			}
			if (a_shop.job.due) text += "\nContract: " + NoticeText(a_shop.job.Status());

			return text;
		}

		std::string HourText(std::uint32_t a_hour)
		{
			return std::format("Day {}, {:02}:00", a_hour / 24 + 1, a_hour % 24);
		}

		void ShowLedger(std::uint32_t a_shopId, std::size_t offset, bool rival)
		{
			const auto& state = State::Get();
			const auto* shop = State::Get().FindShop(a_shopId);
			if (!shop && a_shopId != 0) return;
			std::vector<const LedgerLine*> lines;
			for (auto it = state.ledger.rbegin(); it != state.ledger.rend(); ++it) {
				if (it->shopId == a_shopId) {
					lines.push_back(&*it);
				}
			}
			std::string text = shop ? ShopTitle(*shop) + ": sales ledger\n\n" : "Guild ledger\n\n";
			if (lines.empty()) {
				text += "Nothing yet.";
			}
			if (offset >= lines.size()) offset = 0;
			const auto end = std::min(offset + 4, lines.size());
			for (auto i = offset; i < end; ++i) {
				const auto* line = lines[i];
				text += std::format("{}   {}{}   {}\n", HourText(line->hour), line->gold >= 0 ? "+" : "", GoldText(line->gold), line->text);
			}
			if (shop) text += std::format("\nSold since opening: {} gold", GoldText(shop->lifetimeSales));
			Choices menu;
			if (end < lines.size()) menu.Add("Older", [=] { ShowLedger(a_shopId, end, rival); });
			if (offset) menu.Add("Newer", [=] { ShowLedger(a_shopId, offset - 4, rival); });
			menu.Add("Back", [=] {
				if (a_shopId) OpenShop(a_shopId);
				else if (rival) Houses();
				else Investments();
			});
			menu.Open(text);
		}

		void ShowPrices(std::uint32_t id);

		void ShowDiscount(std::uint32_t a_shopId)
		{
			const auto* shop = State::Get().FindShop(a_shopId);
			if (!shop) {
				return;
			}
			static constexpr std::array<std::int32_t, 4> kOptions{ 0, 10, 25, 50 };
			std::vector<std::string> buttons;
			for (const auto percent : kOptions) {
				buttons.push_back(std::format("{}%{}", percent, percent == shop->partyDiscount ? " (current)" : ""));
			}
			buttons.emplace_back("Back");
			const std::string body =
				"Party discount\n\n"
				"How much less party members pay when they buy from your shop in Skyrim Together. "
				"NPC customers always pay the full price.";
			Show(body, buttons, [a_shopId](std::uint8_t a_button) {
				if (a_button < kOptions.size()) {
					if (auto* s = State::Get().FindShop(a_shopId)) {
						s->partyDiscount = kOptions[a_button];
						Coop::MarkDirty(s->uid);
						Notify(std::format("Party discount set to {}%", s->partyDiscount));
					}
				}
				ShowPrices(a_shopId);
			});
		}

		void ShowPrices(std::uint32_t id)
		{
			const auto* shop = State::Get().FindShop(id);
			if (!shop) return;
			Choices menu;
			auto apply = [id](int rate) {
				if (auto* current = State::Get().FindShop(id)) {
					current->markupPercent = rate;
					Coop::MarkDirty(current->uid);
					OpenShop(id);
				}
			};
			menu.Add("Budget", [id, apply] {
				Choices rates;
				for (int rate : {80, 90}) rates.Add(std::format("{}%", rate), [=] { apply(rate); });
				rates.Add("Back", [id] { ShowPrices(id); });
				rates.Open("Budget prices\nLower prices attract more customers.");
			});
			menu.Add("Standard 100%", [=] { apply(100); });
			menu.Add("Premium", [id, apply] {
				Choices rates;
				for (int rate : {110, 125, 150, 200}) rates.Add(std::format("{}%", rate), [=] { apply(rate); });
				rates.Add("Back", [id] { ShowPrices(id); });
				rates.Open("Premium prices\nAbove 150% your reputation slowly drops.");
			});
			menu.Add("Party discount", [id] { ShowDiscount(id); });
			menu.Add("Back", [id] { OpenShop(id); });
			menu.Open(std::format("Prices\nCurrent price: {}% of {}\nParty discount: {}%",
				shop->markupPercent, Settings::Get().regionalPrices ? "local rate" : "base value", shop->partyDiscount));
		}

		void PropertyMenu(std::uint32_t id)
		{
			auto& state = State::Get();
			auto* shop = state.FindShop(id);
			if (!shop || !Shops::IsTending(*shop)) return;
			const auto uid = shop->uid;
			if (shop->tier == Tier::Storefront) {
				if (state.OwnedShop()) { Notify("You already own a shop."); return; }
				auto body = std::format("Buy this shop permanently?\nXP {}/1500   Sales {}/5000\nReputation {}/40   Debt {}\nGold {}/10000\nKeep this site and stock. All categories, no rent, 30 customers a day. Taxes continue. No resale.",
					state.xp, shop->lifetimeSales, static_cast<int>(shop->reputation), shop->debt, Shops::PlayerGold());
				if (shop->venue) body += "\nThe deed covers your business and permanent counter rights. The host retains the building.";
				if (state.bypassDeed) body += "\nDeveloper milestone override active.";
				if (!Shops::CanPurchase(*shop)) {
					Show(body, {"Back"}, [id](std::uint8_t){ OpenShop(id); });
					return;
				}
				Show(body, {"Buy deed (10000)", "Cancel"}, [id, uid](std::uint8_t n) {
					auto& s = State::Get();
					auto* current = s.FindShop(id);
					if (n || !current || current->uid != uid || !Shops::CanPurchase(*current) ||
						!Shops::IsTending(*current) || Shops::StockEditing(id)) return;
					if (!Shops::TakePlayerGold(Merchant::deed)) { Notify("You need 10,000 gold."); return; }
					current->tier = Tier::ShopBuilding;
					s.AddLedger(Simulation::CurrentHour(), id, -Merchant::deed, "Purchased shop deed");
					Coop::MarkDirty(uid);
					Notify("The shop is yours. You can now rent another storefront.");
					OpenShop(id);
				});
				return;
			}
			if (shop->tier != Tier::ShopBuilding) return;
			const auto& p = shop->property;
			auto body = std::format("Last week: {} sales, {} tax and fees, {} after charges.\n{} distinct goods, {} gold each max.\n{} customers/day. Wages {} per week.",
				p.lastSales, p.lastCharges, p.lastSales-p.lastCharges, p.Capacity(), p.Limit(), p.Customers(shop->debt), p.Wages());
			if (p.Wages() && shop->debt) body += "\nClerk paused until debt is cleared.";
			std::vector<std::string> buttons;
			for (unsigned i = 0; i < Merchant::Count; ++i) {
				if (p.Has(i)) buttons.push_back(std::format("{} (owned)", Merchant::names[i]));
				else buttons.push_back(std::format("{} ({})", Merchant::names[i], Merchant::costs[i]));
			}
			buttons.emplace_back("Back");
			Show(body, buttons, [id, uid](std::uint8_t i) {
				auto* current = State::Get().FindShop(id);
				if (!current || current->uid != uid) return;
				if (i >= Merchant::Count || current->property.Has(i)) { OpenShop(id); return; }
				Show(std::format("{}\n{}\nCost: {} gold.", Merchant::names[i], Merchant::benefits[i], Merchant::costs[i]),
					{"Confirm", "Cancel"}, [id, uid, i](std::uint8_t n) {
						auto& s = State::Get();
						auto* c = s.FindShop(id);
						if (n || !c || c->uid != uid || c->tier != Tier::ShopBuilding ||
							!Shops::IsTending(*c) || c->property.Has(i) || Shops::StockEditing(id)) return;
						if (c->debt) { Notify("Clear your debt before upgrading."); return; }
						if (!Shops::TakePlayerGold(Merchant::costs[i])) { Notify("Not enough gold."); return; }
						c->property.Install(i);
						s.AddLedger(Simulation::CurrentHour(), id, -Merchant::costs[i], std::string(Merchant::names[i]));
						PropertyMenu(id);
					});
			});
		}

		void ConfirmPackUp(std::uint32_t a_shopId)
		{
			const auto* shop=State::Get().FindShop(a_shopId);
			if (!shop) return;
			std::string body = shop->tier==Tier::Storefront ?
				"End this lease? Your stock and till are returned after debts. The 2,000 gold signing fee is not refunded." : std::format(
				"Pack up your stall?\n\nYour stock comes back to you and you collect the till. "
				"The permit is used up: a new stall costs {} gold.",
				Shops::kStallPermit);
			if (shop->job.due) body += "\nClosing cancels your active contract.";
			Show(body, { shop->tier == Tier::Stall ? "Close stall" : "End lease", "Cancel" }, [a_shopId](std::uint8_t a_button) {
				if (a_button == 0) {
					Shops::PackUp(a_shopId);
				} else {
					OpenShop(a_shopId);
				}
			});
		}

		void ChooseSite(Hold hold, Tier tier, std::optional<Trader::Type> type, std::uint64_t uid = 0, unsigned page = 0)
		{
			const auto city = static_cast<unsigned>(hold);
			if (city >= Sites::markets.size()) return;
			const auto& landmarks = Sites::markets[city];
			const auto sites = Shops::AvailableSites(hold,tier,uid);
			auto body = std::format("{} market - {}\n{} and {}\n",
				CityName(hold), tier == Tier::Stall ? "pitch permits" : "premises to let", landmarks[0].name, landmarks[1].name);
			if (sites.empty()) {
				body += "No offers here. Visit a listed entrance outdoors in this city. Already hold a deed? Try the other premises. No gold taken.";
				Show(body, {"Close"}, [](std::uint8_t){});
				return;
			}
			const unsigned first = page*4 < sites.size() ? page*4 : 0;
			const unsigned last = std::min(first+4u, static_cast<unsigned>(sites.size()));
			body += uid ? "Move free of charge. Stock, contracts and till carry over." :
				(tier == Tier::Stall ? "Share the market frontage or set out your own cart where space permits. Permit 300 gold." :
				 "Choose a host, then go inside to sign. No money changes hands until you agree.");
			std::vector<std::string> buttons;
			for (unsigned i = first; i < last; ++i) {
				const auto& site = sites[i];
				const auto& place = landmarks[site.anchor];
				if (site.cell) buttons.push_back(std::format("{} - {}",place.name,tier == Tier::Stall ? "pitch" : place.keeper));
				else buttons.push_back(std::format("{} - cart {}", place.name, Sites::plots[site.plot].name));
			}
			const bool more = sites.size() > 4;
			if (more) buttons.emplace_back(last < sites.size() ? "More sites" : "First sites");
			buttons.emplace_back("Cancel");
			Show(body, buttons, [sites, hold, tier, type, uid, first, last, more](std::uint8_t n) {
				const auto index = first+n;
				if (index == last && more) {
					ChooseSite(hold,tier,type,uid,last < sites.size() ? last/4 : 0);
					return;
				}
				if (index >= last) return;
				const auto site = sites[index];
				auto* player = RE::PlayerCharacter::GetSingleton();
				if (!player) return;
				if (site.cell) {
					const auto& place = Sites::markets[static_cast<unsigned>(hold)][site.anchor];
					const bool pitch = tier == Tier::Stall;
					auto terms = pitch ?
						std::format("{} outside {}\nThe city grants you a share of the existing market space. Choose Premises > Furniture near the entrance to set out a stand where space permits.",place.pitch,place.name) :
						std::format("A counter at {}\nYour goods and till remain separate. The host keeps the building and sets the opening hours.",place.name);
					if (pitch) {
						Shop sample;
						sample.hold = hold;
						sample.venue = static_cast<std::uint8_t>(site.anchor+1);
						sample.venueDoor = site.door;
						sample.venueCell = site.cell;
						if (!Shops::IsTending(sample)) terms += "\nStand beside the entrance to check for space before paying.";
						else {
							const auto count = Shops::FixtureSites(sample).size();
							terms += count ? std::format("\nClear stand positions now: {}.",count) :
								"\nNo stand fits right now. You can trade here through My stall.";
						}
					}
					if (uid) terms += "\nTransfer the business here without charge?";
					else if (pitch) terms += "\nPermit 300 gold. Weekly dues 25 gold plus tax.";
					else terms += std::format("\nSpeak to {} inside or use Review lease indoors. Signing costs 2,000 gold, then 100 a week plus tax.",place.keeper);
					Show(terms,{uid ? "Transfer" : (pitch ? "Buy permit" : "Inspect premises"), "Cancel"},
						[hold,type,uid,site,pitch](std::uint8_t answer) {
							if (answer) return;
							if (uid) Shops::RestoreStall(uid,site);
							else if (pitch) Shops::SetUpStall(hold,std::nullopt,site);
							else if (type) Shops::RequestLease(hold,*type,site);
						});
					return;
				}
				const auto delta = site.position - player->GetPosition();
				auto message = std::format("{} - {}\n{} units {} and {} units {} from you.\n{}",
					Sites::markets[static_cast<unsigned>(hold)][site.anchor].name, Sites::plots[site.plot].name,
					static_cast<int>(std::abs(delta.x)), delta.x >= 0 ? "east" : "west",
					static_cast<int>(std::abs(delta.y)), delta.y >= 0 ? "north" : "south",
					uid ? "Replace the old site?" : "Confirm this location?");
				Show(message, {"Confirm", "Cancel"}, [hold, type, uid, site](std::uint8_t answer) {
					if (answer) return;
					if (uid) Shops::RestoreStall(uid, site);
					else Shops::SetUpStall(hold, type, site);
				});
			});
		}

		void MoveBusiness(std::uint32_t id)
		{
			auto* shop = State::Get().FindShop(id);
			if (shop && !shop->branch) ChooseSite(shop->hold, shop->tier, shop->type, shop->uid);
		}

		// Your business from the hotkey when away, including a safe missing-stall repair.
		void ShowRemote(const Shop& a_shop)
		{
			const auto id = a_shop.id;
			std::string body = ShopSummary(a_shop);
			if (a_shop.branch) {
				const auto i=a_shop.HouseIndex();
				body+="\nVisit the branch inside. To refresh its address, stand outside the same entrance.";
				Choices menu;
				menu.Add("Ledger",[id]{ ShowLedger(id); });
				menu.Add("Supply",[uid=a_shop.uid]{ Logistics(uid); });
				menu.Add("Find door",[i]{ Notify(Shops::SurveyBranch(i)?"Branch address refreshed.":"Stand outside the original entrance."); });
				menu.Add("Back",Businesses);
				menu.Open(body);
				return;
			}
			if (!Shops::Address(a_shop) || (a_shop.venue && !a_shop.venueCell)) {
				body += "\n\nYour counter reference is missing. Restore it outdoors in the original city; stock and money are preserved.";
				Show(body, { "Choose site", "Sales ledger", "Back" }, [id](std::uint8_t button) {
					if (button == 0) MoveBusiness(id);
					else if (button == 1) ShowLedger(id);
					else if (button == 2) Businesses();
				});
			} else {
				if (a_shop.venue) {
					const auto& place = Sites::markets[static_cast<unsigned>(a_shop.hold)][a_shop.venue-1];
					body += std::format("\n\n{} {} and open the merchant menu. Transfer your agreement outdoors.",
						a_shop.tier == Tier::Stall ? "Stand outside" : "Enter", place.name);
				} else body += "\n\nVisit the stall or go inside your shop. Step outside before moving a building.";
				Show(body, { "Sales ledger", "Market report", "Choose site", "Back" }, [id](std::uint8_t button) {
					if (button == 0) ShowLedger(id);
					else if (button == 1) ShowMarketHolds();
					else if (button == 2) MoveBusiness(id);
					else if (button == 3) Businesses();
				});
			}
		}

		void ShowRemoteStock(std::uint64_t uid, std::size_t page = 0);

		void ShowBuyQuantity(std::uint64_t uid, std::string key, std::int32_t price)
		{
			const auto* shop = State::Get().FindRemote(uid);
			if (!shop || !Coop::CanBrowse(*shop)) return;
			const auto item = std::ranges::find(shop->stock, key, &Listing::key);
			if (item == shop->stock.end() || item->price != price) {
				Notify("Stock or price changed. Browse again.");
				ShowRemoteStock(uid);
				return;
			}
			const auto available = std::min(Coop::Available(*shop, *item), 1000);
			std::vector<std::int32_t> amounts;
			std::vector<std::string> buttons;
			for (const auto count : { 1, 5, 10, available }) {
				if (count <= 0 || count > available || std::ranges::find(amounts, count) != amounts.end()) continue;
				const auto total = static_cast<std::int64_t>(price) * count;
				if (total > std::numeric_limits<std::int32_t>::max()) continue;
				amounts.push_back(count);
				buttons.push_back(std::format("Buy {} ({} gold)", count, GoldText(total)));
			}
			buttons.emplace_back("Back");
			Show(std::format("{}\n{} available, {} gold each.\n\nGold is reserved until the owner confirms the stock and price.", ItemCodec::DisplayName(key), available, GoldText(price)),
				buttons, [uid, key = std::move(key), price, amounts = std::move(amounts)](std::uint8_t button) {
					if (button < amounts.size()) Coop::RequestPurchase(uid, key, amounts[button], price);
					else ShowRemoteStock(uid);
				});
		}

		void ShowRemoteStock(std::uint64_t uid, std::size_t page)
		{
			const auto* shop = State::Get().FindRemote(uid);
			if (!shop || !Coop::CanBrowse(*shop)) {
				Notify("This party shop is not nearby or multiplayer is disconnected.");
				return;
			}
			std::vector<Listing> items;
			for (const auto& listing : shop->stock) {
				if (Coop::Available(*shop, listing) > 0) items.push_back(listing);
			}
			constexpr std::size_t perPage = 4;
			if (page * perPage >= items.size()) page = 0;
			const auto first = page * perPage;
			const auto end = std::min(first + perPage, items.size());
			std::vector<Listing> visible;
			std::vector<std::string> buttons;
			std::string body = Coop::RemoteTitle(*shop) + "\n\n";
			for (auto i = first; i < end; ++i) {
				const auto& item = items[i];
				body += std::format("{}: {} in stock, {} gold each\n", ItemCodec::DisplayName(item.key),
					Coop::Available(*shop, item), GoldText(item.price));
				buttons.push_back(std::format("Buy {}", ItemCodec::DisplayName(item.key)));
				visible.push_back(item);
			}
			if (visible.empty()) body += "Nothing is available right now.";
			const bool more = end < items.size() || page > 0;
			if (more) buttons.emplace_back(end < items.size() ? "Next page" : "First page");
			buttons.emplace_back("Back");
			Show(body, buttons, [uid, visible = std::move(visible), more, next = end < items.size() ? page + 1 : 0](std::uint8_t button) {
				if (button < visible.size()) ShowBuyQuantity(uid, visible[button].key, visible[button].price);
				else if (button == visible.size() && more) ShowRemoteStock(uid, next);
				else OpenRemoteShop(uid);
			});
		}

		void ShowPartyShops(std::size_t page = 0)
		{
			const auto ids = Coop::NearbyShops();
			constexpr std::size_t perPage = 4;
			if (page * perPage >= ids.size()) page = 0;
			const auto first = page * perPage;
			const auto end = std::min(first + perPage, ids.size());
			std::vector<std::uint64_t> visible;
			std::vector<std::string> buttons;
			for (auto i = first; i < end; ++i) {
				if (const auto* shop = State::Get().FindRemote(ids[i])) {
					visible.push_back(shop->uid);
					buttons.push_back(Coop::RemoteTitle(*shop));
				}
			}
			auto body = Coop::Status();
			body += visible.empty() ? "\n\nNo party shops nearby. If your friend is beside you, check that both use v2 and the server STRPM relay is loaded." :
				"\n\nNearby shops (buyer access only):";
			const bool more = end < ids.size() || page > 0;
			if (more) buttons.emplace_back(end < ids.size() ? "Next page" : "First page");
			buttons.emplace_back("Refresh");
			buttons.emplace_back("Back");
			Show(body, buttons, [visible = std::move(visible), more, next = end < ids.size() ? page + 1 : 0](std::uint8_t button) {
				if (button < visible.size()) OpenRemoteShop(visible[button]);
				else if (more && button == visible.size()) ShowPartyShops(next);
				else if (button == visible.size() + (more ? 1 : 0)) ShowPartyShops();
				else if (button == visible.size() + (more ? 2 : 1)) OpenFromHotkey();
			});
		}

		// No license for this hold yet: say where to get one (or sell it here if the MCM says so).
		void LicenseNeeded(Hold a_hold)
		{
			const auto& seller = LicenseSellerFor(a_hold);
			if (Settings::Get().licenseFromMenu || seller.names[0].empty()) {
				const std::string body = std::format(
					"Apply for a charter in {}. Speak to {} in {} and end the conversation, or pay {} gold here.",
					HoldName(a_hold), seller.names[0], seller.place, GoldText(Shops::kLicenseCost));
				Show(body, { std::format("Buy license ({} gold)", GoldText(Shops::kLicenseCost)), "Visit steward", "Market report", "Cancel" }, [a_hold](std::uint8_t a_button) {
					if (a_button == 0) {
						Shops::BuyLicense(a_hold);
					} else if (a_button == 1) {
						auto& state = State::Get();
						state.guideCity = static_cast<std::uint8_t>(a_hold);
						state.licenseAsked |= static_cast<std::uint16_t>(1u << state.guideCity);
						const auto& contact = LicenseSellerFor(a_hold);
						Notify(std::format("Speak to {} in {}.", contact.names[0], contact.place));
					} else if (a_button == 2) {
						ShowMarketHolds();
					}
				});
				return;
			}
			State::Get().licenseAsked |= static_cast<std::uint16_t>(1u << static_cast<int>(a_hold));
			const std::string body = std::format(
				"You need a trade license before you can set up a stall in {}.\n\n"
				"{}, the steward, sells them in {} for {} gold. Talk to the steward, and you'll be offered "
				"a license when the conversation ends.\n\n"
				"If the steward is gone, you can buy licenses from this menu instead: "
				"turn on \"Buy licenses from the merchant menu\" in Mod Configuration.",
				CityName(a_hold), seller.names[0], seller.place, GoldText(Shops::kLicenseCost));
			Show(body, { "Market report", "Close" }, [](std::uint8_t a_button) {
				if (a_button == 0) {
					ShowMarketHolds();
				}
			});
		}

		using Style = Sites::Style;

		std::string StyleName(bool stand, Style style)
		{
			if (style == Style::Table) return "Market table";
			if (style == Style::Plain) return stand ? "Barrel" : "Strongbox";
			return stand ? "Merchant stand" : "Merchant till";
		}

		void FurnitureMenu(std::uint64_t uid);
		void ChooseStyle(std::uint64_t uid);

		void PlaceFurniture(std::uint64_t uid, Style style, std::size_t first = 0)
		{
			auto* shop = State::Get().FindShopByUid(uid);
			if (!shop || !shop->venue || !Shops::IsTending(*shop)) return;
			const bool stand = shop->tier == Tier::Stall;
			const bool placed = Shops::Counter(*shop) != nullptr;
			const auto sites = Shops::FixtureSites(*shop);
			std::string body = stand ?
				"Market stand\nSet out your stall beside the entrance. Left and right face out from the door." :
				"Merchant's till\nFace a clear tabletop. Choose how far ahead to set the cashbox.";
			if (sites.empty()) body += stand ?
				"\nNo clear bay. Stand closer to the entrance and away from the stall positions." :
				"\nNo clear surface. Move closer to a wide, empty counter and face it squarely.";
			body += "\nStyle: " + StyleName(stand, style);
			if (first >= sites.size()) first = 0;
			const auto end = std::min(first + 4, sites.size());
			Choices menu;
			for (auto i = first; i < end; ++i) {
				const auto site = sites[i];
				constexpr std::array<std::string_view,4> labels{"Near edge","Near centre","Far centre","Far edge"};
				menu.Add(std::string(stand ? Sites::bays[site.index].name : labels[site.index]),
					[uid, site, style] { Shops::Fit(uid, site, style); });
			}
			if (end < sites.size()) menu.Add("More", [uid, style, end] { PlaceFurniture(uid, style, end); });
			if (first) menu.Add("Previous", [uid, style] { PlaceFurniture(uid, style); });
			menu.Add("Back", [uid, placed] {
				if (placed) FurnitureMenu(uid);
				else ChooseStyle(uid);
			});
			menu.Open(body);
		}

		void ChooseStyle(std::uint64_t uid)
		{
			auto* shop = State::Get().FindShopByUid(uid);
			if (!shop || !shop->venue || !Shops::IsTending(*shop)) return;
			const bool stand = shop->tier == Tier::Stall;
			const bool placed = Shops::Counter(*shop) != nullptr;
			Choices menu;
			auto add = [&](Style style) {
				menu.Add(StyleName(stand,style), [uid, placed, style] {
					if (placed) Shops::Rebuild(uid,style);
					else PlaceFurniture(uid,style);
				});
			};
			if (stand && Shops::TableAvailable()) add(Style::Table);
			add(Style::Custom);
			if (Shops::PlainAvailable(stand)) add(Style::Plain);
			menu.Add("Back", [uid, id = shop->id, placed] {
				if (placed) FurnitureMenu(uid);
				else Premises(id);
			});
			auto body = placed ? std::string("Change style\nReplace the piece in its current spot.") :
				std::string("Set out furniture\nChoose a style, then a location. No charge.");
			if (stand && Shops::TableAvailable()) body += "\nMarket table uses a local Skyrim model.";
			else if (Shops::PlainAvailable(stand)) body += stand ? "\nBarrel uses a Skyrim model." : "\nStrongbox uses a Skyrim model.";
			menu.Open(body);
		}

		void FurnitureMenu(std::uint64_t uid)
		{
			auto* shop = State::Get().FindShopByUid(uid);
			if (!shop || !shop->venue || !Shops::IsTending(*shop)) return;
			if (!Shops::Counter(*shop)) { ChooseStyle(uid); return; }
			const bool stand = shop->tier == Tier::Stall;
			const auto style = Shops::CurrentStyle(*shop);
			Choices menu;
			if (Shops::PlainAvailable(stand) || (stand && Shops::TableAvailable()))
				menu.Add("Change style", [uid] { ChooseStyle(uid); });
			menu.Add("Rebuild here", [uid,style] { Shops::Rebuild(uid,style); });
			menu.Add("Move", [uid,style] { PlaceFurniture(uid,style); });
			menu.Add("Pack furniture", [uid] { Shops::Stow(uid); });
			menu.Add("Back", [id = shop->id] { Premises(id); });
			menu.Open(StyleName(stand,style) + "\n" + Shops::FixtureStatus(*shop) +
				"\nPacking clears the spot and keeps your business open.");
		}

		void Premises(std::uint32_t id)
		{
			auto* shop = State::Get().FindShop(id);
			if (!shop) return;
			if (!Shops::IsTending(*shop)) { ShowRemote(*shop); return; }
			Choices menu;
			auto body = ShopTitle(*shop) + "\nPremises";
			if (shop->venue) {
				menu.Add("Furniture", [uid = shop->uid] { FurnitureMenu(uid); });
				body += Shops::Counter(*shop) ? "\nChoose Furniture to repair, change style or move." :
					"\nFurniture packed. Choose Furniture to set it out for free.";
			}
			if (shop->tier == Tier::Stall) menu.Add("Choose site", [id] { MoveBusiness(id); });
			else if (shop->branch) {
				menu.Add("Supply",[uid=shop->uid]{ Logistics(uid); });
				menu.Add("House",[i=shop->HouseIndex()]{ RivalHouse(i); });
			} else body += "\nTo relocate, step outside and select this business.";
			if (shop->tier == Tier::ShopBuilding) menu.Add("Improvements", [id] { PropertyMenu(id); });
			else {
				if (shop->tier == Tier::Storefront && !State::Get().OwnedShop())
					menu.Add("Buy shop", [id] { PropertyMenu(id); });
				menu.Add(shop->tier == Tier::Stall ? "Close stall" : "End lease", [id] { ConfirmPackUp(id); });
			}
			menu.Add("Back", [id] { OpenShop(id); });
			menu.Open(body);
		}

		void OfferStall(Hold a_hold)
		{
			if (!State::Get().HasLicense(a_hold)) {
				LicenseNeeded(a_hold);
				return;
			}
			const std::string body = std::format(
				"Set up a market stall in {}?\n\n"
				"Permit: {} gold, then {} gold a week plus tax on what you sell.\n"
				"A stall sells anything worth up to {} gold that isn't enchanted.\n"
				"Claim a share of a named frontage or bring a cart to a clear pitch.\n\n"
				"{}",
				CityName(a_hold), Shops::kStallPermit, Shops::kStallWeeklyFee, Shops::kStallValueCap, RankLine());
			Show(body, { std::format("Set up stall ({} gold)", Shops::kStallPermit), "Market report", "Cancel" }, [a_hold](std::uint8_t a_button) {
				if (a_button == 0) {
					ChooseSite(a_hold, Tier::Stall, std::nullopt);
				} else if (a_button == 1) {
					ShowMarketHolds();
				}
			});
		}
	}

	void OpenShop(std::uint32_t a_shopId)
	{
		const auto* shop = State::Get().FindShop(a_shopId);
		if (!shop) {
			return;
		}
		auto* counter = Shops::Counter(*shop);
		if (counter && shop->tier != Tier::Stall && counter->GetBaseObject() == Shops::StallBase()) {
			Show("Your old outdoor counter can be moved to a walk-in shop for free. Visit the market in " +
				std::string(CityName(shop->hold)) + " and choose a site.", {"Choose site", "Sales ledger", "Close"},
				[a_shopId](std::uint8_t n) {
					if (!n) MoveBusiness(a_shopId);
					else if (n == 1) ShowLedger(a_shopId);
				});
			return;
		}
		if (!Shops::IsTending(*shop)) {
			ShowRemote(*shop);
			return;
		}
		Choices menu;
		menu.Add("Stock", [=] { Shops::OpenStock(a_shopId); });
		menu.Add("Collect gold", [=] { Shops::CollectTill(a_shopId); });
		menu.Add("Prices", [=] { ShowPrices(a_shopId); });
		menu.Add("Sales ledger", [=] { ShowLedger(a_shopId); });
		menu.Add("Premises", [=] { Premises(a_shopId); });
		menu.Add("Back", Businesses);
		menu.Open(ShopSummary(*shop));
	}

	void OfferLicense(Hold a_hold, const std::string& a_seller)
	{
		const std::string body = std::format(
			"{}: \"So you want to trade in {}? A license costs {} gold. It lets you run shops on approved market sites.\"",
			a_seller, HoldName(a_hold), GoldText(Shops::kLicenseCost));
		Show(body, { std::format("Buy license ({} gold)", GoldText(Shops::kLicenseCost)), "Not now" }, [a_hold](std::uint8_t a_button) {
			if (a_button == 0) {
				Shops::BuyLicense(a_hold);
				if (!State::Get().HasLicense(a_hold) || State::Get().StallOf()) return;
				const auto& places = Sites::markets[static_cast<unsigned>(a_hold)];
				Show(std::format("The seal is dry. Take your charter to {} or {}. A share of the market costs 300 gold, then 25 a week plus tax. Choose My stall when you reach the market.",places[0].name,places[1].name),
					{"Take charter"}, [](std::uint8_t){});
			}
		});
	}

	void OpenRemoteShop(std::uint64_t uid)
	{
		const auto* shop = State::Get().FindRemote(uid);
		if (!shop || !Coop::CanBrowse(*shop)) {
			Notify("This party shop is not nearby or multiplayer is disconnected.");
			return;
		}
		std::int64_t items = 0;
		for (const auto& listing : shop->stock) items += Coop::Available(*shop, listing);
		auto body = std::format("{}\n\n{} items listed. Owner markup: {}%, party discount: {}%.\n\nBuy from the owner's listing. Gold is reserved, and goods are delivered after confirmation.",
			Coop::RemoteTitle(*shop), items, shop->markupPercent, shop->partyDiscount);
		if (shop->notice.Valid()) body += "\nHelp with this contract: " + NoticeText(shop->notice);
		Show(body, { "Browse", "Close" }, [uid](std::uint8_t button) {
			if (button == 0) ShowRemoteStock(uid);
		});
	}

	void PresentTerms(Hold city, Trader::Type type, unsigned anchor, RE::FormID door, RE::FormID cell)
	{
		const auto& place = Sites::markets[static_cast<unsigned>(city)][anchor];
		const auto body = std::format("Articles of lease - {}\n{} counter at {}\n\nYou may sell your own wares here and keep a separate till. The house remains with its keeper.\nSigning fee 2,000 gold. Rent 100 gold every seven days plus tax.\nInside, use My storefront to stock goods or place a till on a counter.",
			CityName(city),Trader::names[static_cast<unsigned>(type)],place.name);
		Shop sample;
		sample.tier = Tier::Storefront;
		sample.hold = city;
		sample.venue = static_cast<std::uint8_t>(anchor+1);
		sample.venueDoor = door;
		sample.venueCell = cell;
		const auto check = Shops::FixtureSites(sample).empty() ?
			"\nNo clear tabletop ahead. You can sign now and furnish later." : "\nThere is room ahead for a till.";
		Show(body+check,{"Sign (2000 gold)","Withdraw","Decide later"},[city,type,anchor,door,cell](std::uint8_t n) {
			if (!n) Shops::SetUpStall(city,type,{door,anchor,0,{},0,cell});
			else if (n==1) Shops::CancelLease();
		});
	}

	static void Specialties(Hold city, const std::string& body, std::size_t first = 0)
	{
		Choices menu;
		const auto end = std::min(first + 4, Trader::names.size());
		for (auto n = first; n < end; ++n) {
			menu.Add(std::string(Trader::names[n]), [city, n] {
				constexpr std::array<std::string_view,8> goods{
					"Food, hides, metals, miscellaneous goods and cheap arms",
					"Weapons, armour, ores and ingots","Potions, poisons and ingredients",
					"Magic items, books and jewellery","Jewellery, ores and ingots",
					"Weapons, arrows and hides","Clothing and hides","Food and drink"};
				Show(std::format("Rent a {} shop in {}?\n{}\n40 distinct goods, 500 gold each max. Up to 15 customers a day.\nInspect a local counter before signing. Weekly rent 100 gold plus tax.",
					Trader::names[n],CityName(city),goods[n]),{"View offers","Cancel"},[city,n](std::uint8_t button){
						if (button==0) ChooseSite(city,Tier::Storefront,static_cast<Trader::Type>(n));
					});
			});
		}
		if (end < Trader::names.size()) menu.Add("More", [=] { Specialties(city, body, end); });
		if (first) menu.Add("Previous", [=] { Specialties(city, body); });
		menu.Add("Back", Businesses);
		menu.Open(body + "\nChoose a specialty.");
	}

	static void Lease()
	{
		if (auto* shop=State::Get().Storefront()) { OpenShop(shop->id); return; }
		if (Shops::ReviewLease()) return;
		if (const auto& draft = State::Get().draft) {
			const auto& place = Sites::markets[static_cast<unsigned>(draft->city)][draft->anchor];
			Show(std::format("Your papers await you at {} in {}. Enter during business hours and speak to {} or open Review lease inside. No gold paid.",place.name,CityName(draft->city),place.keeper),
				{"Withdraw offer", "Keep papers"}, [](std::uint8_t n) {
					if (!n) { Shops::CancelLease(); Notify("Offer withdrawn. You can inspect another house."); }
				});
			return;
		}
		auto* player=RE::PlayerCharacter::GetSingleton();
		const auto hold=MarketCityAt(player);
		bool ready{};
		auto body=Shops::LeaseRequirements(ready);
		body+="\n\nSigning fee 2,000 gold. Rent 100 gold a week plus tax. Your stall stays open.";
		if (!ready || !hold || !player || !player->GetParentCell() || player->GetParentCell()->IsInteriorCell()) {
			Show(body+"\nMeet the milestones and stand outdoors in a market city.",{"Close"},[](std::uint8_t){});
			return;
		}
		if (!State::Get().HasLicense(*hold)) { LicenseNeeded(*hold); return; }
		Specialties(*hold, body);
	}

	void StewardAdvice(Hold city)
	{
		const auto step = Shops::GuideStep();
		if ((step != 40 && step != 70) || Shops::GuideCity() != static_cast<unsigned>(city)) return;
		Show(step == 40 ?
			"I can vouch for your trade. Take these papers to the market and choose a house. Sign with the keeper inside for 2,000 gold." :
			"Your lease can become a permanent deed. Bring 10,000 gold to your rented counter and choose Premises > Buy shop. The city still collects tax.",
			{"Accept papers", "Later"}, [city, step](std::uint8_t n) {
				if (!n && Shops::GuideStep() == step && Shops::GuideCity() == static_cast<unsigned>(city))
					State::Get().advice |= step == 40 ? 1 : 2;
			});
	}

	static void Guide()
	{
		auto& s = State::Get();
		if (s.guideCity >= 5) {
			std::vector<std::string> choices;
			for (int i = 0; i < 5; ++i) choices.emplace_back(CityName(static_cast<Hold>(i)));
			choices.emplace_back("Back");
			Show("A Merchant's Charter\nChoose your market. Existing storefronts and deeds resume in their own city.", choices, [](std::uint8_t n) {
				if (n == 5) OpenFromHotkey();
				if (n >= 5) return;
				auto& state = State::Get();
				state.guideCity = n;
				state.guideCity = Shops::GuideCity();
				state.licenseAsked |= static_cast<std::uint16_t>(1u << state.guideCity);
				Guide();
			});
			return;
		}
		const auto city = static_cast<Hold>(Shops::GuideCity());
		const auto& seller = LicenseSellerFor(city);
		const auto step = Shops::GuideStep();
		std::string body = std::format("A Merchant's Charter - {}\n", CityName(city));
		bool ready{};
		if (step == 10 || step == 40 || step == 70) {
			body += std::format("Talk to {} in {} and end the conversation. ", seller.names[0], seller.place);
			body += step == 10 ? "License: 1,000 gold." : (step == 40 ? "Ask about a lease." : "Ask about ownership.");
			body += "\nMissing steward? Enable menu licenses in MCM.";
		} else if (step == 20) body += "Go to the market square. Choose Open stall under F10. Permit: 300 gold.";
		else if (step == 30) body += "Stock your stall and sell goods worth up to 50 gold each.\n" + Shops::LeaseRequirements(ready);
		else if (step == 50) body += "Choose Businesses > Rent storefront in the market, then speak to the keeper inside or open Review lease there. Bring 2,000 gold.";
		else if (step == 60 || step == 80) {
			auto* lease = s.Storefront();
			body += std::format("Visit your rented counter and choose Premises > Buy shop.\nXP {}/1500   Sales {}/5000\nReputation {}/40   Debt {}\nDeed: 10,000 gold.",s.xp,lease->lifetimeSales,static_cast<int>(lease->reputation),lease->debt);
		} else if (step == 90) body += "At your owned counter, choose Premises > Improvements and install one upgrade.";
		else body += "Charter complete. Buy rival houses to expand through Businesses > Empire.";
		Show(body, {"Next action", "Back"}, [step, city](std::uint8_t n) {
			if (n == 1) OpenFromHotkey();
			if (n || step != Shops::GuideStep()) return;
			auto& state = State::Get();
			if (step == 10) LicenseNeeded(city);
			else if (step == 20) {
				if (MarketCityAt(RE::PlayerCharacter::GetSingleton()) == city) OpenStall();
				else Notify("Visit the market in " + std::string(CityName(city)) + ".");
			}
			else if (step == 30) OpenShop(state.StallOf()->id);
			else if (step == 50) Lease();
			else if (step == 60 || step == 80) Premises(state.Storefront()->id);
			else if (step == 90) Premises(state.OwnedShop()->id);
			else if (step == 100) Businesses();
			else Notify("Follow the steward marker in your journal.");
		});
	}

	static Caravan::Offer Quote(Hold home, Hold destination)
	{
		return Caravan::Best(home, destination, [destination](Hold h, Category c) {
			const int rate = Settings::Get().regionalPrices ? Coop::MarketRate(h, c) : Market::kNormal;
			if (h != destination || !Contracts::Event(h, Simulation::CurrentHour()).Wants(c)) return rate;
			return std::min(20000, rate * 115 / 100);
		});
	}

	static bool CanDispatch(const Shop& shop)
	{
		return Caravan::Eligible(State::Get().xp, shop.property.flags != 0, shop.debt);
	}

	static void ConfirmRoute(std::uint64_t uid, Caravan::Offer offer)
	{
		const auto description = std::format("{} to {} in {} hours\nWholesale cargo and freight: {} gold\nContract payout: {} gold to your shop till\nMargin before tax: {} solo, {} guarded.\nUnguarded caravans have a 10% chance of losing half the cargo. Stock stays in your shop.",
			CategoryName(offer.goods), CityName(offer.destination), offer.hours, offer.cost,
			offer.payout, offer.Margin(), offer.Margin() - Caravan::escort);
		Show(description, { "Dispatch", "Hire guards (+150)", "Cancel" }, [uid, offer](std::uint8_t choice) {
			if (choice > 1) return;
			auto& state = State::Get();
			auto* shop = state.OwnedShop();
			if (!shop || shop->uid != uid || !CanDispatch(*shop) || state.trip.due) return;
			if (Quote(shop->hold, offer.destination) != offer) {
				Notify("Market prices changed. Choose a fresh contract.");
				return;
			}
			const auto hour = Simulation::CurrentHour();
			auto trip = state.trip;
			if (!trip.Depart(offer, choice == 1, hour)) return;
			if (!Shops::TakePlayerGold(trip.cost)) { Notify("Not enough gold to fund this caravan."); return; }
			state.trip = trip;
			if (Settings::Get().regionalPrices && state.market.Trade(shop->hold, trip.goods, -Caravan::units))
				Coop::MarkMarketDirty();
			state.AddLedger(hour, shop->id, -trip.cost, std::format("Sent {} to {}", CategoryName(trip.goods), CityName(trip.destination)));
			Notify(std::format("Caravan dispatched. Check F10 > Trade > Caravans in {} business hours.", offer.hours));
		});
	}

	static void Routes(bool secondPage = false)
	{
		auto& state = State::Get();
		const auto& trip = state.trip;
		auto* shop = state.OwnedShop();
		auto body = std::format("Trading house\n{} deliveries. Net before tax: {} gold.\n", trip.completed, trip.profit);
		if (trip.due) {
			auto now = Simulation::CurrentHour();
			body += std::format("{} to {}. {} hours left.\n{}   Invested {}   Payout {}\nCollect proceeds from your owned shop.",
				CategoryName(trip.goods), CityName(trip.destination), trip.due > now ? trip.due - now : 0u,
				trip.guarded ? "Guarded" : "Unguarded", trip.cost, trip.payout);
		} else if (!shop || !CanDispatch(*shop)) {
			body += std::format("Reach Master Merchant ({}/5000 XP), own a shop with at least one improvement and clear its debts.", state.xp);
		} else {
			body += std::format("From {}. Best cargo for each city.\nFeatured imports get 15% extra. Margins exclude guards and weekly tax.", CityName(shop->hold));
			std::vector<Caravan::Offer> offers;
			for (unsigned i = 0; i < kHoldCount; ++i) {
				const auto dest = static_cast<Hold>(i);
				if (dest != shop->hold) offers.push_back(Quote(shop->hold, dest));
			}
			std::ranges::sort(offers, [](const auto& a, const auto& b) { return a.Margin() > b.Margin(); });
			const unsigned first = secondPage ? 4 : 0;
			std::vector<std::string> buttons;
			for (unsigned i = first; i < first + 4; ++i) {
				const auto& o = offers[i];
				buttons.push_back(std::format("{} ({:+}g)", CityName(o.destination), o.Margin()));
			}
			buttons.emplace_back(secondPage ? "Previous" : "More routes");
			buttons.emplace_back("Back");
			Show(body, buttons, [offers, first, uid = shop->uid](std::uint8_t n) {
				if (n < 4) ConfirmRoute(uid, offers[first+n]);
				else if (n == 4) Routes(first == 0);
				else if (n == 5) Trade();
			});
			return;
		}
		Show(body, {"Back"}, [](std::uint8_t n){ if (!n) Trade(); });
	}

	namespace
	{
		using Rivals::Share;
		using Rivals::Policy;
		static_assert(Sites::markets.size()*2 == Rivals::firms.size());
		constexpr std::array<std::string_view,3> policies{"Steady","Local network","Speculation"};
		const auto& House(unsigned i) { return Sites::markets[i/2][i%2]; }
		void RivalCity(unsigned city)
		{
			Choices menu;
			auto body=std::format("{} merchants\n",CityName(static_cast<Hold>(city)));
			for (unsigned i=city*2;i<city*2+2;++i) {
				const auto& book=State::Get().rivals;
				const auto share=book.branches[i].share;
				const auto label=share==Share::Owner?"Owned":share==Share::Partner?"Partner":book.competition[i].Distressed(Simulation::CurrentHour())?"Receivership":book.target==i?"Challenged":"Independent";
				body+=std::format("\n{}   {}\n{}   {}",House(i).name,label,House(i).keeper,CategoryName(Rivals::firms[i].goods));
				menu.Add(std::string(House(i).name),[i]{ RivalHouse(i); });
			}
			menu.Add("Back",Houses);
			menu.Open(body);
		}

		void Regions()
		{
			Choices menu;
			for (unsigned city=0;city<Sites::markets.size();++city)
				menu.Add(std::string(CityName(static_cast<Hold>(city))),[city]{ RivalCity(city); });
			menu.Add("Back",Houses);
			menu.Open("Rival houses\nSelect a city to see the local firms. Begin a challenge outside the business.");
		}

		void Portfolio(unsigned first=0)
		{
			const auto& book=State::Get().rivals;
			Choices menu;
			std::vector<unsigned> ids;
			for (unsigned i=0;i<Rivals::none;++i)
				if (book.branches[i].share!=Share::Independent) ids.push_back(i);
			if (first>=ids.size()) first=0;
			const unsigned end=std::min(first+4,static_cast<unsigned>(ids.size()));
			std::string body="My holdings\n";
			for (auto j=first;j<end;++j) {
				const auto i=ids[j];
				const auto& b=book.branches[i];
				menu.Add(std::string(House(i).name),[i]{ RivalHouse(i); });
				body+=std::format("\n{}   {}   {} gold",House(i).name,b.share==Share::Partner?"Partner":"Owner",GoldText(b.balance));
			}
			if (end<ids.size()) menu.Add("More",[end]{ Portfolio(end); });
			else if (first) menu.Add("First page",[]{ Portfolio(); });
			menu.Add("Back",Houses);
			menu.Open(body);
		}

		void Houses()
		{
			auto& s=State::Get();
			const auto& book=s.rivals;
			const auto i=book.target;
			int total=0,owned=0,partners=0;
			for (const auto& b:book.branches) {
				total+=b.balance;
				owned+=b.share==Share::Owner;
				partners+=b.share==Share::Partner;
			}
			auto body=std::format("Rival houses\n{} owned   {} partnerships   {} gold due\n",owned,partners,GoldText(total));
			Choices menu;
			if (i<Rivals::none) {
				body+=std::format("\n{}   {} influence\n{}",House(i).name,book.points,
					book.points>=Rivals::goal?"Meet the keeper inside to negotiate.":"Reach 3,000 through sales at any of your counters.");
				menu.Add("Active rival",[i]{ RivalHouse(i); });
			} else if (owned+partners==Rivals::none) body+="\nYou hold a stake in every city business.";
			else body+="\nCompete for customers, then negotiate a share or buy the business. Start at 250 XP with a licensed market and a counter.";
			menu.Add("Find rivals",Regions);
			if (owned+partners) menu.Add("My holdings",[]{ Portfolio(); });
			if (total) menu.Add("Collect all",[]{
				auto& state=State::Get();
				if (!RE::PlayerCharacter::GetSingleton()) return;
				int amount=0;
				for (auto& b:state.rivals.branches) amount+=b.Collect();
				if (!amount) return;
				Shops::GivePlayerGold(amount);
				state.AddLedger(Simulation::CurrentHour(),0,amount,"Collected branch profits");
				Notify(std::format("Collected {} gold from your holdings.",GoldText(amount)));
				Houses();
			});
			menu.Add("Ledger",[]{ ShowLedger(0,0,true); });
			menu.Add("Back",Trade);
			menu.Open(body);
		}

		void SignHouse(unsigned i, Share offer)
		{
			auto& state=State::Get();
			const auto& book=state.rivals;
			const auto old=book.branches[i].share;
			const int cost=book.Quote(i,offer,Simulation::CurrentHour());
			if (!cost) { Notify("The offer has changed. Check Rival houses."); return; }
			const bool full=offer==Share::Owner;
			const auto text=std::format("{} at {}\nPay {} gold? You carry {}.\n{}\nThe keeper stays in charge of daily trade. This agreement is permanent.",
				full?"Buyout":"Partnership",House(i).name,GoldText(cost),GoldText(Shops::PlayerGold()),
				full?"Full weekly profits, management rights and local demand bonus.":"Quarter profits each week. Buy the remaining share later.");
			Show(text,{"Sign","Cancel"},[i,old,offer,cost](std::uint8_t n){
				if (n) { RivalHouse(i); return; }
				auto& s=State::Get();
				const auto now=Simulation::CurrentHour();
				auto next=s.rivals;
				if (next.branches[i].share!=old || (old==Share::Independent && !Shops::AtRival(i)) ||
					!s.HasLicense(Rivals::City(i)) || s.xp<(offer==Share::Owner?1500:250) ||
					!next.Sign(i,offer,now,cost)) { Notify("Terms changed. Review the agreement again."); return; }
				if (!Shops::TakePlayerGold(cost)) { Notify("Not enough gold to sign."); return; }
				s.rivals=next;
				if (old==Share::Independent) {
					if (offer==Share::Owner && s.opening==Rivals::none && (!s.OwnedShop() || s.OwnedShop()->HouseIndex()!=i)) {
						s.opening=i;
						s.openingDoor=s.rivalDoor;
						s.openingCell=s.rivalCell;
					}
					s.rivalDoor=s.rivalCell=0;
				}
				s.TownFor(Rivals::City(i)).Success();
				s.AddLedger(now,0,-cost,std::format("{}: {}",House(i).name,offer==Share::Owner?"buyout":"partnership"));
				RivalHouse(i);
			});
		}

		void SetPolicy(unsigned i)
		{
			Choices menu;
			for (unsigned j=0;j<policies.size();++j) menu.Add(std::string(policies[j]),[i,j]{
				auto& b=State::Get().rivals.branches[i];
				b.Manage(static_cast<Policy>(j),Simulation::CurrentHour());
				RivalHouse(i);
			});
			menu.Add("Back",[i]{ RivalHouse(i); });
			menu.Open("One change per payout cycle.\nSteady: regular profits, +5 local demand.\nLocal network: half profits, +20 demand.\nSpeculation: 25% chance of no profit, otherwise 1.7x adjusted by market price. +5 demand.");
		}
	}

	void RivalHouse(unsigned i)
	{
		if (i>=Rivals::none) return;
		auto& s=State::Get();
		const auto& book=s.rivals;
		const auto& b=book.branches[i];
		const auto& firm=Rivals::firms[i];
		const auto& place=House(i);
		const auto city=Rivals::City(i);
		const auto now=Simulation::CurrentHour();
		Choices menu;
		auto body=std::format("{} in {}\n{}   {}\n",place.name,CityName(city),place.keeper,CategoryName(firm.goods));
		if (b.share==Share::Independent) {
			const auto& c=book.competition[i];
			if (c.Distressed(now)) body+=std::format("Receivership: {}h left. Extra 10% off.\n",c.until-now);
			else body+=std::format("Pressure: {}/3000 from local specialty sales.\n",c.pressure);
		}
		if (b.share!=Share::Independent) {
			body+=std::format("\n{}   {} gold in vault\nLast payment: {}   Next in {} hours\n{} weeks paid. Vault limit 50,000.",
				b.share==Share::Owner?"Owned":"Partner",GoldText(b.balance),b.last,b.due>now?b.due-now:0u,b.weeks);
			if (b.share==Share::Owner) {
				if (auto* office=s.BranchAt(i)) menu.Add("Counter",[id=office->id]{ OpenShop(id); });
				else {
					body+=s.opening==i ? "\nEnter and sign to open your branch." : "\nRegister a branch outside the entrance.";
					menu.Add(Shops::InsideBranch(i)?"Sign papers":"Open branch",[i]{ OpenBranch(i); });
					if (s.opening==i) menu.Add("File later",[i]{
						auto& state=State::Get();
						if (state.opening==i) state.ClearOpening();
						RivalHouse(i);
					});
				}
				body+=std::format("\n{}   Local demand +{}",policies[static_cast<unsigned>(b.policy)],book.DemandBonus(city));
				if (now<b.lockedUntil) body+="\nPolicy locked until next payment.";
				else menu.Add("Management",[i]{ SetPolicy(i); });
			} else {
				body+=std::format("\nRemaining share: {} gold at 1,500 XP.",GoldText(book.Quote(i,Share::Owner,now)));
				if (s.xp>=1500) menu.Add("Buy out",[i]{ SignHouse(i,Share::Owner); });
			}
			menu.Add("My holdings",[]{ Portfolio(); });
		} else if (book.target==i) {
			body+=std::format("\nInfluence: {} / 3,000   {} hours left\n",book.points,book.deadline>now?book.deadline-now:0u);
			if (book.points<Rivals::goal) {
				body+="Earn 1 per gold sold at any counter. Local sales and matching goods each add 1 per gold.";
				menu.Add("Businesses",Businesses);
			} else {
				body+=std::format("Partner: {} gold   Buyout: {} gold\nUp to 20% off at 6,000 influence.",
					GoldText(book.Quote(i,Share::Partner,now)),GoldText(book.Quote(i,Share::Owner,now)));
				if (s.xp<1500) body+="\nFull ownership requires 1,500 XP.";
				if (Shops::AtRival(i)) {
					menu.Add("Partnership",[i]{ SignHouse(i,Share::Partner); });
					if (s.xp>=1500) menu.Add("Buy out",[i]{ SignHouse(i,Share::Owner); });
				} else {
					body+=std::format("\nMeet {} inside or reopen this page there.",place.keeper);
					menu.Add("Find door",[i]{ Notify(Shops::LocateRival(i)?"Entrance found. Track A Rival's Price.":"Stand outside the target business and try again."); });
				}
			}
			menu.Add("Withdraw",[i]{
				Show("End the challenge? All influence with this rival will be lost.",{"Withdraw","Keep going"},[i](std::uint8_t n){
					auto& state=State::Get();
					if (!n && state.rivals.target==i) {
						state.rivals.Clear();
						state.rivalDoor=state.rivalCell=0;
					}
					Houses();
				});
			});
		} else {
			body+=std::format("\nList price: {} gold   Base profit: {} weekly\nPartnership: {} gold for 25% of profits.\n",GoldText(firm.price),firm.weekly,GoldText(firm.price*3/10));
			if (book.target!=Rivals::none) body+="Finish your active challenge first.";
			else if (!s.HasLicense(city)) {
				body+="You need a local trade license.";
				menu.Add("License",[city]{ LicenseNeeded(city); });
			} else if (s.xp<250 || s.shops.empty()) body+="Reach 250 XP and open a counter.";
			else {
				body+="Stand outside this business to start. Earn 3,000 influence and sign within 14 days. Entry is free.";
				menu.Add("Challenge",[i]{
					auto& state=State::Get();
					if (state.rivals.target!=Rivals::none || state.xp<250 || state.shops.empty() || !state.HasLicense(Rivals::City(i))) return;
					if (!Shops::LocateRival(i)) { Notify(std::format("Stand outside {} in {}.",House(i).name,CityName(Rivals::City(i)))); return; }
					if (state.rivals.Start(i,Simulation::CurrentHour())) RivalHouse(i);
				});
			}
			menu.Add("Other firms",[i]{ RivalCity(i/2); });
		}
		menu.Add("Back",Houses);
		menu.Open(body);
	}

	void OpenBranch(unsigned index)
	{
		auto& s=State::Get();
		if (index>=Rivals::none || s.rivals.branches[index].share!=Share::Owner) return;
		const auto& place=House(index);
		if (auto* existing=s.BranchAt(index)) { OpenShop(existing->id); return; }
		if (auto* primary=s.OwnedShop(); primary && primary->HouseIndex()==index) {
			Show("Your personal deed already covers this room. You can move the main shop from outside to free the room for a branch.",
				{"Main shop","Back"},[index,id=primary->id](std::uint8_t n){ if (!n) OpenShop(id); else RivalHouse(index); });
			return;
		}
		if (!Shops::InsideBranch(index)) {
			if (!Shops::SurveyBranch(index)) {
				Show(std::format("Visit {} in {}. Stand outside the entrance and select Open branch again. Check your city license.",
					place.name,CityName(Rivals::City(index))),{"Back"},[index](std::uint8_t){ RivalHouse(index); });
				return;
			}
			Show(std::format("Papers drawn up for {}.\nEnter the building and speak to {} or select Sign papers under F10. You can track By Road and River.",place.name,place.keeper),
				{"Close"},[](std::uint8_t){});
			return;
		}
		auto* lease=s.Storefront();
		const bool convert=lease && lease->HouseIndex()==index;
		const auto old=convert ? lease->uid : 0;
		const auto cell=s.openingCell;
		const auto body=std::format("Branch charter   {}\n{}\nNo fee or rent. Taxes and hired staff still apply. The branch stays at this address. The keeper continues trading.",place.name,
			convert ? "Make your lease permanent. Keep stock, contracts, debts and takings. This frees your lease slot." :
			"Open a permanent counter with separate stock, prices and a till.");
		Show(body,{"Sign papers","Later"},[index,old,cell](std::uint8_t n){
			if (n) return;
			auto& state=State::Get();
			auto* current=state.Storefront();
			if (cell!=state.openingCell || (current && current->HouseIndex()==index ? current->uid : 0)!=old) {
				Notify("The agreement has changed. Check the papers again."); return;
			}
			const auto id=Shops::Commission(index);
			if (id) OpenShop(id);
			else Notify("Could not register this room. Check the entrance, license and existing deed.");
		});
	}

	namespace
	{
		std::string CounterName(const Shop& shop)
		{
			if (shop.branch) return std::string(House(shop.HouseIndex()).name);
			return shop.tier==Tier::Stall ? "My stall" : shop.tier==Tier::Storefront ? "My storefront" : "My shop";
		}

		enum class Directory { Counters, Jobs, Deliveries };
		void DirectoryPage(Directory mode, unsigned first=0)
		{
			const auto& s=State::Get();
			std::vector<const Shop*> entries;
			for (const auto& shop:s.shops)
				if (mode!=Directory::Deliveries || shop.branch) entries.push_back(&shop);
			Choices menu;
			if (first>=entries.size()) first=0;
			const auto end=std::min(first+4,static_cast<unsigned>(entries.size()));
			std::string body=mode==Directory::Jobs?"Guild contracts":mode==Directory::Deliveries?"Supply orders":"Counters";
			if (entries.empty()) body+=mode==Directory::Deliveries ? "\nRegister a branch first." : "\nOpen your first stall to begin.";
			for (auto j=first;j<end;++j) {
				const auto& shop=*entries[j];
				auto name=CounterName(shop);
				body+=std::format("\n{}   {}\n",name,CityName(shop.hold));
				if (mode==Directory::Jobs) body+=shop.job.due ? "Contract active" : "View offers";
				else if (mode==Directory::Deliveries) body+=shop.order.source ?
					std::format("{}   {}",CategoryName(shop.order.goods),Enterprise::reports[static_cast<unsigned>(shop.order.status)]) : "No order";
				else {
					body+=std::format("{} gold",GoldText(shop.till));
					if (shop.debt) body+="   Owes "+GoldText(shop.debt);
					if (shop.venue && !shop.branch) body+="   "+std::string(House(shop.HouseIndex()).name);
				}
				menu.Add(name,[mode,uid=shop.uid]{
					auto* current=State::Get().FindShopByUid(uid);
					if (!current) return;
					if (mode==Directory::Jobs) Jobs(uid);
					else if (mode==Directory::Deliveries) Logistics(uid);
					else OpenShop(current->id);
				});
			}
			if (entries.size()>4) menu.Add(end<entries.size()?"Next":"First page",[mode,end]{ DirectoryPage(mode,end); });
			menu.Add("Back",[mode]{
				if (mode==Directory::Jobs) Trade();
				else if (mode==Directory::Deliveries) Empire();
				else Businesses();
			});
			menu.Open(body);
		}

		void OrderGoods(std::uint64_t uid,std::uint64_t source,unsigned first=0)
		{
			auto& s=State::Get();
			auto* branch=s.FindShopByUid(uid);
			auto* origin=s.FindShopByUid(source);
			if (!branch || !branch->branch || !origin || origin->branch) return;
			const int fee=Enterprise::Fee(origin->hold,branch->hold);
			Choices menu;
			const auto end=std::min(first+4,static_cast<unsigned>(kCategoryCount));
			for (auto j=first;j<end;++j) {
				const auto goods=static_cast<Category>(j);
				menu.Add(std::string(CategoryName(goods)),[uid,source,goods,fee]{
					Show(std::format("{}   {} gold per successful delivery\nEvery 24 hours send up to 10 ordinary items. Leave 5 of that item behind. Stop at 20 in this category. This replaces any existing order.",
						CategoryName(goods),fee),{"Start order","Cancel"},[uid,source,goods,fee](std::uint8_t n){
						if (!n) {
							auto& state=State::Get();
							auto* dest=state.FindShopByUid(uid);
							auto* src=state.FindShopByUid(source);
							if (!dest || !dest->branch || !src || src->branch || Enterprise::Fee(src->hold,dest->hold)!=fee) return;
							dest->order={source,goods,Simulation::CurrentHour()+24};
						}
						Logistics(uid);
					});
				});
			}
			menu.Add(end<kCategoryCount?"More":"First page",[uid,source,end]{ OrderGoods(uid,source,end<kCategoryCount?end:0); });
			menu.Add("Back",[uid]{ Logistics(uid); });
			menu.Open(std::format("From {} to {}\nChoose a category.",CounterName(*origin),CounterName(*branch)));
		}

		void Logistics(std::uint64_t uid)
		{
			auto& state=State::Get();
			auto* shop=state.FindShopByUid(uid);
			if (!shop || !shop->branch) return;
			const auto& r=shop->order;
			auto body=CounterName(*shop)+"   Supply\n";
			Choices menu;
			if (r.source) {
				const auto* src=state.FindShopByUid(r.source);
				const auto now=Simulation::CurrentHour();
				body+=std::format("{} from {}   Next in {}h\n{}   Last load: {}\n",CategoryName(r.goods),src?CounterName(*src):"closed shop",
					r.due>now?r.due-now:0u,Enterprise::reports[static_cast<unsigned>(r.status)],r.last);
				menu.Add("Stop order",[uid]{
					if (auto* current=State::Get().FindShopByUid(uid)) current->order={};
					Logistics(uid);
				});
			}
			body+="\nSelect a source. The sender pays from its till. Only plain stock travels.";
			for (const auto& src:state.shops) if (!src.branch) {
				menu.Add(std::format("{} ({}g)",CounterName(src),Enterprise::Fee(src.hold,shop->hold)),
					[uid,source=src.uid]{ OrderGoods(uid,source); });
			}
			menu.Add("Back",[]{ DirectoryPage(Directory::Deliveries); });
			menu.Open(body);
		}

		void Empire()
		{
			auto& state=State::Get();
			const auto reach=state.Network();
			Choices menu;
			int clerks=0,orders=0;
			std::int64_t available=0;
			for (const auto& shop:state.shops) if (shop.branch) {
				if (shop.order.source) ++orders;
				if (shop.property.Has(Merchant::Clerk) && !shop.debt) {
					++clerks;
					available+=std::max(0,shop.till-150);
				}
			}
			auto body=std::format("By Road and River\n{} branches in {}/5 cities   Demand +{}\nSales {} gold   {} supply orders\n{} clerks can send {} gold.\n",
				reach.count,reach.Cities(),reach.Bonus(),GoldText(reach.sold),orders,clerks,GoldText(available));
			if (state.opening<Rivals::none) {
				const auto i=state.opening;
				body+="\nEnter "+std::string(House(i).name)+" and sign.";
				menu.Add("Sign papers",[i]{ OpenBranch(i); });
			} else {
				switch(reach.Step()) {
				case 10: body+="\nChoose a fully owned house and register its counter."; break;
				case 20: body+="\nSell 1,000 gold through your branches."; break;
				case 30: body+="\nInstall one branch improvement."; break;
				case 40: body+="\nExpand into a second city."; break;
				case 50: body+="\nReach 10,000 gold in branch sales."; break;
				case 60: body+="\nOpen branches in all five cities."; break;
				default: body+="\nYour network spans Skyrim."; break;
				}
			}
			menu.Add("Rival houses",Houses);
			menu.Add("Supply orders",[]{ DirectoryPage(Directory::Deliveries); });
			if (available) menu.Add("Remit gold",[]{
				Show("Collect surplus takings from debt-free branches with clerks? Each keeps 150 gold for wages. Up to one million per collection.",
					{"Collect","Back"},[](std::uint8_t n){ if (!n) Shops::Remit(); Empire(); });
			});
			menu.Add("Counters",[]{ DirectoryPage(Directory::Counters); });
			menu.Add("Back",Businesses);
			menu.Open(body);
		}
	}

	namespace
	{
		void Guild() { DirectoryPage(Directory::Jobs); }

		void OpenStall()
		{
			if (auto* stall = State::Get().StallOf()) { OpenShop(stall->id); return; }
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (player && player->GetParentCell() && !player->GetParentCell()->IsInteriorCell()) {
				if (auto hold = MarketCityAt(player)) { OfferStall(*hold); return; }
			}
			Show("Open a stall\nVisit the outdoor market in Whiterun, Riften, Windhelm, Solitude or Markarth.",
				{"Merchant quest", "Back"}, [](std::uint8_t n) {
					if (n == 0) Guide();
					else if (n == 1) Businesses();
				});
		}

		void Businesses()
		{
			auto& state=State::Get();
			Choices menu;
			const auto reach=state.Network();
			auto body=std::format("Businesses\n{} counters   {} branches   {} cities in the network",state.shops.size(),reach.count,reach.Cities());
			if (!state.shops.empty()) menu.Add("Counters",[]{ DirectoryPage(Directory::Counters); });
			if (!state.StallOf()) menu.Add("Open stall",OpenStall);
			if (!state.Storefront()) menu.Add(state.draft?"Review lease":"Rent storefront",Lease);
			menu.Add("Empire",Empire);
			if (state.shops.empty()) body+="\nStart with a stall in a licensed city.";
			else if (state.Storefront() && !state.OwnedShop()) body+="\nTo buy a deed, visit your storefront and open Premises.";
			menu.Add("Back",OpenFromHotkey);
			menu.Open(body);
		}

		void Trade()
		{
			Choices menu;
			menu.Add("Market report", [] { ShowMarketHolds(); });
			menu.Add("Guild contracts", Guild);
			menu.Add("Rival houses", Houses);
			menu.Add("Investments", Investments);
			menu.Add("Caravans", [] { Routes(); });
			menu.Add("Back", OpenFromHotkey);
			const auto& book=State::Get().rivals;
			std::string text="Trade\nCheck prices, seek contracts or acquire a business.";
			if (book.target<Rivals::none)
				text+=std::format("\n{}   {} influence   {}",House(book.target).name,book.points,
					book.points>=Rivals::goal?"Ready to negotiate":"Challenge underway");
			menu.Open(text);
		}
	}

	void OpenFromHotkey()
	{
		auto& state = State::Get();
		Choices menu;
		auto body = "Trade Empire\n" + RankLine();
		std::int64_t gold = 0, debt = 0;
		const Shop* local = nullptr;
		for (const auto& shop : state.shops) {
			gold += shop.till;
			debt += shop.debt;
			if (!local && Shops::IsTending(shop)) local = &shop;
		}
		if (!state.shops.empty()) {
			body += std::format("\n{}: {} gold", state.shops.size() == 1 ? "Till" : "All tills", GoldText(gold));
			if (debt) body += "   Owed: " + GoldText(debt) + " gold";
		}
		if (state.opening<Rivals::none && Shops::InsideBranch(state.opening)) {
			menu.Add("Sign papers",[i=state.opening]{ OpenBranch(i); });
		} else if (local) {
			menu.Add(CounterName(*local), [id = local->id] { OpenShop(id); });
			if (local->venue) {
				const auto& place = Sites::markets[static_cast<unsigned>(local->hold)][local->venue-1];
				body += std::format("\nHere: {}", place.name);
				if (state.shops.size() > 1) body += "   Till: " + GoldText(local->till) + " gold";
			}
		}
		else if (state.draft) menu.Add("Review lease", Lease);
		else if (state.shops.empty()) menu.Add("Open stall", OpenStall);
		if (state.draft) body += "\nLease waiting at " + std::string(Sites::markets[static_cast<unsigned>(state.draft->city)][state.draft->anchor].name) + ".";
		else if (state.shops.empty()) body += "\nMerchant quest guides you to your first license and pitch.";
		else if (local && local->venue) {
			auto* ref = Shops::Counter(*local);
			if (!ref) body += "\nSet up under Premises > Furniture.";
			else if (!ref->Get3D()) body += "\nModel missing. Check Premises > Furniture.";
		}
		else if (!local && !Shops::InsideBranch(state.opening) && state.shops.size() == 1) {
			const auto& only = state.shops.front();
			menu.Add(CounterName(only), [id = only.id] { OpenShop(id); });
			body += "\nAway from your counter. Open it for directions and sales.";
		}
		menu.Add("Businesses", Businesses);
		menu.Add("Merchant quest", Guide);
		menu.Add("Trade", Trade);
		menu.Add("Party shops", [] { ShowPartyShops(); });
		menu.Add("Close", [] {});
		menu.Open(body);
	}
}
