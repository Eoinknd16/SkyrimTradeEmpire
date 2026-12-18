#include "Menus.h"

#include "Coop.h"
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

		void ShowMarketReport(Hold a_hold, bool a_secondPage = false)
		{
			const auto& market = State::Get().market;
			const bool enabled = Settings::Get().regionalPrices;
			std::string body = std::format("{} market report\n\n", CityName(a_hold));
			body += enabled ? "Current shop selling rates (100% = base value).\n" :
			                  "Regional pricing is disabled; all rates are 100%.\n";
			const std::size_t first = a_secondPage ? 7 : 0;
			const std::size_t last = std::min(first + 7, kCategoryCount);
			for (auto i = first; i < last; ++i) {
				const auto category = static_cast<Category>(i);
				const auto rate = enabled ? market.Rate(a_hold, category) : Market::kNormal;
				const auto pressure = enabled ? market.Pressure(a_hold, category) : 0;
				body += std::format("\n{}: {}%", CategoryName(category), (rate + 50) / 100);
				if (pressure >= 100) {
					body += std::format(" (surplus {}%)", (pressure + 50) / 100);
				} else if (pressure <= -100) {
					body += std::format(" (shortage {}%)", (-pressure + 50) / 100);
				}
			}
			body += "\n\nBefore your markup and party discount. Vanilla merchant prices are not changed yet.";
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
			buttons.emplace_back("Close");
			Show("Market report\n\nChoose a hold to see current player-shop prices. Sales create local surpluses that fade over time.", buttons,
				[first, last, a_secondPage](std::uint8_t a_button) {
					const auto index = first + a_button;
					if (index < last) {
						ShowMarketReport(static_cast<Hold>(index));
					} else if (index == last) {
						ShowMarketHolds(!a_secondPage);
					}
				});
		}

		std::string ShopSummary(const Shop& a_shop)
		{
			const auto stock = Shops::StockCount(Shops::ReadStock(a_shop));
			std::string text = ShopTitle(a_shop) + "\n\n";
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
			text += "\n" + RankLine();
			return text;
		}

		std::string HourText(std::uint32_t a_hour)
		{
			return std::format("Day {}, {:02}:00", a_hour / 24 + 1, a_hour % 24);
		}

		void ShowLedger(std::uint32_t a_shopId, bool a_backToShop)
		{
			const auto& state = State::Get();
			const auto* shop = State::Get().FindShop(a_shopId);
			if (!shop) {
				return;
			}
			std::vector<const LedgerLine*> lines;
			for (auto it = state.ledger.rbegin(); it != state.ledger.rend() && lines.size() < 12; ++it) {
				if (it->shopId == a_shopId) {
					lines.push_back(&*it);
				}
			}
			std::string text = ShopTitle(*shop) + ": sales ledger\n\n";
			if (lines.empty()) {
				text += "Nothing yet.";
			}
			for (const auto* line : lines) {
				text += std::format("{}   {}{}   {}\n", HourText(line->hour), line->gold >= 0 ? "+" : "", GoldText(line->gold), line->text);
			}
			text += std::format("\nSold since opening: {} gold", GoldText(shop->lifetimeSales));
			if (a_backToShop) {
				Show(text, { "Back", "Close" }, [a_shopId](std::uint8_t a_button) {
					if (a_button == 0) {
						OpenShop(a_shopId);
					}
				});
			} else {
				Show(text, { "Close" }, [](std::uint8_t) {});
			}
		}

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
				OpenShop(a_shopId);
			});
		}

		void ShowPrices(std::uint32_t a_shopId)
		{
			const auto* shop = State::Get().FindShop(a_shopId);
			if (!shop) {
				return;
			}
			static constexpr std::array<std::int32_t, 7> kOptions{ 80, 90, 100, 110, 125, 150, 200 };
			std::vector<std::string> buttons;
			for (const auto percent : kOptions) {
				buttons.push_back(std::format("{}%{}", percent, percent == shop->markupPercent ? " (current)" : ""));
			}
			buttons.push_back(std::format("Party discount ({}%)", shop->partyDiscount));
			buttons.emplace_back("Back");
			const std::string body =
				"Set your markup as a percentage of the current regional rate (base value when regional pricing is off).\n\n"
				"Cheaper prices bring more customers. Above 150%, your reputation slowly drops.";
			Show(body, buttons, [a_shopId](std::uint8_t a_button) {
				if (a_button < kOptions.size()) {
					if (auto* s = State::Get().FindShop(a_shopId)) {
						s->markupPercent = kOptions[a_button];
						Coop::MarkDirty(s->uid);
						Notify(std::format("Markup set to {}%", s->markupPercent));
					}
				} else if (a_button == kOptions.size()) {
					ShowDiscount(a_shopId);
					return;
				}
				OpenShop(a_shopId);
			});
		}

		void ConfirmPackUp(std::uint32_t a_shopId)
		{
			const std::string body = std::format(
				"Pack up your stall?\n\nYour stock comes back to you and you collect the till. "
				"The permit is used up: a new stall costs {} gold.",
				Shops::kStallPermit);
			Show(body, { "Pack up", "Cancel" }, [a_shopId](std::uint8_t a_button) {
				if (a_button == 0) {
					Shops::PackUp(a_shopId);
				} else {
					OpenShop(a_shopId);
				}
			});
		}

		// Your shop when you're not standing at it.
		void ShowRemote(const Shop& a_shop)
		{
			const auto  id = a_shop.id;
			std::string body = ShopSummary(a_shop);
			body += "\n\nGo to the stall to stock it, change prices or collect the till.";
			Show(body, { "Sales ledger", "Market report", "Close" }, [id](std::uint8_t a_button) {
				if (a_button == 0) {
					ShowLedger(id, false);
				} else if (a_button == 1) {
					ShowMarketHolds();
				}
			});
		}

		// No license for this hold yet: say where to get one (or sell it here if the MCM says so).
		void LicenseNeeded(Hold a_hold)
		{
			const auto& seller = LicenseSellerFor(a_hold);
			if (Settings::Get().licenseFromMenu || seller.names[0].empty()) {
				const std::string body = std::format(
					"To trade in {} you need a trade license. It costs {} gold and lets you run shops anywhere in the hold.",
					HoldName(a_hold), GoldText(Shops::kLicenseCost));
				Show(body, { std::format("Buy license ({} gold)", GoldText(Shops::kLicenseCost)), "Market report", "Cancel" }, [a_hold](std::uint8_t a_button) {
					if (a_button == 0) {
						Shops::BuyLicense(a_hold);
					} else if (a_button == 1) {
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
				"It's placed in front of you.\n\n"
				"{}",
				CityName(a_hold), Shops::kStallPermit, Shops::kStallWeeklyFee, Shops::kStallValueCap, RankLine());
			Show(body, { std::format("Set up stall ({} gold)", Shops::kStallPermit), "Market report", "Cancel" }, [a_hold](std::uint8_t a_button) {
				if (a_button == 0) {
					Shops::SetUpStall(a_hold);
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
		if (!Shops::IsTending(*shop)) {
			ShowRemote(*shop);
			return;
		}
		Show(ShopSummary(*shop), { "Stock", "Collect till", "Prices", "Sales ledger", "Pack up stall", "Market report", "Close" },
			[a_shopId](std::uint8_t a_button) {
				switch (a_button) {
				case 0:
					Shops::OpenStock(a_shopId);
					break;
				case 1:
					Shops::CollectTill(a_shopId);
					break;
				case 2:
					ShowPrices(a_shopId);
					break;
				case 3:
					ShowLedger(a_shopId, true);
					break;
				case 4:
					ConfirmPackUp(a_shopId);
					break;
				case 5:
					ShowMarketHolds();
					break;
				default:
					break;
				}
			});
	}

	void OfferLicense(Hold a_hold, const std::string& a_seller)
	{
		const std::string body = std::format(
			"{}: \"So you want to trade in {}? A license costs {} gold. It lets you run shops anywhere in the hold.\"",
			a_seller, HoldName(a_hold), GoldText(Shops::kLicenseCost));
		Show(body, { std::format("Buy license ({} gold)", GoldText(Shops::kLicenseCost)), "Not now" }, [a_hold](std::uint8_t a_button) {
			if (a_button == 0) {
				Shops::BuyLicense(a_hold);
			}
		});
	}

	void OpenRemoteShop(std::uint64_t a_uid)
	{
		const auto* shop = State::Get().FindRemote(a_uid);
		if (!shop) {
			return;
		}
		std::int32_t items = 0;
		for (const auto& listing : shop->stock) {
			items += listing.count;
		}
		std::string body = Coop::RemoteTitle(*shop) + "\n\n";
		body += std::format("In stock: {} item{}\n", items, items == 1 ? "" : "s");
		body += std::format("Owner markup: {}%", shop->markupPercent);
		if (shop->partyDiscount > 0) {
			body += std::format(", less a {}% party discount", shop->partyDiscount);
		}
		body += "\n\nThe owner's listed rates are used when you browse. Taking an item out buys it, and the actual price is shown in a message. "
		        "The gold goes to the owner, even if they're offline.";
		Show(body, { "Browse", "Close" }, [a_uid](std::uint8_t a_button) {
			if (a_button == 0) {
				Coop::Browse(a_uid);
			}
		});
	}

	void OpenFromHotkey()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) {
			return;
		}
		auto& state = State::Get();
		if (auto* stall = state.StallOf()) {
			OpenShop(stall->id);
			return;
		}
		if (player->GetParentCell() && player->GetParentCell()->IsInteriorCell()) {
			// fall through to the "where to go" message
		} else if (const auto hold = MarketCityAt(player)) {
			OfferStall(*hold);
			return;
		}
		const std::string body = std::format(
			"You don't have a shop yet.\n\n"
			"Go to Whiterun, Riften, Windhelm, Solitude or Markarth and press this key "
			"outdoors in the city to set up a market stall.\n\n{}",
			RankLine());
		Show(body, { "Market report", "Close" }, [](std::uint8_t a_button) {
			if (a_button == 0) {
				ShowMarketHolds();
			}
		});
	}
}
