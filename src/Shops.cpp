#include "Shops.h"

#include "Coop.h"
#include "CoopRules.h"
#include "Menus.h"
#include "Notify.h"
#include "Settings.h"
#include "Simulation.h"
#include "Version.h"

namespace ECO::Shops
{
	namespace
	{
		constexpr RE::FormID kPlayerID = 0x14;
		constexpr RE::FormID kGoldID = 0xF;
		constexpr RE::FormID kStallBaseLocal = 0x801;
		constexpr RE::FormID kRemoteStallBaseLocal = 0x804;
		constexpr RE::FormID kFirstChestLocal = 0x810;

		// The shop whose stock chest is open in the container menu right now, or 0.
		std::uint32_t g_openStockShop{ 0 };
		// Who the player is talking to, caught when the dialogue menu opens.
		std::string   g_speakerName;
		constexpr std::array<RE::FormID, 5> kStewards{ 0x1A67D, 0x1B134, 0x19DEE, 0x198C2, 0x19904 };
		RE::FormID g_speakerID{};

		RE::TESDataHandler* Data() { return RE::TESDataHandler::GetSingleton(); }

		RE::TESObjectREFR* ChestInSlot(std::uint32_t a_slot)
		{
			auto* handler = Data();
			if (!handler || a_slot >= kStockSlots) {
				return nullptr;
			}
			return handler->LookupForm<RE::TESObjectREFR>(kFirstChestLocal + a_slot, kPluginFile);
		}

		std::optional<std::uint8_t> FreeSlot()
		{
			const auto& shops = State::Get().shops;
			for (std::uint8_t slot = 0; slot < kStockSlots; ++slot) {
				if (std::ranges::none_of(shops, [slot](const Shop& s) { return s.stockSlot == slot; })) {
					return slot;
				}
			}
			return std::nullopt;
		}

		RE::TESObjectMISC* Gold()
		{
			return RE::TESForm::LookupByID<RE::TESObjectMISC>(kGoldID);
		}

		// Moves a whole inventory entry (every stack, keeping improvements and enchantments).
		void MoveEntry(RE::TESObjectREFR* a_from, RE::TESObjectREFR* a_to, RE::TESBoundObject* a_object,
			std::int32_t a_total, RE::InventoryEntryData* a_entry)
		{
			std::vector<std::pair<RE::ExtraDataList*, std::int32_t>> lists;
			std::int32_t                                             inLists = 0;
			if (a_entry && a_entry->extraLists) {
				for (auto* xList : *a_entry->extraLists) {
					if (xList) {
						const auto count = std::max(1, xList->GetCount());
						lists.emplace_back(xList, count);
						inLists += count;
					}
				}
			}
			for (auto& [xList, count] : lists) {
				a_from->RemoveItem(a_object, count, RE::ITEM_REMOVE_REASON::kStoreInContainer, xList, a_to);
			}
			const auto plain = a_total - inLists;
			if (plain > 0) {
				a_from->RemoveItem(a_object, plain, RE::ITEM_REMOVE_REASON::kStoreInContainer, nullptr, a_to);
			}
		}

		// Puts anything that isn't allowed in this shop back in the player's inventory.
		void EnforceStockRules(std::uint32_t a_shopId)
		{
			auto* shop = State::Get().FindShop(a_shopId);
			auto* chest = shop ? StockChest(*shop) : nullptr;
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!chest || !player) {
				return;
			}
			std::vector<std::string> returned;
			unsigned stacks=0;
			auto                     inventory = chest->GetInventory();
			for (auto& [object, data] : inventory) {
				auto& [count, entry] = data;
				if (!object || count <= 0 || !entry) {
					continue;
				}
				auto reason=RejectReason(*shop,*entry);
				if (!reason && shop->tier==Tier::Storefront && ++stacks>40) reason="Storefront full (40 distinct goods)";
				if (!reason && shop->tier == Tier::ShopBuilding && ++stacks > shop->property.Capacity())
					reason = "Shop full. Remove a stack or expand storage.";
				if (reason) {
					MoveEntry(chest, player, object, count, entry.get());
					returned.push_back(*reason);
				}
			}
			if (!returned.empty()) {
				Notify(returned.size() == 1 ? returned.front() :
				                              std::format("{} items can't be sold here and went back to your inventory", returned.size()));
			}
			Coop::MarkDirty(shop->uid);
		}

