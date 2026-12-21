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

		// The shop whose stock chest is open in the container menu right now, or 0.
		std::uint32_t g_openStockShop{ 0 };
		// Who the player is talking to, caught when the dialogue menu opens.
		std::string   g_speakerName;
		constexpr std::array<RE::FormID, 5> kStewards{ 0x1A67D, 0x1B134, 0x19DEE, 0x198C2, 0x19904 };
		RE::FormID g_speakerID{};

		RE::TESDataHandler* Data() { return RE::TESDataHandler::GetSingleton(); }

		RE::TESBoundObject* Furniture(bool stand)
		{
			auto* data = Data();
			auto* form = data ? data->LookupForm(stand ? 0x826 : 0x827,kPluginFile) : nullptr;
			return form ? form->As<RE::TESBoundObject>() : nullptr;
		}

		// Dedicated ACTIs use only a model path from Skyrim.esm. Never touch the
		// source container, its contents, or the user's regular fixture bases.
		struct Alternative {
			RE::TESObjectACTI* base{};
			float scale{1}, lift{};
		};
		Alternative simple[2]{}, table{};

		std::string ModelFile(const char* model)
		{
			std::string path(model ? model : "");
			for (auto& ch : path) ch=static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
			return path.substr(path.find_last_of("/\\")+1);
		}

		Alternative* Alternate(bool desk, Sites::Style style)
		{
			if (style == Sites::Style::Table) return desk ? &table : nullptr;
			return style == Sites::Style::Plain ? &simple[desk] : nullptr;
		}

		void PrepareModels()
		{
			auto* data = Data();
			if (!data) return;
			// Bind paths to Trade Empire activators only. Pick the tallest table
			// that still fits, using the form ID to break ties consistently.
			float bestHeight = 0;
			RE::FormID bestID = 0;
			auto* tableBase = data->LookupForm<RE::TESObjectACTI>(0x82A,kPluginFile);
			if (tableBase) {
				for (auto* object : data->GetFormArray<RE::TESObjectSTAT>()) {
					if (!object || object->GetFormID() >= 0x01000000) continue;
					const char* model = object->GetModel();
					if (!Sites::TableModel(ModelFile(model))) continue;
					const auto& lo = object->boundData.boundMin;
					const auto& hi = object->boundData.boundMax;
					const float scale = Sites::ModelScale(true,true,lo.x,lo.y,lo.z,hi.x,hi.y,hi.z);
					const float height = (hi.z-lo.z)*scale;
					if (!scale || height < bestHeight || (height == bestHeight && object->GetFormID() >= bestID)) continue;
					tableBase->SetModel(model);
					table = {tableBase,scale,-lo.z*scale};
					bestHeight = height;
					bestID = object->GetFormID();
				}
				if (table.base) SKSE::log::info("Market table {:08X} at scale {}",bestID,table.scale);
			}
			for (auto* object : data->GetFormArray<RE::TESObjectCONT>()) {
				if (!object || object->GetFormID() >= 0x01000000) continue;
				const char* model = object->GetModel();
				const auto file = ModelFile(model);
				const bool desk = file=="barrel01.nif" || file=="barrel02.nif" || file=="barrelfood01.nif";
				if (!desk && file!="strongbox01.nif") continue;
				auto& choice = simple[desk];
				if (choice.base) continue;
				auto* base = data->LookupForm<RE::TESObjectACTI>(desk ? 0x828 : 0x829,kPluginFile);
				const auto& lo=object->boundData.boundMin;
				const auto& hi=object->boundData.boundMax;
				const float scale=Sites::ModelScale(desk,false,lo.x,lo.y,lo.z,hi.x,hi.y,hi.z);
				if (!base || !scale) continue;
				base->SetModel(model);
				choice={base,scale,-lo.z*scale};
				SKSE::log::info("Plain {} model {} at scale {}",desk?"stand":"till",model,scale);
				if (simple[0].base && simple[1].base) break;
			}
		}

		bool IsFixture(const RE::TESBoundObject* base, bool desk)
		{
			if (!base) return false;
			auto* data = Data();
			return base==Furniture(desk) || (data && (base==data->LookupForm(desk ? 0x828 : 0x829,kPluginFile) ||
				(desk && base==data->LookupForm(0x82A,kPluginFile))));
		}

		RE::TESObjectREFR* ChestInSlot(std::uint32_t a_slot)
		{
			auto* handler = Data();
			if (!handler || a_slot >= kStockSlots) {
				return nullptr;
			}
			return handler->LookupForm<RE::TESObjectREFR>(Enterprise::Chest(a_slot), kPluginFile);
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
							const auto opening=State::Get().opening;
							if (opening<Rivals::none && InsideBranch(opening) &&
								name==Sites::markets[opening/2][opening%2].keeper) {
								Menus::OpenBranch(opening);
								return;
							}
							if (ReviewLease(name)) return;
							const auto& book = State::Get().rivals;
							const auto i = book.target;
							if (i < Rivals::none && book.points >= Rivals::goal && AtRival(i) &&
								name == Sites::markets[i/2][i%2].keeper) {
								Menus::RivalHouse(i);
								return;
							}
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
					!IsFixture(base,true) && !IsFixture(base,false) &&
					base != CounterBase(Tier::Stall, false) && base != CounterBase(Tier::Stall, true) &&
					base != CounterBase(Tier::Storefront, false) && base != CounterBase(Tier::Storefront, true))) {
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
					if (owned && owned->venue && !remote && Counter(*owned) == ref.get()) {
						if (IsTending(*owned)) Menus::OpenShop(owned->id);
						else Notify("Move closer to your registered premises and leave combat.");
						return;
					}
					const auto role = CoopRules::StallAccess(ref->GetBaseObject() == StallBase() || (owned && ref->GetBaseObject() == CounterBase(owned->tier, false)),
						ref->GetBaseObject() == RemoteStallBase() || (remote && ref->GetBaseObject() == CounterBase(remote->tier, true)), owned != nullptr, remote != nullptr,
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
		PrepareModels();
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
		if (!StallBase() || !RemoteStallBase() || !CounterBase(Tier::Stall, false) || !CounterBase(Tier::Stall, true) ||
			!CounterBase(Tier::Storefront, false) || !CounterBase(Tier::Storefront, true) || !ChestInSlot(0)) {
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
		const auto id = tier == Tier::Stall ? (party ? 0x806 : 0x805) : (party ? 0x808 : 0x807);
		auto* data = Data();
		auto* form = data ? data->LookupForm(id, kPluginFile) : nullptr;
		return form ? form->As<RE::TESBoundObject>() : nullptr;
	}

	RE::TESObjectREFR* StockChest(const Shop& a_shop)
	{
		return ChestInSlot(a_shop.stockSlot);
	}

	RE::TESObjectREFR* Counter(const Shop& a_shop)
	{
		auto* ref = a_shop.counterRef ? RE::TESForm::LookupByID<RE::TESObjectREFR>(a_shop.counterRef) : nullptr;
		if (a_shop.venue) {
			// A borrowed door, a vanilla reference or a party object must never be deleted.
			if (!ref || ref->IsDeleted() || (a_shop.counterRef >> 24) != 0xFF ||
				a_shop.counterRef == a_shop.venueDoor || !ref->GetBaseObject()) return nullptr;
			return IsFixture(ref->GetBaseObject(),a_shop.tier == Tier::Stall) ? ref : nullptr;
		}
		if (!ref || ref->IsDeleted() || (ref->GetBaseObject() != StallBase() && ref->GetBaseObject() != CounterBase(a_shop.tier, false))) {
			return nullptr;
		}
		const auto hold = MarketCityAt(ref);
		return hold && *hold == a_shop.hold ? ref : nullptr;
	}

	RE::TESObjectREFR* Address(const Shop& shop)
	{
		if (!shop.venue) return Counter(shop);
		auto* door = RE::TESForm::LookupByID<RE::TESObjectREFR>(shop.venueDoor);
		return door && !door->IsDeleted() && !door->IsDisabled() && door->GetBaseObject() &&
			door->GetBaseObject()->GetFormType() == RE::FormType::Door ? door : nullptr;
	}

	bool IsTending(const Shop& a_shop)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (a_shop.venue) {
			auto* cell = player ? player->GetParentCell() : nullptr;
			if (!cell || player->IsDead() || player->IsInCombat()) return false;
			auto* door = Address(a_shop);
			return Sites::AtVenue(a_shop.tier == Tier::Stall, MarketCityAt(player) == a_shop.hold,
				cell->IsInteriorCell(), cell->GetFormID(), a_shop.venueCell,
				door ? player->GetPosition().GetDistance(door->GetPosition()) : -1.f);
		}
		auto* counter = Counter(a_shop);
		if (!player || !counter || player->IsDead() || player->IsInCombat()) {
			return false;
		}
		if (player->GetWorldspace() != counter->GetWorldspace() || player->GetParentCell() == nullptr) {
			return false;
		}
		if (a_shop.tier != Tier::Stall && counter->GetBaseObject() != StallBase()) {
			const auto d = player->GetPosition() - counter->GetPosition();
			return Sites::Inside(d.x, d.y, d.z, counter->GetAngleZ());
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
		if (s.draft) return static_cast<std::uint8_t>(s.draft->city);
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
		if (s.draft && !lease && !owned) return 50;
		const bool skip = Settings::Get().licenseFromMenu;
		return Merchant::Objective(s.HasLicense(static_cast<Hold>(GuideCity())), s.StallOf() != nullptr,
			ready, skip || (s.advice & 1), lease != nullptr, lease && CanPurchase(*lease),
			skip || (s.advice & 2), owned != nullptr, owned && owned->property.flags);
	}

	static RE::TESObjectREFR* MarketTarget(Hold city);

	bool AtRival(unsigned index)
	{
		auto& s=State::Get();
		auto* player=RE::PlayerCharacter::GetSingleton();
		auto* cell=player ? player->GetParentCell() : nullptr;
		return index<Rivals::none && s.rivals.target==index && cell && cell->IsInteriorCell() &&
			cell->GetFormID()==s.rivalCell && !player->IsDead() && !player->IsInCombat();
	}

	static void RivalGuide(RE::TESDataHandler* data)
	{
		auto& s=State::Get();
		const auto i=s.rivals.target;
		auto* quest=data->LookupForm<RE::TESQuest>(0x82B,kPluginFile);
		if (!quest) return;
		if (!quest->IsRunning()) {
			if (i<Rivals::none) quest->Start();
			return;
		}
		float step=0;
		RE::TESObjectREFR* target=nullptr;
		if (i<Rivals::none) {
			if (s.rivals.points<Rivals::goal) {
				step=10;
				Shop* seller=nullptr;
				for (auto& shop:s.shops)
					if (!seller || shop.hold==Rivals::City(i)) seller=&shop;
				if (seller) target=IsTending(*seller) ? Counter(*seller) : Address(*seller);
			} else {
				step=20;
				if (!AtRival(i) && s.rivalDoor) target=RE::TESForm::LookupByID<RE::TESObjectREFR>(s.rivalDoor);
			}
		}
		if (auto* events=SKSE::GetModCallbackEventSource()) {
			SKSE::ModCallbackEvent event{ "TradeEmpireRivals", "", step, target };
			events->SendEvent(&event);
		}
	}

	static void NetworkGuide(RE::TESDataHandler* data)
	{
		auto& s=State::Get();
		const auto reach=s.Network();
		const bool pending=s.opening<Rivals::none;
		if (!pending && !reach.count && std::ranges::none_of(s.rivals.branches,[](const auto& b){
			return b.share==Rivals::Share::Owner;
		})) return;
		auto* quest=data->LookupForm<RE::TESQuest>(0x82C,kPluginFile);
		if (!quest || quest->IsCompleted()) return;
		if (!quest->IsRunning()) { quest->Start(); return; }
		const int step=reach.Step();
		RE::TESObjectREFR* target=nullptr;
		if (pending && (step==10 || step==40 || step==60)) {
			if (!InsideBranch(s.opening)) target=RE::TESForm::LookupByID<RE::TESObjectREFR>(s.openingDoor);
		} else if (step==20 || step==30 || step==50) {
			for (const auto& shop:s.shops) {
				if (!shop.branch) continue;
				if (IsTending(shop)) { target=Counter(shop); break; }
				if (!target) target=Address(shop);
			}
		}
		if (auto* events=SKSE::GetModCallbackEventSource()) {
			SKSE::ModCallbackEvent event{"TradeEmpireNetwork","",static_cast<float>(step),target};
			events->SendEvent(&event);
		}
	}

	void GuideTick()
	{
		// Send periodically so a newly started quest or reloaded VM can recover a missed event.
		auto& s = State::Get();
		static auto next = std::chrono::steady_clock::time_point{};
		const auto now = std::chrono::steady_clock::now();
		if (now < next) return;
		next = now + std::chrono::seconds(2);
		auto* data = RE::TESDataHandler::GetSingleton();
		if (!data) return;
		RivalGuide(data);
		NetworkGuide(data);
		if (s.guideCity >= 5) return;
		auto* quest = data->LookupForm<RE::TESQuest>(0x825, kPluginFile);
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
		if (shop) {
			target = Address(*shop);
			// A marker on the exterior door would send a merchant back outside.
			if (shop->venue && IsTending(*shop)) {
				if (auto* furniture = Counter(*shop)) target = furniture;
				else if (shop->tier != Tier::Stall) target = nullptr;
			}
		}
		const auto& draft = s.draft;
		if ((step == 20 || step == 50) && !draft) target = MarketTarget(static_cast<Hold>(GuideCity()));
		if (draft && step == 50) {
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* cell = player ? player->GetParentCell() : nullptr;
			target = cell && cell->GetFormID() == draft->cell ? nullptr :
				RE::TESForm::LookupByID<RE::TESObjectREFR>(draft->door);
		}
		if (auto* events = SKSE::GetModCallbackEventSource()) {
			SKSE::ModCallbackEvent event{ "TradeEmpireGuide", "", static_cast<float>(step), target };
			events->SendEvent(&event);
		}
	}

	static bool Overlap(Hold hold, const RE::NiPoint3& pos, float radius)
	{
		for (auto& s : State::Get().shops)
			if (s.hold == hold && (!s.venue || s.tier == Tier::Stall)) {
				auto* ref = Counter(s);
				if (ref && ref->GetPosition().GetDistance(pos) < radius + Merchant::Radius(s.tier == Tier::Stall && ref->GetBaseObject() != StallBase())) return true;
			}
		return false;
	}

	namespace
	{
		std::string PlainName(const char* name)
		{
			std::string result;
			if (name) for (const unsigned char c : std::string_view(name)) {
				if (std::isalnum(c)) result.push_back(static_cast<char>(std::tolower(c)));
			}
			return result;
		}

		struct Door
		{
			RE::FormID id{};
			RE::FormID cell{};
			Sites::Point origin{};
			float yaw{};
		};

		std::array<Door,2> MarketDoors(RE::PlayerCharacter* player, Hold hold)
		{
			std::array<Door,2> doors{};
			auto* tes = RE::TES::GetSingleton();
			const auto city = static_cast<unsigned>(hold);
			if (!tes || city >= Sites::markets.size()) return doors;
			tes->ForEachReferenceInRange(player, 1450.0f, [&](RE::TESObjectREFR* ref) {
				const auto next = RE::BSContainer::ForEachResult::kContinue;
				if (!ref || ref->IsDeleted() || ref->IsDisabled() || !ref->GetBaseObject() ||
					ref->GetBaseObject()->GetFormType() != RE::FormType::Door || ref->GetWorldspace() != player->GetWorldspace()) return next;
				auto* link = ref->extraList.GetByType<RE::ExtraTeleport>();
				if (!link || !link->teleportData) return next;
				auto inside = link->teleportData->linkedDoor.get();
				auto* cell = inside ? inside->GetParentCell() : nullptr;
				if (!cell || !cell->IsInteriorCell()) return next;
				const auto name = PlainName(cell->GetFormEditorID()) + PlainName(cell->GetFullName()) + PlainName(ref->GetName());
				auto* back = inside->extraList.GetByType<RE::ExtraTeleport>();
				if (!back || !back->teleportData || back->teleportData->linkedDoor.get().get() != ref) return next;
				const auto p = ref->GetPosition();
				const auto landing = back->teleportData->position;
				const float dx = landing.x-p.x, dy = landing.y-p.y;
				const bool oriented = dx*dx + dy*dy >= 100 && dx*dx + dy*dy <= 160000;
				for (unsigned i=0; i<doors.size(); ++i) {
					if (name.find(Sites::markets[city][i].key) == std::string::npos) continue;
					if (doors[i].id && doors[i].id <= ref->GetFormID()) continue;
					doors[i] = {ref->GetFormID(), cell->GetFormID(), {p.x,p.y,landing.z},
						oriented ? std::atan2(dx,dy) : 99.f};
				}
				return next;
			});
			return doors;
		}

		// Probe city paving as well as terrain. A missing hit must never become
		// a fallback to the player's feet, especially on Markarth's terraces.
		std::optional<float> Paving(RE::bhkWorld* world, Sites::Point point, float top, bool table = false)
		{
			RE::bhkPickData pick{};
			const auto scale = RE::bhkWorld::GetWorldScale();
			pick.rayInput.from = RE::hkVector4(point.x*scale,point.y*scale,(point.z+top)*scale,0);
			pick.rayInput.to = RE::hkVector4(point.x*scale,point.y*scale,(point.z-96)*scale,0);
			pick.ray = pick.rayInput.to - pick.rayInput.from;
			pick.rayInput.filterInfo.SetCollisionLayer(RE::COL_LAYER::kLOS);
			world->PickObject(pick);
			if (pick.pickFailed || !pick.rayOutput.HasHit() || !pick.rayOutput.rootCollidable) return {};
			const auto layer = pick.rayOutput.rootCollidable->GetCollisionLayer();
			if (layer != RE::COL_LAYER::kStatic && layer != RE::COL_LAYER::kTerrain &&
				layer != RE::COL_LAYER::kGround && layer != RE::COL_LAYER::kStairHelper) return {};
			const float z = point.z + top - (top+96)*pick.rayOutput.hitFraction;
			if (!std::isfinite(z) || std::abs(z-point.z) > (table ? 106.f : 65.f)) return {};
			return z;
		}

		bool Survey(RE::bhkWorld* world, Sites::Point& pos, float yaw, bool hall)
		{
			float low = pos.z+1000, high = pos.z-1000;
			const float w = hall ? 173.f : 124.f;
			const float d = hall ? 164.f : 109.f;
			for (int x=-2; x<=2; ++x) for (int y=-2; y<=2; ++y) {
				auto p = Sites::Offset(pos,yaw,x*w/2,y*d/2);
				auto z = Paving(world,p,hall ? 320.f : 265.f);
				if (!z) return false;
				low = std::min(low,*z);
				high = std::max(high,*z);
				if (!Sites::Level(low,high,hall)) return false;
			}
			auto approach = Paving(world,Sites::Offset(pos,yaw,0,-d-64),200);
			if (!approach || std::abs(*approach-high)>12) return false;
			pos.z = high + 1;
			if (!hall) {
				// WRMarketStand03's origin may sit above its lowest support.
				auto* model = RE::TESForm::LookupByID<RE::TESObjectSTAT>(0x5BEE5);
				if (model) pos.z -= std::clamp<int>(model->boundData.boundMin.z,-120,120);
			}
			return true;
		}
	}

	// Furnishings are optional. Never let a failed survey affect rights, money or stock.
	std::vector<FixtureSite> FixtureSites(const Shop& shop)
	{
		std::vector<FixtureSite> result;
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!shop.venue || !player || !IsTending(shop) || StockEditing(shop.id)) return result;
		const bool desk = shop.tier == Tier::Stall;
		auto* world = player->GetParentCell()->GetbhkWorld();
		if (!world || !Furniture(desk)) {
			SKSE::log::warn("Shop {} missing physics or fixture base. Check TradeEmpire.esp.",shop.id);
			return result;
		}
		const auto feet = player->GetPosition();
		auto* old = Counter(shop);
		unsigned outOfRange{}, overlap{}, noSupport{}, uneven{}, obstructed{};
		const auto test = [&](unsigned index, Sites::Point centre, float yaw, float fromDoor) {
			RE::NiPoint3 pos{centre.x,centre.y,centre.z};
			const float distance = std::hypot(feet.x-pos.x,feet.y-pos.y);
			if (!Sites::InReach(desk,distance,fromDoor)) { ++outOfRange; return; }
			if (old && old->GetPosition().GetDistance(pos) < (desk ? 84.f : 39.f)) { ++overlap; return; }
			if (desk) {
				if (Coop::PositionOccupied(player,pos,48.f)) { ++overlap; return; }
				for (const auto& other : State::Get().shops) {
					if (other.uid == shop.uid || other.hold != shop.hold || other.venue) continue;
					auto* ref = Counter(other);
					if (ref && ref->GetPosition().GetDistance(pos) < 48.f+Merchant::Radius(other.tier==Tier::Stall)) { ++overlap; return; }
				}
			}
			float low = 500, high = -500;
			// Probe the overhang as well as the feet, rejecting gaps, stairs and clutter.
			for (int x=-1; x<=1; ++x) for (int y=-1; y<=1; ++y) {
				auto p = Sites::Offset(centre,yaw,x*(desk ? 36.f : 14.f),y*(desk ? 19.f : 11.f));
				const auto height = Paving(world,p,desk ? 165.f : 132.f,!desk);
				if (!height) { ++noSupport; return; }
				low = std::min(low,*height-centre.z);
				high = std::max(high,*height-centre.z);
				if (!Sites::Support(desk,low,high)) { ++uneven; return; }
			}
			pos.z = centre.z + high + (desk ? -1.f : 0.25f);
			if (desk) {
				auto path = Paving(world,Sites::Offset(centre,yaw,0,-66),165);
				if (!path || std::abs(*path-pos.z)>12.f) { ++obstructed; return; }
			} else {
				// Reject counters on the far side of a wall or display case.
				RE::bhkPickData line{};
				const auto scale = RE::bhkWorld::GetWorldScale();
				line.rayInput.from = RE::hkVector4(feet.x*scale,feet.y*scale,(feet.z+110)*scale,0);
				line.rayInput.to = RE::hkVector4(pos.x*scale,pos.y*scale,(pos.z+12)*scale,0);
				line.ray = line.rayInput.to - line.rayInput.from;
				line.rayInput.filterInfo.SetCollisionLayer(RE::COL_LAYER::kLOS);
				world->PickObject(line);
				if (line.pickFailed || line.rayOutput.HasHit()) { ++obstructed; return; }
			}
			result.push_back({index,pos,yaw});
		};
		if (desk) {
			if (shop.venue > 2) return result;
			const auto door = MarketDoors(player,shop.hold)[shop.venue-1];
			if (!door.id || door.id != shop.venueDoor || door.cell != shop.venueCell || door.yaw==99.f) {
				SKSE::log::info("Stand survey missing entrance or direction for {:08X}",shop.venueDoor);
				return result;
			}
			for (unsigned i=0; i<Sites::bays.size(); ++i) {
				const auto bay = Sites::bays[i];
				const auto point = Sites::Offset(door.origin,door.yaw,bay.side,bay.forward);
				test(i,point,door.yaw+std::numbers::pi_v<float>,std::hypot(bay.side,bay.forward));
			}
		} else {
			const auto yaw = player->GetAngleZ();
			for (unsigned i=0; i<Sites::reaches.size(); ++i)
				test(i,Sites::Offset({feet.x,feet.y,feet.z},yaw,0,Sites::reaches[i]),yaw,0);
		}
		SKSE::log::info("Shop {} {} survey: {} clear positions; range={} overlap={} no support={} height/slope={} blocked={}",
			shop.id,desk ? "stand" : "till",result.size(),outOfRange,overlap,noSupport,uneven,obstructed);
		return result;
	}

	bool PlainAvailable(bool stand) { return simple[stand].base != nullptr; }

	bool TableAvailable() { return table.base != nullptr; }

	Sites::Style CurrentStyle(const Shop& shop)
	{
		auto* ref = Counter(shop);
		if (shop.venue && ref) {
			auto* base = ref->GetBaseObject();
			if (base == table.base) return Sites::Style::Table;
			if (base == simple[shop.tier == Tier::Stall].base) return Sites::Style::Plain;
		}
		return Sites::Style::Custom;
	}

	// A saved reference can have collision without a drawable scene. Check
	// on demand when the player opens Furniture, after cell attachment.
	static bool HasGeometry(RE::NiAVObject* object, unsigned depth)
	{
		if (!object || object->GetAppCulled() || depth > 12) return false;
		if (object->AsGeometry()) return true;
		if (auto* node = object->AsNode()) {
			for (auto& child : node->GetChildren()) {
				if (HasGeometry(child.get(),depth+1)) return true;
			}
		}
		return false;
	}

	std::string FixtureStatus(const Shop& shop)
	{
		auto* ref = Counter(shop);
		if (!ref) return "Packed";
		auto* root = ref->Get3D();
		const bool geometry = HasGeometry(root,0);
		SKSE::log::info("Furniture {:08X} base {:08X} loaded={} geometry={} disabled={}",
			ref->GetFormID(),ref->GetBaseObject()->GetFormID(),root!=nullptr,geometry,ref->IsDisabled());
		if (ref->IsDisabled()) return "Disabled. Try Rebuild here.";
		if (!root) return "Model not loaded. Try Rebuild here or change style.";
		if (!geometry) return "No active shapes. Change style or pack the piece.";
		return "Model loaded. If invisible, try another style.";
	}

	static bool ReplaceFixture(Shop& shop, RE::NiPoint3 position, float yaw, Sites::Style style)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		const bool desk = shop.tier == Tier::Stall;
		auto* alt = Alternate(desk,style);
		if (style != Sites::Style::Custom && (!alt || !alt->base)) return false;
		auto* base = alt ? alt->base : Furniture(desk);
		if (!player || !base || !shop.venue || !IsTending(shop) || StockEditing(shop.id)) return false;
		auto* old = Counter(shop);
		auto placed = player->PlaceObjectAtMe(base,true);
		if (!placed) return false;
		// Reattach the scene at its final transform. Avoid leaving the visual
		// node at the player while Havok has already moved to the selected bay.
		placed->Disable();
		if (alt) {
			position.z += alt->lift;
			placed->SetScale(alt->scale);
		}
		placed->SetPosition(position);
		placed->SetAngle(RE::NiPoint3{0,0,yaw});
		placed->Enable(false);
		if (placed->Get3D()) placed->Update3DPosition(true);
		if (placed->GetPosition().GetDistance(position)>2.f || placed->GetBaseObject()!=base ||
			(placed->GetFormID() >> 24) != 0xFF) {
			placed->Disable();
			placed->SetDelete(true);
			return false;
		}
		shop.counterRef = placed->GetFormID();
		if (old) { old->Disable(); old->SetDelete(true); }
		SKSE::log::info("Fixture {:08X} base {:08X} style={} at ({},{},{})",shop.counterRef,
			base->GetFormID(),static_cast<int>(style),position.x,position.y,position.z);
		return true;
	}

	void Rebuild(std::uint64_t uid, Sites::Style style)
	{
		auto* shop = State::Get().FindShopByUid(uid);
		if (!shop || !shop->venue || !IsTending(*shop) || StockEditing(shop->id)) return;
		auto* old=Counter(*shop);
		auto* player=RE::PlayerCharacter::GetSingleton();
		const bool desk=shop->tier==Tier::Stall;
		if (!old || !player || (desk ? old->GetWorldspace()!=player->GetWorldspace() :
			old->GetParentCell()!=player->GetParentCell())) {
			Notify("Return to the furniture or pack it and choose a new spot.");
			return;
		}
		auto pos=old->GetPosition();
		if (auto* alt = Alternate(desk,CurrentStyle(*shop))) pos.z -= alt->lift;
		if (ReplaceFixture(*shop,pos,old->GetAngleZ(),style))
			Notify("Furniture replaced in place. Your stock and gold are unchanged.");
		else Notify("Could not replace the furniture. Your old setup is unchanged.");
	}

	bool Fit(std::uint64_t uid, const FixtureSite& proposal, Sites::Style style)
	{
		auto* shop = State::Get().FindShopByUid(uid);
		if (!shop || !shop->venue || StockEditing(shop->id)) return false;
		for (const auto& site : FixtureSites(*shop)) {
			if (site.index!=proposal.index || site.position.GetDistance(proposal.position)>1.f ||
				std::abs(site.yaw-proposal.yaw)>0.01f) continue;
			if (!ReplaceFixture(*shop,site.position,site.yaw,style)) break;
			Notify("Activate the stand or till to manage your business.");
			return true;
		}
		Notify("That spot is unavailable. Your business is unchanged.");
		return false;
	}

	void Stow(std::uint64_t uid)
	{
		auto* shop = State::Get().FindShopByUid(uid);
		if (!shop || !shop->venue || StockEditing(shop->id) || !IsTending(*shop)) return;
		if (auto* fixture = Counter(*shop)) {
			fixture->Disable();
			fixture->SetDelete(true);
		}
		shop->counterRef = 0;
		Notify("Furniture packed. Your business stays open.");
	}

	static RE::TESObjectREFR* MarketTarget(Hold city)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player || MarketCityAt(player) != city) return nullptr;
		for (const auto& door : MarketDoors(player,city))
			if (door.id) return RE::TESForm::LookupByID<RE::TESObjectREFR>(door.id);
		return nullptr;
	}

	bool LocateRival(unsigned index)
	{
		if (index>=Rivals::none) return false;
		auto& state=State::Get();
		if (state.rivals.target!=Rivals::none && state.rivals.target!=index) return false;
		auto* player=RE::PlayerCharacter::GetSingleton();
		const auto hold=Rivals::City(index);
		if (!player || player->IsInCombat() || player->IsDead() || MarketCityAt(player)!=hold ||
			!player->GetParentCell() || player->GetParentCell()->IsInteriorCell()) return false;
		const auto door=MarketDoors(player,hold)[index%2];
		if (!door.id || !door.cell) return false;
		state.rivalDoor=door.id;
		state.rivalCell=door.cell;
		return true;
	}

	static bool Taken(RE::FormID cell, std::uint64_t moving)
	{
		for (const auto& other : State::Get().shops)
			if (other.uid != moving && Sites::Occupied(false,cell,other.venueCell,other.tier == Tier::Stall)) return true;
		return false;
	}

	bool SurveyBranch(unsigned index)
	{
		auto& s=State::Get();
		if (index>=Rivals::none || s.rivals.branches[index].share!=Rivals::Share::Owner) return false;
		auto* player=RE::PlayerCharacter::GetSingleton();
		const auto city=Rivals::City(index);
		if (!player || player->IsDead() || player->IsInCombat() || MarketCityAt(player)!=city ||
			!player->GetParentCell() || player->GetParentCell()->IsInteriorCell()) return false;
		const auto door=MarketDoors(player,city)[index%2];
		if (!door.id || !door.cell) return false;
		if (auto* existing=s.BranchAt(index)) {
			if (Taken(door.cell,existing->uid) || StockEditing(existing->id)) return false;
			if (existing->venueCell!=door.cell && Counter(*existing)) {
				Notify("Pack the old till before changing the linked room.");
				return false;
			}
			existing->venueDoor=door.id;
			existing->venueCell=door.cell;
			Coop::MarkDirty(existing->uid);
			return true;
		}
		s.opening=index;
		s.openingDoor=door.id;
		s.openingCell=door.cell;
		return true;
	}

	bool InsideBranch(unsigned index)
	{
		auto& s=State::Get();
		auto* player=RE::PlayerCharacter::GetSingleton();
		auto* cell=player ? player->GetParentCell() : nullptr;
		return index<Rivals::none && s.opening==index && s.openingDoor && cell && cell->IsInteriorCell() &&
			cell->GetFormID()==s.openingCell && !player->IsDead() && !player->IsInCombat();
	}

	std::uint32_t Commission(unsigned index)
	{
		auto& s=State::Get();
		if (!InsideBranch(index) || s.rivals.branches[index].share!=Rivals::Share::Owner || s.BranchAt(index)) return 0;
		const auto city=Rivals::City(index);
		if (!s.HasLicense(city)) return 0;
		Shop* shop=nullptr;
		for (auto& current:s.shops) {
			if (current.tier==Tier::Stall) continue;
			if (current.HouseIndex()!=index && current.venueCell!=s.openingCell) continue;
			if (current.HouseIndex()!=index || current.venueCell!=s.openingCell || StockEditing(current.id) ||
				!StockChest(current) || shop) return 0;
			// A permanent personal shop remains the caravan headquarters.
			if (current.tier!=Tier::Storefront) {
				Notify("Your deed already covers this room. Move that shop before opening a separate branch.");
				return 0;
			}
			shop=&current;
		}
		if (!shop) {
			const auto slot=FreeSlot();
			auto* chest=slot ? ChestInSlot(*slot) : nullptr;
			if (!chest) { Notify("Stock room unavailable. Check the updated TradeEmpire.esp."); return 0; }
			// Never list leftovers from a mismatched save.
			for (auto& [object,data]:chest->GetInventory()) {
				if (object && data.first>0) MoveEntry(chest,RE::PlayerCharacter::GetSingleton(),object,data.first,data.second.get());
			}
			shop=&s.shops.emplace_back();
			shop->id=s.nextShopId++;
			shop->uid=NewUid();
			shop->stockSlot=*slot;
			shop->openedDay=Simulation::CurrentHour()/24;
			shop->hold=city;
			shop->venue=static_cast<std::uint8_t>(index%2+1);
		}
		shop->branch=true;
		shop->tier=Tier::ShopBuilding;
		shop->venueDoor=s.openingDoor;
		shop->venueCell=s.openingCell;
		if (s.draft && s.draft->cell==s.openingCell) s.draft.reset();
		s.ClearOpening();
		Coop::MarkDirty(shop->uid);
		s.AddLedger(Simulation::CurrentHour(),shop->id,0,"Opened branch under existing buyout");
		return shop->id;
	}

	// Move only plain goods directly between the two persistent stock rooms.
	// No escrow copies, item reconstruction or synthetic sales.
	void Supply(Shop& destination,std::uint32_t hour)
	{
		using Enterprise::Report;
		auto& r=destination.order;
		if (!destination.branch || !r.source || hour<r.due || StockEditing(destination.id)) return;
		auto& state=State::Get();
		auto* source=state.FindShopByUid(r.source);
		if (!source || source==&destination || source->branch || source->stockSlot==destination.stockSlot) {
			r.Finish(hour,Report::Missing);
			return;
		}
		if (StockEditing(source->id)) return;
		const int fee=Enterprise::Fee(source->hold,destination.hold);
		if (source->debt || source->till<fee) { r.Finish(hour,Report::Funds); return; }
		auto* from=StockChest(*source);
		auto* to=StockChest(destination);
		if (!from || !to || from==to) { r.Finish(hour,Report::Missing); return; }
		auto shelves=to->GetInventory();
		int stocked=0;
		unsigned distinct=0;
		for (const auto& [item,data]:shelves) {
			if (!item || data.first<=0) continue;
			++distinct;
			if (Categorize(item)==r.goods) stocked+=std::min(data.first,20);
		}
		if (stocked>=20) { r.Finish(hour,Report::Full); return; }
		RE::TESBoundObject* chosen=nullptr;
		int units=0, before=0;
		bool full=false;
		for (auto& [item,data]:from->GetInventory()) {
			auto& entry=data.second;
			if (!item || !entry || data.first<=5 || Categorize(item)!=r.goods ||
				entry->IsEnchanted() || RejectReason(*source,*entry) || RejectReason(destination,*entry)) continue;
			bool special=false;
			if (entry->extraLists) for (auto* list:*entry->extraLists) if (list) { special=true; break; }
			if (special) continue;
			const auto found=shelves.find(item);
			const int existing=found!=shelves.end()?std::max(0,found->second.first):0;
			if (!existing && distinct>=destination.property.Capacity()) { full=true; continue; }
			const auto n=Enterprise::Load(data.first,stocked,true);
			if (n>units || (n==units && chosen && item->GetFormID()<chosen->GetFormID())) {
				units=n; chosen=item; before=existing;
			}
		}
		if (!chosen) { r.Finish(hour,full?Report::Full:Report::Empty); return; }
		from->RemoveItem(chosen,units,RE::ITEM_REMOVE_REASON::kStoreInContainer,nullptr,to);
		const auto after=to->GetInventory();
		const auto found=after.find(chosen);
		const int delivered=found==after.end()?0:std::clamp(found->second.first-before,0,units);
		Coop::MarkDirty(source->uid);
		Coop::MarkDirty(destination.uid);
		if (!delivered) { r.Finish(hour,Report::Empty); return; }
		source->till-=fee;
		r.Finish(hour,Report::Delivered,delivered);
		const auto text=std::format("{} x{} from {} to {}",FormName(chosen),delivered,ShopTitle(*source),ShopTitle(destination));
		state.AddLedger(hour,source->id,-fee,text);
		state.AddLedger(hour,destination.id,0,text);
	}

	void Remit()
	{
		auto& s=State::Get();
		if (!RE::PlayerCharacter::GetSingleton()) return;
		int total=0;
		for (auto& shop:s.shops) {
			if (!shop.branch || !shop.property.Has(Merchant::Clerk) || StockEditing(shop.id) || shop.debt || shop.till<=150) continue;
			const int amount=std::min(shop.till-150,1000000-total);
			if (amount<=0) break;
			shop.till-=amount;
			total+=amount;
			s.AddLedger(Simulation::CurrentHour(),shop.id,-amount,"Clerk sent takings to owner");
		}
		if (total) GivePlayerGold(total);
		Notify(std::format("Clerks sent {} gold. Each keeps 150 for wages.",GoldText(total)));
	}

	std::vector<Site> AvailableSites(Hold hold, Tier tier, std::uint64_t moving)
	{
		std::vector<Site> result;
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player || MarketCityAt(player) != hold || !player->GetParentCell() ||
			player->GetParentCell()->IsInteriorCell() || static_cast<unsigned>(hold) >= Sites::markets.size()) return result;
		auto* world = player->GetParentCell()->GetbhkWorld();
		// A venue uses its own floor and requires no Havok survey.
		const auto doors = MarketDoors(player,hold);
		const bool hall = tier != Tier::Stall;
		const float radius = Merchant::Radius(!hall);
		// List existing venues first, independently of cart clearance and player distance to a plot.
		for (unsigned i=0; i<doors.size(); ++i) {
			const auto& door = doors[i];
			if (!Sites::Available(static_cast<unsigned>(hold),i,door.id,door.cell)) continue;
			if (hall && Taken(door.cell,moving)) continue;
			result.push_back({door.id,i,0,{door.origin.x,door.origin.y,door.origin.z},0,door.cell});
		}
		const auto venues = result.size();
		unsigned range{}, occupied{}, terrain{};
		for (unsigned i=0; i<doors.size(); ++i) {
			const auto& door = doors[i];
			if (hall || !world || !door.id || door.yaw == 99.f) continue;
			for (unsigned j=0; j<Sites::plots.size(); ++j) {
				const auto& plot = Sites::plots[j];
				auto point = Sites::Offset(door.origin,door.yaw,plot.side,plot.forward);
				const float yaw = std::atan2(point.x-door.origin.x, point.y-door.origin.y);
				RE::NiPoint3 position{point.x,point.y,point.z};
				const float distance = player->GetPosition().GetDistance(position);
				if (distance < radius || distance > 1250) { ++range; continue; }
				if (Overlap(hold,position,radius) || Coop::PositionOccupied(player,position,radius)) { ++occupied; continue; }
				if (!Survey(world,point,yaw,hall)) { ++terrain; continue; }
				position.z = point.z;
				result.push_back({door.id,i,j,position,yaw});
			}
		}
		SKSE::log::info("Market survey in {}: landmark refs {:08X}, {:08X}; {} venues, {} carts; cart exclusions range={} overlap={} ground={}",
			CityName(hold), doors[0].id, doors[1].id, venues, result.size()-venues,range,occupied,terrain);
		return result;
	}

	static bool ConfirmSite(Hold hold,Tier tier,const Site& proposed, std::uint64_t moving = 0)
	{
		for (const auto& current : AvailableSites(hold,tier,moving)) {
			if (current.cell != proposed.cell) continue;
			if (current.door == proposed.door && current.anchor == proposed.anchor && current.plot == proposed.plot &&
				current.position.GetDistance(proposed.position) < 1.f && std::abs(current.yaw-proposed.yaw)<0.001f) return true;
		}
		Notify("Site blocked or out of range. Return to the market and choose again.");
		return false;
	}

	void CancelLease() { State::Get().draft.reset(); }

	void RequestLease(Hold city, Trader::Type type, const Site& site)
	{
		if (!site.cell || !ConfirmSite(city,Tier::Storefront,site)) return;
		State::Get().draft = LeaseDraft{city,type,site.anchor,site.door,site.cell};
		const auto& place = Sites::markets[static_cast<unsigned>(city)][site.anchor];
		Notify(std::format("Enter {} and speak to {} or open Rent storefront inside.", place.name,place.keeper));
	}

	bool ReviewLease(std::string_view speaker)
	{
		const auto& draft = State::Get().draft;
		if (!draft) return false;
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* cell = player ? player->GetParentCell() : nullptr;
		const auto& d = *draft;
		if (!cell || !cell->IsInteriorCell() || cell->GetFormID() != d.cell) return false;
		const auto& venue = Sites::markets[static_cast<unsigned>(d.city)][d.anchor];
		if (!speaker.empty() && speaker != venue.keeper) return false;
		Menus::PresentTerms(d.city,d.type,d.anchor,d.door,d.cell);
		return true;
	}

	static bool Signing(Hold city, std::optional<Trader::Type> type, const Site& site)
	{
		const auto& draft = State::Get().draft;
		if (!draft || !type || draft->city != city || draft->type != *type ||
			draft->cell != site.cell || draft->door != site.door || draft->anchor != site.anchor) return false;
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* cell = player ? player->GetParentCell() : nullptr;
		return cell && !player->IsInCombat() && !player->IsDead() &&
			Sites::AtVenue(false,false,cell->IsInteriorCell(),cell->GetFormID(),site.cell,0) && !Taken(site.cell,0);
	}

	static void AssignVenue(Shop& shop, const Site& site)
	{
		shop.venue = site.cell ? static_cast<std::uint8_t>(site.anchor+1) : 0;
		shop.venueDoor = site.cell ? site.door : 0;
		shop.venueCell = site.cell;
	}

	void SetUpStall(Hold a_hold, std::optional<Trader::Type> type, const Site& site)
	{
		auto& state = State::Get();
		if (!state.HasLicense(a_hold)) {
			Notify(std::format("You need a trade license for {} first", HoldName(a_hold)));
			return;
		}
		auto* player = RE::PlayerCharacter::GetSingleton();
		const auto tier = type ? Tier::Storefront : Tier::Stall;
		auto* base = CounterBase(tier, false);
		if (type && !Signing(a_hold,type,site)) {
			Notify("Return to the agreed premises to sign. No gold taken.");
			return;
		}
		if (!player || !player->GetParentCell() || (!site.cell && !base) ||
			(!type && (MarketCityAt(player) != a_hold || player->GetParentCell()->IsInteriorCell()))) {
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
			Notify("You already have a stall. Choose site from its menu to move it.");
			return;
		}
		const auto slot = FreeSlot();
		if (!slot) {
			Notify("You can't run any more shops");
			return;
		}
		if (!type && !ConfirmSite(a_hold, tier, site)) return;
		if (!ChestInSlot(*slot)) { Notify("Missing stock chest. Check TradeEmpire.esp."); return; }
		if (!TakePlayerGold(cost)) {
			Notify(std::format("Opening this shop costs {} gold", GoldText(cost)));
			return;
		}

		RE::FormID placed{};
		if (!site.cell) {
			auto counter = player->PlaceObjectAtMe(base, true);
			if (!counter) {
				GivePlayerGold(cost);
				Notify("Couldn't set up a stall here");
				return;
			}
			counter->SetPosition(site.position);
			counter->SetAngle(RE::NiPoint3{ 0.0f, 0.0f, site.yaw });

			if (counter->GetPosition().GetDistance(site.position) > 5.f) {
				counter->Disable();
				counter->SetDelete(true);
				GivePlayerGold(cost);
				Notify("Could not place the shop. Your gold has been returned.");
				return;
			}
			placed = counter->GetFormID();
		}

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
		shop.counterRef = placed;
		AssignVenue(shop,site);
		if (type) CancelLease();
		shop.stockSlot = *slot;
		shop.openedDay = Simulation::CurrentHour() / 24;
		state.shops.push_back(shop);
		Coop::MarkDirty(shop.uid);
		state.AddLedger(Simulation::CurrentHour(), shop.id, -cost, type ? "Signed a storefront lease" : "Bought a market stall permit");
		if (shop.venue) Notify(type ? "Lease signed. Face a clear table and choose My storefront, then Premises > Furniture." :
			"Pitch granted. Stand by the entrance and choose My stall, then Premises > Furniture.");
		else Notify(std::format("Opened your {}. Open the merchant menu here to stock it.", ShopTitle(shop)));
		SKSE::log::info("Stall {} set up in {} (counter {:08X}, slot {})", shop.id, CityName(a_hold), shop.counterRef, *slot);
	}

	void RestoreStall(std::uint64_t uid, const Site& site)
	{
		auto& state = State::Get();
		auto* shop = state.FindShopByUid(uid);
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!shop || shop->branch || !player || StockEditing(shop->id) || !ConfirmSite(shop->hold,shop->tier,site,uid)) return;
		auto* base = CounterBase(shop->tier, false);
		auto* old = Counter(*shop);
		if ((!base && !site.cell) || !StockChest(*shop)) { Notify("Check the Trade Empire plugin and assets."); return; }
		if (!shop->venue && old && old->GetBaseObject() != StallBase() && shop->tier != Tier::Stall && IsTending(*shop)) {
			Notify("Step outside the building before moving it.");
			return;
		}
		RE::FormID placed{};
		if (!site.cell) {
			auto counter = player->PlaceObjectAtMe(base, true);
			if (!counter) { Notify("Could not place the new premises."); return; }
			counter->SetPosition(site.position);
			counter->SetAngle(RE::NiPoint3{0,0,site.yaw});
			if (counter->GetPosition().GetDistance(site.position) > 5.f) {
				counter->Disable();
				counter->SetDelete(true);
				Notify("Could not reach that plot. Your old site is unchanged.");
				return;
			}
			placed = counter->GetFormID();
		}
		shop->counterRef = placed;
		AssignVenue(*shop,site);
		if (old) { old->Disable(); old->SetDelete(true); }
		Coop::MarkDirty(uid);
		state.AddLedger(Simulation::CurrentHour(), shop->id, 0, "Moved to a market plot");
		Notify("Business relocated. Your stock and till are unchanged.");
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