		void ActivateLater(RE::TESObjectREFR* a_ref)
		{
			SKSE::GetTaskInterface()->AddTask([handle = a_ref->CreateRefHandle()]() {
				auto  ref = handle.get();
				auto* player = RE::PlayerCharacter::GetSingleton();
				if (ref && player) {
					ref->ActivateRef(player, 0, nullptr, 0, false);
				}
			});
		}

		// Skyrim Souls keeps the game running in menus, so check for menus directly.
		bool IsBlockedByMenu()
		{
			auto* ui = RE::UI::GetSingleton();
			if (!ui || ui->GameIsPaused()) {
				return true;
			}
			static constexpr std::string_view kMenus[] = {
				"Console", "InventoryMenu", "ContainerMenu", "MagicMenu", "MapMenu", "Journal Menu",
				"Dialogue Menu", "BarterMenu", "GiftMenu", "TweenMenu", "Crafting Menu", "Lockpicking Menu",
				"Book Menu", "StatsMenu", "FavoritesMenu", "Sleep/Wait Menu", "LevelUp Menu", "Training Menu",
				"MessageBoxMenu", "Cursor Menu", "CustomMenu", "Loading Menu", "Main Menu"
			};
			return std::ranges::any_of(kMenus, [ui](std::string_view a_menu) { return ui->IsMenuOpen(a_menu); });
		}

		class EventSink final :
			public RE::BSTEventSink<RE::InputEvent*>,
			public RE::BSTEventSink<RE::MenuOpenCloseEvent>,
			public RE::BSTEventSink<RE::TESContainerChangedEvent>,
			public RE::BSTEventSink<RE::TESActivateEvent>
		{
		public:
			static EventSink* Get()
			{
				static EventSink singleton;
				return &singleton;
			}

			RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_events, RE::BSTEventSource<RE::InputEvent*>*) override
			{
				if (!a_events) {
					return RE::BSEventNotifyControl::kContinue;
				}
				for (auto* event = *a_events; event; event = event->next) {
					auto* button = event->AsButtonEvent();
					if (!button || button->GetDevice() != RE::INPUT_DEVICE::kKeyboard || !button->IsDown() ||
						button->GetIDCode() != static_cast<std::uint32_t>(Settings::Get().menuKey)) {
						continue;
					}
					if (!IsBlockedByMenu()) {
						SKSE::GetTaskInterface()->AddTask([]() { Menus::OpenFromHotkey(); });
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}

			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (a_event && a_event->menuName == RE::DialogueMenu::MENU_NAME) {
					if (a_event->opening) {
						g_speakerName.clear();
						g_speakerID = 0;
						if (auto* topics = RE::MenuTopicManager::GetSingleton()) {
							auto speaker = topics->speaker.get();
							g_speakerID = speaker ? speaker->GetFormID() : 0;
							const char* name = speaker ? speaker->GetDisplayFullName() : nullptr;
							g_speakerName = name ? name : "";
						}
					} else if (!g_speakerName.empty()) {
						SKSE::GetTaskInterface()->AddTask([speakerID = g_speakerID, name = std::exchange(g_speakerName, std::string{})]() {
							auto hold = HoldForLicenseSeller(name);
							for (std::size_t i = 0; i < kStewards.size(); ++i)
								if (speakerID == kStewards[i]) hold = static_cast<Hold>(i);
							auto&      state = State::Get();
							if (hold && !state.HasLicense(*hold) && ((state.licenseAsked >> static_cast<int>(*hold)) & 1)) {
								Menus::OfferLicense(*hold, name);
							} else if (hold) {
								Menus::StewardAdvice(*hold);
							}
						});
					}
				}
				if (a_event && !a_event->opening && a_event->menuName == RE::ContainerMenu::MENU_NAME && g_openStockShop != 0) {
					SKSE::GetTaskInterface()->AddTask([]() {
						const auto shopId = std::exchange(g_openStockShop, 0u);
						EnforceStockRules(shopId);
					});
				}
				return RE::BSEventNotifyControl::kContinue;
			}

			RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* a_event, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override
			{
				if (!a_event || g_openStockShop == 0 || a_event->oldContainer != kPlayerID || a_event->itemCount <= 0) {
					return RE::BSEventNotifyControl::kContinue;
				}
				SKSE::GetTaskInterface()->AddTask([newContainer = a_event->newContainer]() {
					auto* shop = State::Get().FindShop(g_openStockShop);
					auto* chest = shop ? StockChest(*shop) : nullptr;
					if (chest && chest->GetFormID() == newContainer) {
						EnforceStockRules(shop->id);
					}
				});
				return RE::BSEventNotifyControl::kContinue;
			}

			RE::BSEventNotifyControl ProcessEvent(const RE::TESActivateEvent* a_event, RE::BSTEventSource<RE::TESActivateEvent>*) override
			{
				if (!a_event || !a_event->objectActivated || !a_event->actionRef || a_event->actionRef->GetFormID() != kPlayerID) {
					return RE::BSEventNotifyControl::kContinue;
				}
				auto* base = a_event->objectActivated->GetBaseObject();
				if (!base || (base != StallBase() && base != RemoteStallBase() &&
					base != CounterBase(Tier::Stall, false) && base != CounterBase(Tier::Stall, true))) {
					return RE::BSEventNotifyControl::kContinue;
				}
				// A runtime FormID is not a network identity. Only exact, locally
				// registered references of the correct role can open shop menus.
				SKSE::GetTaskInterface()->AddTask([handle = a_event->objectActivated->CreateRefHandle()]() {
					auto ref = handle.get();
					if (!ref || ref->IsDeleted()) {
						return;
					}
					auto& state = State::Get();
					const auto id = ref->GetFormID();
					auto* owned = state.ShopForCounter(id);
					auto* remote = state.RemoteForCounter(id);
					const auto role = CoopRules::StallAccess(ref->GetBaseObject() == StallBase() || ref->GetBaseObject() == CounterBase(Tier::Stall, false),
						ref->GetBaseObject() == RemoteStallBase() || ref->GetBaseObject() == CounterBase(Tier::Stall, true), owned != nullptr, remote != nullptr,
						remote && Coop::CanBrowse(*remote));
					if (role == CoopRules::Access::Owner && Counter(*owned) == ref.get()) {
						Menus::OpenShop(owned->id);
						return;
					}
					if (role == CoopRules::Access::Buyer) {
						Menus::OpenRemoteShop(remote->uid);
						return;
					}
					Notify("Unregistered market stall. Use F10 > Party shops to find the owner.");
				});
				return RE::BSEventNotifyControl::kContinue;
			}

		private:
			EventSink() = default;
		};
	}

	void Install()
	{
		if (auto* input = RE::BSInputDeviceManager::GetSingleton()) {
			input->AddEventSink<RE::InputEvent*>(EventSink::Get());
		}
		if (auto* ui = RE::UI::GetSingleton()) {
			ui->AddEventSink<RE::MenuOpenCloseEvent>(EventSink::Get());
		}
		if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
			events->AddEventSink<RE::TESContainerChangedEvent>(EventSink::Get());
			events->AddEventSink<RE::TESActivateEvent>(EventSink::Get());
		}
		if (!StallBase() || !RemoteStallBase() || !CounterBase(Tier::Stall, false) || !CounterBase(Tier::Stall, true) || !ChestInSlot(0)) {
			SKSE::log::error("{} is missing or not enabled: stalls won't work", kPluginFile);
		}
		SKSE::log::info("Shops installed (menu key scan code {})", Settings::Get().menuKey);
	}

	void OnGameReady()
	{
		g_openStockShop = 0;
		// Shops set up before licenses existed keep trading: their holds count as licensed.
		auto& state = State::Get();
		for (const auto& shop : state.shops) {
			state.licenses |= static_cast<std::uint16_t>(1u << static_cast<int>(shop.hold));
		}
		// Drop shops whose stall was removed from the world (e.g. by another mod or the console).
		auto& shops = State::Get().shops;
		for (auto& shop : shops) {
			if (shop.counterRef != 0 && !Counter(shop)) {
				SKSE::log::warn("{}: its stall is gone from the world; use the menu key to manage it", ShopTitle(shop));
			}
		}
	}

	RE::TESBoundObject* StallBase()
	{
		auto* handler = Data();
		// The typed LookupForm<T> only matches an exact form type, and TESBoundObject isn't one,
		// so look the form up untyped and cast.
		auto* form = handler ? handler->LookupForm(kStallBaseLocal, kPluginFile) : nullptr;
		return form ? form->As<RE::TESBoundObject>() : nullptr;
	}

	RE::TESBoundObject* RemoteStallBase()
	{
		auto* handler = Data();
		auto* form = handler ? handler->LookupForm(kRemoteStallBaseLocal, kPluginFile) : nullptr;
		return form ? form->As<RE::TESBoundObject>() : nullptr;
	}

	RE::TESBoundObject* CounterBase(Tier tier, bool party)
	{
		if (tier != Tier::Stall) return party ? RemoteStallBase() : StallBase();
		auto* data = Data();
		auto* form = data ? data->LookupForm(party ? 0x806 : 0x805, kPluginFile) : nullptr;
		return form ? form->As<RE::TESBoundObject>() : nullptr;
	}

	// v0.6 used the wide activator for every tier. Only exchange the local
	// stall when its cell is loaded. Preserve its UID, transform and chest.
	void UpgradeStarterCart()
	{
		auto* shop = State::Get().StallOf();
		if (!shop || !shop->counterRef || StockEditing(shop->id)) return;
		auto* old = Counter(*shop);
		if (!old || old->GetBaseObject() != StallBase() || !old->Is3DLoaded() ||
			!IsTending(*shop) || IsBlockedByMenu()) return;
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* base = CounterBase(Tier::Stall, false);
		if (!player || !base || old->GetParentCell() != player->GetParentCell()) return;
		auto cart = player->PlaceObjectAtMe(base, true);
		if (!cart) return;
		cart->SetPosition(old->GetPosition());
		cart->SetAngle(RE::NiPoint3{ 0.0f, 0.0f, old->GetAngleZ() });
		shop->counterRef = cart->GetFormID();
		old->Disable();
		old->SetDelete(true);
		Coop::MarkDirty(shop->uid);
		Notify("Starter cart updated. Your stock and till are unchanged.");
	}

	RE::TESObjectREFR* StockChest(const Shop& a_shop)
	{
		return ChestInSlot(a_shop.stockSlot);
	}

	RE::TESObjectREFR* Counter(const Shop& a_shop)
	{
		auto* ref = a_shop.counterRef ? RE::TESForm::LookupByID<RE::TESObjectREFR>(a_shop.counterRef) : nullptr;
		if (!ref || ref->IsDeleted() || (ref->GetBaseObject() != StallBase() && ref->GetBaseObject() != CounterBase(a_shop.tier, false))) {
			return nullptr;
		}
		const auto hold = MarketCityAt(ref);
		return hold && *hold == a_shop.hold ? ref : nullptr;
	}

	bool IsTending(const Shop& a_shop)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* counter = Counter(a_shop);
		if (!player || !counter || player->IsDead() || player->IsInCombat()) {
			return false;
		}
		if (player->GetWorldspace() != counter->GetWorldspace() || player->GetParentCell() == nullptr) {
			return false;
		}
		return player->GetPosition().GetDistance(counter->GetPosition()) <= kTendDistance;
	}

	StockByCategory ReadStock(const Shop& a_shop)
	{
		StockByCategory result;
		auto*           chest = StockChest(a_shop);
		if (!chest) {
			return result;
		}
		auto inventory = chest->GetInventory();
		for (auto& [object, data] : inventory) {
			auto& [count, entry] = data;
			if (!object || count <= 0 || !entry) {
				continue;
			}
			const auto category = Categorize(object);
			if (!category || RejectReason(a_shop,*entry)) {
				continue;
			}
			const char* name = entry->GetDisplayName();
			result[static_cast<std::size_t>(*category)].push_back({ object, count, std::max(0, entry->GetValue()),
				(name && *name) ? name : FormName(object) });
		}
		return result;
	}

	std::int32_t StockCount(const StockByCategory& a_stock)
	{
		std::int32_t total = 0;
		for (const auto& items : a_stock) {
			for (const auto& item : items) {
				total += item.count;
			}
		}
		return total;
	}

	void RemoveFromStock(const Shop& a_shop, RE::TESBoundObject* a_object, std::int32_t a_count)
	{
		if (auto* chest = StockChest(a_shop); chest && a_object && a_count > 0) {
			chest->RemoveItem(a_object, a_count, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
		}
	}

	std::optional<std::string> RejectReason(const Shop& a_shop, RE::InventoryEntryData& a_entry)
	{
		auto* object = a_entry.object;  // GetObject() is renamed by a Windows macro
		if (!object) {
			return std::nullopt;
		}
		const std::string name = [&]() {
			const char* n = a_entry.GetDisplayName();
			return std::string((n && *n) ? n : FormName(object));
		}();
		if (object->GetFormID() == kGoldID) {
			return "Gold can't be put up for sale";
		}
		if (a_entry.IsQuestObject()) {
			return std::format("{} is a quest item and can't be sold", name);
		}
		if (!Categorize(object)) {
			return std::format("{} can't be sold in a shop", name);
		}
		if (a_shop.tier == Tier::ShopBuilding && (a_entry.GetValue() < 0 || a_entry.GetValue() > a_shop.property.Limit()))
			return std::format("{} exceeds the shop value range (0 to {} gold)", name, a_shop.property.Limit());
		if (a_shop.tier==Tier::Storefront && !Trader::Accepts(a_shop.type,*Categorize(object),a_entry.GetValue()))
			return std::format("{} must match the specialty and be worth at most 500 gold",name);
		if (a_shop.tier == Tier::Stall) {
			if (a_entry.IsEnchanted()) {
				return std::format("Market stalls can't sell enchanted items like {}", name);
			}
			if (a_entry.GetValue() > kStallValueCap) {
				return std::format("Market stalls can't sell {}: it's worth more than {} gold", name, kStallValueCap);
			}
		}
		return std::nullopt;
	}

	std::int32_t PlayerGold()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		return player ? player->GetGoldAmount() : 0;
	}

	void GivePlayerGold(std::int32_t a_amount)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* gold = Gold();
		if (player && gold && a_amount > 0) {
			player->AddObjectToContainer(gold, nullptr, a_amount, nullptr);
		}
	}

	bool TakePlayerGold(std::int32_t a_amount)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* gold = Gold();
		if (!player || !gold || PlayerGold() < a_amount) {
			return false;
		}
		if (a_amount > 0) {
			player->RemoveItem(gold, a_amount, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
		}
		return true;
	}

	void BuyLicense(Hold a_hold)
	{
		auto& state = State::Get();
		if (state.HasLicense(a_hold)) {
			return;
		}
		if (!TakePlayerGold(kLicenseCost)) {
			Notify(std::format("A trade license costs {} gold", GoldText(kLicenseCost)));
			return;
		}
		state.licenses |= static_cast<std::uint16_t>(1u << static_cast<int>(a_hold));
		state.AddLedger(Simulation::CurrentHour(), 0, -kLicenseCost, std::format("Bought a trade license for {}", HoldName(a_hold)));
		Notify(std::format("You can now trade in {}. Press the merchant menu key outdoors in {} to set up a stall.", HoldName(a_hold), CityName(a_hold)));
	}

	std::string LeaseRequirements(bool& ready)
	{
		auto& state=State::Get();
		const auto* stall=state.StallOf();
		auto* player=RE::PlayerCharacter::GetSingleton();
		const auto day=Simulation::CurrentHour()/24;
		const auto age=stall && day>=stall->openedDay ? day-stall->openedDay : 0u;
		const auto sales=stall ? stall->lifetimeSales : 0;
		const int speech=player ? static_cast<int>(player->GetActorValue(RE::ActorValue::kSpeech)) : 0;
		ready=state.bypassStorefront || Trader::Eligible(state.xp,sales,speech,age);
		if (state.bypassStorefront) return "Developer override active";
		return std::format("XP {}/250   Stall sales {}/2500 gold\nSpeech {}/30   Days with current stall {}/7",state.xp,sales,speech,age);
	}

	std::uint8_t GuideCity()
	{
		auto& s = State::Get();
		if (auto* owned = s.OwnedShop()) return static_cast<std::uint8_t>(owned->hold);
		if (auto* lease = s.Storefront()) return static_cast<std::uint8_t>(lease->hold);
		return s.guideCity;
	}

	bool CanPurchase(const Shop& shop)
	{
		auto& s = State::Get();
		return shop.tier == Tier::Storefront && !s.OwnedShop() &&
			Merchant::Eligible(s.xp, shop.lifetimeSales, shop.reputation, shop.debt, s.bypassDeed);
	}

	int GuideStep()
	{
		auto& s = State::Get();
		if (s.guideCity >= 5) return 0;
		auto* owned = s.OwnedShop();
		auto* lease = s.Storefront();
		bool ready = false;
		if (!owned && !lease) LeaseRequirements(ready);
		const bool skip = Settings::Get().licenseFromMenu;
		return Merchant::Objective(s.HasLicense(static_cast<Hold>(GuideCity())), s.StallOf() != nullptr,
			ready, skip || (s.advice & 1), lease != nullptr, lease && CanPurchase(*lease),
			skip || (s.advice & 2), owned != nullptr, owned && owned->property.flags);
	}

	void GuideTick()
	{
		// Send periodically so a newly started quest or reloaded VM can recover a missed event.
		auto& s = State::Get();
		if (s.guideCity >= 5) return;
		static auto next = std::chrono::steady_clock::time_point{};
		const auto now = std::chrono::steady_clock::now();
		if (now < next) return;
		next = now + std::chrono::seconds(2);
		auto* data = RE::TESDataHandler::GetSingleton();
		auto* quest = data ? data->LookupForm<RE::TESQuest>(0x825, kPluginFile) : nullptr;
		if (!quest) return;
		if (!quest->IsRunning()) {
			if (!quest->IsCompleted()) quest->Start();
			return;
		}
		const auto step = GuideStep();
		RE::TESObjectREFR* target = nullptr;
		Shop* shop = nullptr;
		if (step == 10 || step == 40 || step == 70) {
			const auto city = GuideCity();
			if (city >= 5) return;
			auto* actor = RE::TESForm::LookupByID<RE::Actor>(kStewards[city]);
			if (actor && !actor->IsDead() && !actor->IsDisabled()) target = actor;
			if (step == 10) s.licenseAsked |= static_cast<std::uint16_t>(1u << city);
		} else if (step == 30) shop = s.StallOf();
		else if (step == 60 || step == 80) shop = s.Storefront();
		else if (step == 90) shop = s.OwnedShop();
		if (shop) target = Counter(*shop);
		if (auto* events = SKSE::GetModCallbackEventSource()) {
			SKSE::ModCallbackEvent event{ "TradeEmpireGuide", "", static_cast<float>(step), target };
			events->SendEvent(&event);
		}
	}

	static bool Overlap(Hold hold, const RE::NiPoint3& pos, float radius)
	{
		for (auto& s : State::Get().shops)
			if (s.hold == hold) {
				auto* ref = Counter(s);
				if (ref && ref->GetPosition().GetDistance(pos) < radius + Merchant::Radius(ref->GetBaseObject() != StallBase())) return true;
			}
		return false;
	}

	void SetUpStall(Hold a_hold, std::optional<Trader::Type> type)
	{
		auto& state = State::Get();
		if (!state.HasLicense(a_hold)) {
			Notify(std::format("You need a trade license for {} first", HoldName(a_hold)));
			return;
		}
		auto* player = RE::PlayerCharacter::GetSingleton();
		const auto tier = type ? Tier::Storefront : Tier::Stall;
		auto* base = CounterBase(tier, false);
		const float radius = Merchant::Radius(tier == Tier::Stall);
		if (!player || !base || MarketCityAt(player) != a_hold || !player->GetParentCell() || player->GetParentCell()->IsInteriorCell()) {
			Notify(std::format("Couldn't set up a stall: {} isn't loaded", kPluginFile));
			return;
		}
		const auto cost=type ? 2000 : kStallPermit;
		if (type) {
			bool ready{};
			auto requirements=LeaseRequirements(ready);
			if (state.Storefront()) { Notify("You already rent a storefront"); return; }
			if (!ready || static_cast<unsigned>(*type)>=Trader::names.size()) { Notify(requirements); return; }
		} else if (state.StallOf()) {
			Notify("You already have a market stall. Pack it up first to move it.");
			return;
		}
		const auto slot = FreeSlot();
		if (!slot) {
			Notify("You can't run any more shops");
			return;
		}
		// The larger Whiterun stand needs more space than the old counter.
		const float angle = player->GetAngleZ();
		auto position = player->GetPosition();
		position.x += std::sin(angle) * radius;
		position.y += std::cos(angle) * radius;
		if (Overlap(a_hold, position, radius) || Coop::PositionOccupied(player, position, radius)) {
			Notify("A shop is already at that spot. Move a little further away.");
			return;
		}
		if (!ChestInSlot(*slot)) { Notify("Missing stock chest. Check TradeEmpire.esp."); return; }
		if (!TakePlayerGold(cost)) {
			Notify(std::format("Opening this shop costs {} gold", GoldText(cost)));
			return;
		}

		auto counter = player->PlaceObjectAtMe(base, true);
		if (!counter) {
			GivePlayerGold(cost);
			Notify("Couldn't set up a stall here");
			return;
		}
		counter->SetPosition(position);
		counter->SetAngle(RE::NiPoint3{ 0.0f, 0.0f, angle + std::numbers::pi_v<float> });

		// Anything left in this chest from an old shop goes to the player rather than on sale.
		if (auto* chest = ChestInSlot(*slot)) {
			auto inventory = chest->GetInventory();
			for (auto& [object, data] : inventory) {
				if (object && data.first > 0) {
					MoveEntry(chest, player, object, data.first, data.second.get());
				}
			}
		}

		Shop shop;
		shop.id = state.nextShopId++;
		shop.uid = NewUid();
		shop.tier = type ? Tier::Storefront : Tier::Stall;
		if (type) shop.type=*type;
		shop.hold = a_hold;
		shop.counterRef = counter->GetFormID();
		shop.stockSlot = *slot;
		shop.openedDay = Simulation::CurrentHour() / 24;
		state.shops.push_back(shop);
		Coop::MarkDirty(shop.uid);
		state.AddLedger(Simulation::CurrentHour(), shop.id, -cost, type ? "Signed a storefront lease" : "Bought a market stall permit");
		Notify(std::format("Opened your {}. Use it to stock it and set prices.", ShopTitle(shop)));
		SKSE::log::info("Stall {} set up in {} (counter {:08X}, slot {})", shop.id, CityName(a_hold), shop.counterRef, *slot);
	}

	void RestoreStall(std::uint32_t a_shopId)
	{
		auto* shop = State::Get().FindShop(a_shopId);
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* base = shop ? CounterBase(shop->tier, false) : nullptr;
		const float radius = Merchant::Radius(shop && shop->tier == Tier::Stall);
		if (!shop || !player || !base || Counter(*shop) || MarketCityAt(player) != shop->hold ||
			!player->GetParentCell() || player->GetParentCell()->IsInteriorCell()) {
			Notify("To restore a missing stall, stand outdoors in its original city.");
			return;
		}
		const float angle = player->GetAngleZ();
		auto pos = player->GetPosition();
		pos.x += std::sin(angle) * radius;
		pos.y += std::cos(angle) * radius;
		if (Overlap(shop->hold, pos, radius) || Coop::PositionOccupied(player, pos, radius)) {
			Notify("Move further away from the party stall before restoring yours.");
			return;
		}
		auto counter = player->PlaceObjectAtMe(base, true);
		if (!counter) {
			Notify("Couldn't restore the stall here");
			return;
		}
		counter->SetPosition(pos);
		counter->SetAngle(RE::NiPoint3{ 0.0f, 0.0f, angle + std::numbers::pi_v<float> });
		shop->counterRef = counter->GetFormID();
		Coop::MarkDirty(shop->uid);
		Notify("Restored your counter. Stock and till are unchanged.");
	}

	bool StockEditing(std::uint32_t id)
	{
		return id != 0 && g_openStockShop == id;
	}

	void OpenStock(std::uint32_t a_shopId)
	{
		auto* shop = State::Get().FindShop(a_shopId);
		auto* chest = shop && IsTending(*shop) ? StockChest(*shop) : nullptr;
		if (!chest) {
			Notify("Couldn't find this shop's stock (is the plugin enabled?)");
			return;
		}
		g_openStockShop = a_shopId;
		ActivateLater(chest);
	}

	void CollectTill(std::uint32_t a_shopId)
	{
		auto* shop = State::Get().FindShop(a_shopId);
		if (!shop || !IsTending(*shop)) {
			return;
		}
		auto amount = shop->till;
		if (shop->debt > 0 && amount > 0) {
			const auto paid = std::min(shop->debt, amount);
			shop->debt -= paid;
			amount -= paid;
			State::Get().AddLedger(Simulation::CurrentHour(), shop->id, -paid, "Paid off what was owed");
		}
		shop->till = 0;
		if (amount <= 0) {
			Notify(shop->debt > 0 ? std::format("The till is empty and you still owe {} gold", shop->debt) : "The till is empty");
			return;
		}
		GivePlayerGold(amount);
		Notify(std::format("Collected {} gold from the till", amount));
	}

	void PackUp(std::uint32_t a_shopId)
	{
		auto& state = State::Get();
		auto* shop = state.FindShop(a_shopId);
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!shop || !player || !IsTending(*shop)) {
			Notify("You must be at your own counter to pack it up.");
			return;
		}
		if (shop->tier == Tier::ShopBuilding) return;
		if (shop->debt>shop->till && PlayerGold()<shop->debt-shop->till) {
			Notify("Cover the outstanding balance before closing this shop");
			return;
		}
		if (!StockChest(*shop) || StockEditing(a_shopId)) { Notify("Stock unavailable"); return; }
		// Stock back to the player.
		if (auto* chest = StockChest(*shop)) {
			auto inventory = chest->GetInventory();
			for (auto& [object, data] : inventory) {
				if (object && data.first > 0) {
					MoveEntry(chest, player, object, data.first, data.second.get());
				}
			}
		}
		// Till, minus anything owed. Debt the till can't cover comes out of the player's purse.
		const auto payout = shop->till - shop->debt;
		if (payout > 0) {
			GivePlayerGold(payout);
		} else if (payout < 0) {
			const auto owed = std::min(-payout, PlayerGold());
			TakePlayerGold(owed);
			if (owed > 0) {
				state.AddLedger(Simulation::CurrentHour(), shop->id, -owed, "Paid what the shop owed");
			}
		}
		if (auto* counter = Counter(*shop)) {
			counter->Disable();
			counter->SetDelete(true);
		}
		const auto title = ShopTitle(*shop);
		Coop::ShopClosed(shop->uid);
		state.AddLedger(Simulation::CurrentHour(), shop->id, std::max(payout, 0), "Closed the shop");
		std::erase_if(state.shops, [a_shopId](const Shop& s) { return s.id == a_shopId; });
		Notify(payout > 0 ? std::format("You packed up your {} and collected {} gold", title, payout) :
		                    std::format("You packed up your {}", title));
	}
}
