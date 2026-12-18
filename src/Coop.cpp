#include "Coop.h"

#include "ItemCodec.h"
#include "Net.h"
#include "Notify.h"
#include "Shops.h"
#include "Simulation.h"
#include "Version.h"

namespace ECO::Coop
{
	namespace
	{
		// Messages (one per line, fields separated by tabs):
		//   SHOP uid rev owner title hold tier markup discount world x y z angle
		//     I count price key        (one line per stack)
		//   CLOSE uid
		//   BUY shopUid purchaseId buyer count paid key
		//   ACK purchaseId
		constexpr char kChannel[] = "tradeempire.shop.v1";

		constexpr RE::FormID kMirrorChestLocal = 0x820;  // make_esp.py MIRROR_CHEST
		constexpr auto       kSendDelay = std::chrono::seconds(3);
		constexpr auto       kHeartbeat = std::chrono::minutes(2);
		constexpr auto       kResendPending = std::chrono::seconds(30);
		constexpr float      kSpawnDistance = 4000.0f;
		constexpr float      kSameSpot = 60.0f;
		constexpr std::size_t kAppliedMax = 2000;

		using Clock = std::chrono::steady_clock;

		std::set<std::uint64_t>                  g_dirty;
		std::map<std::uint64_t, Clock::time_point> g_lastSent;
		Clock::time_point                        g_lastHeartbeat{};
		Clock::time_point                        g_lastPendingSend{};
		Clock::time_point                        g_lastInitTry{};
		bool                                     g_wasConnected{ false };
		std::uint32_t                            g_revSeq{ 0 };

		struct Browsing
		{
			std::uint64_t                       uid{ 0 };
			std::map<std::string, std::int32_t> before;
			std::map<std::string, std::int32_t> quotes; // actual owner quotes when browsing started
			bool                                active{ false };
		} g_browse;

		std::string Clean(std::string_view a_text)
		{
			std::string out(a_text);
			std::ranges::replace_if(out, [](char c) { return c == '\t' || c == '\n' || c == '\r'; }, ' ');
			return out;
		}

		std::vector<std::string_view> Split(std::string_view a_text, char a_sep)
		{
			std::vector<std::string_view> out;
			std::size_t                   start = 0;
			while (start <= a_text.size()) {
				const auto pos = a_text.find(a_sep, start);
				out.push_back(a_text.substr(start, pos == std::string_view::npos ? std::string_view::npos : pos - start));
				if (pos == std::string_view::npos) {
					break;
				}
				start = pos + 1;
			}
			return out;
		}

		template <class T>
		bool Parse(std::string_view a_text, T& a_value)
		{
			if constexpr (std::is_floating_point_v<T>) {
				try {
					a_value = static_cast<T>(std::stod(std::string(a_text)));
					return true;
				} catch (...) {
					return false;
				}
			} else {
				return std::from_chars(a_text.data(), a_text.data() + a_text.size(), a_value).ec == std::errc{};
			}
		}

		std::string WorldID(const RE::TESObjectREFR* a_ref)
		{
			const auto* world = a_ref ? a_ref->GetWorldspace() : nullptr;
			const char* edid = world ? world->GetFormEditorID() : nullptr;
			return edid ? edid : "";
		}

		RE::TESObjectREFR* MirrorChest()
		{
			auto* handler = RE::TESDataHandler::GetSingleton();
			return handler ? handler->LookupForm<RE::TESObjectREFR>(kMirrorChestLocal, kPluginFile) : nullptr;
		}

		void ClearContainer(RE::TESObjectREFR* a_container)
		{
			if (!a_container) {
				return;
			}
			for (int pass = 0; pass < 3; ++pass) {
				auto inventory = a_container->GetInventory();
				if (inventory.empty()) {
					return;
				}
				for (auto& [object, data] : inventory) {
					if (object && data.first > 0) {
						a_container->RemoveItem(object, data.first, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
					}
				}
			}
		}

		void DeleteCounter(RE::FormID a_ref)
		{
			if (auto* ref = a_ref ? RE::TESForm::LookupByID<RE::TESObjectREFR>(a_ref) : nullptr; ref && !ref->IsDeleted()) {
				ref->Disable();
				ref->SetDelete(true);
			}
		}

		// Our stock as party members see it: one line per distinct item, at the party price.
		std::vector<Listing> BuildListing(const Shop& a_shop)
		{
			std::map<std::string, Listing> byKey;
			auto*                          chest = Shops::StockChest(a_shop);
			if (!chest) {
				return {};
			}
			auto inventory = chest->GetInventory();
			for (auto& [object, data] : inventory) {
				auto& [count, entry] = data;
				if (!object || count <= 0 || !entry) {
					continue;
				}
				const auto category = Categorize(object);
				if (!category) {
					continue;
				}
				const auto price = PartyPrice(a_shop, *category, std::max(0, entry->GetValue()));
				const auto add = [&](std::string a_key, std::int32_t a_count) {
					if (a_key.empty() || a_count <= 0) {
						return;
					}
					auto& listing = byKey[a_key];
					listing.key = std::move(a_key);
					listing.count += a_count;
					listing.price = price;
				};
				std::int32_t inLists = 0;
				if (entry->extraLists) {
					for (auto* xList : *entry->extraLists) {
						if (xList) {
							const auto n = std::max(1, xList->GetCount());
							add(ItemCodec::Encode(object, xList), n);
							inLists += n;
						}
					}
				}
				add(ItemCodec::Encode(object, nullptr), count - inLists);
			}
			std::vector<Listing> out;
			for (auto& [key, listing] : byKey) {
				out.push_back(std::move(listing));
			}
			return out;
		}

		void SendShop(const Shop& a_shop)
		{
			auto* counter = Shops::Counter(a_shop);
			if (!counter) {
				return;
			}
			const auto  pos = counter->GetPosition();
			// Revision: wall-clock seconds plus a counter, so it keeps rising across sessions.
			const auto  rev = (static_cast<std::uint64_t>(std::time(nullptr)) << 16) | (g_revSeq++ & 0xFFFF);
			std::string payload = std::format("SHOP\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{:.1f}\t{:.1f}\t{:.1f}\t{:.4f}\n",
				a_shop.uid, rev, Clean(Net::OwnName()), Clean(ShopTitle(a_shop)), static_cast<int>(a_shop.hold),
				static_cast<int>(a_shop.tier), a_shop.markupPercent, a_shop.partyDiscount, Clean(WorldID(counter)),
				pos.x, pos.y, pos.z, counter->GetAngleZ());
			for (const auto& listing : BuildListing(a_shop)) {
				auto line = std::format("I\t{}\t{}\t{}\n", listing.count, listing.price, Clean(listing.key));
				if (payload.size() + line.size() > STRPM::kMaxPayloadBytes - 64) {
					SKSE::log::warn("{}: listing too long to send in full", ShopTitle(a_shop));
					break;
				}
				payload += line;
			}
			if (Net::Broadcast(kChannel, payload)) {
				g_lastSent[a_shop.uid] = Clock::now();
			}
		}

		void SendPending()
		{
			for (const auto& p : State::Get().pending) {
				Net::Broadcast(kChannel, std::format("BUY\t{}\t{}\t{}\t{}\t{}\t{}", p.shopUid, p.id, Clean(Net::OwnName()), p.count, p.paid, Clean(p.key)));
			}
			g_lastPendingSend = Clock::now();
		}

		void MarkAllDirty()
		{
			for (const auto& shop : State::Get().shops) {
				g_dirty.insert(shop.uid);
			}
		}

		// ---------- incoming (game thread) ----------

		void OnShop(const std::vector<std::string_view>& a_head, const std::vector<std::string_view>& a_lines)
		{
			if (a_head.size() < 14) {
				return;
			}
			RemoteShop incoming;
			int        hold{}, tier{};
			if (!Parse(a_head[1], incoming.uid) || !Parse(a_head[2], incoming.rev) || !Parse(a_head[5], hold) ||
				!Parse(a_head[6], tier) || !Parse(a_head[7], incoming.markupPercent) || !Parse(a_head[8], incoming.partyDiscount) ||
				!Parse(a_head[10], incoming.position.x) || !Parse(a_head[11], incoming.position.y) ||
				!Parse(a_head[12], incoming.position.z) || !Parse(a_head[13], incoming.angle)) {
				SKSE::log::warn("Couldn't read a shop listing");
				return;
			}
			auto& state = State::Get();
			if (state.FindShopByUid(incoming.uid)) {
				return;  // one of ours
			}
			incoming.owner = std::string(a_head[3]);
			incoming.title = std::string(a_head[4]);
			incoming.hold = static_cast<Hold>(std::clamp(hold, 0, static_cast<int>(kHoldCount) - 1));
			incoming.tier = static_cast<Tier>(std::clamp(tier, 0, 3));
			incoming.world = std::string(a_head[9]);
			for (std::size_t i = 1; i < a_lines.size(); ++i) {
				const auto f = Split(a_lines[i], '\t');
				Listing    listing;
				if (f.size() >= 4 && f[0] == "I" && Parse(f[1], listing.count) && Parse(f[2], listing.price) && listing.count > 0 && listing.price > 0) {
					listing.key = ItemCodec::Canonical(f[3]);
					incoming.stock.push_back(std::move(listing));
				}
			}

			auto* existing = state.FindRemote(incoming.uid);
			if (!existing) {
				SKSE::log::info("Party shop: {}'s {} ({} stacks)", incoming.owner, incoming.title, incoming.stock.size());
				Notify(std::format("{} has a {} you can buy from", incoming.owner.empty() ? "A party member" : incoming.owner, incoming.title));
				state.remoteShops.push_back(std::move(incoming));
				return;
			}
			if (incoming.rev <= existing->rev) {
				return;
			}
			// Moved? Our copy of the stall goes, and is placed again where it is now.
			if (existing->world != incoming.world || existing->position.GetDistance(incoming.position) > 10.0f) {
				DeleteCounter(existing->counterRef);
				existing->counterRef = 0;
			}
			incoming.counterRef = existing->counterRef;
			*existing = std::move(incoming);
		}

		void OnClose(std::uint64_t a_uid)
		{
			auto& state = State::Get();
			if (auto* shop = state.FindRemote(a_uid)) {
				SKSE::log::info("Party shop closed: {}'s {}", shop->owner, shop->title);
				DeleteCounter(shop->counterRef);
				std::erase_if(state.remoteShops, [a_uid](const RemoteShop& s) { return s.uid == a_uid; });
			}
		}

		void OnBuy(std::uint64_t a_shopUid, std::uint64_t a_purchaseId, std::string a_buyer, std::int32_t a_count, std::int32_t a_paid, std::string a_key)
		{
			auto& state = State::Get();
			auto* shop = state.FindShopByUid(a_shopUid);
			if (!shop) {
				// A shop we've packed up: someone bought from their copy before hearing about it.
				// The gold is still ours; settle it and tell them the shop's gone.
				if (std::ranges::find(state.closedShops, a_shopUid) != state.closedShops.end()) {
					if (std::ranges::find(state.applied, a_purchaseId) == state.applied.end()) {
						state.applied.push_back(a_purchaseId);
						Shops::GivePlayerGold(a_paid);
						Notify(std::format("{} bought {} from your old stall: {} gold", a_buyer.empty() ? "A party member" : a_buyer,
							ItemCodec::DisplayName(a_key), GoldText(a_paid)));
					}
					Net::Broadcast(kChannel, std::format("ACK\t{}", a_purchaseId));
					Net::Broadcast(kChannel, std::format("CLOSE\t{}", a_shopUid));
				}
				return;  // not ours
			}
			if (std::ranges::find(state.applied, a_purchaseId) == state.applied.end()) {
				state.applied.push_back(a_purchaseId);
				while (state.applied.size() > kAppliedMax) {
					state.applied.pop_front();
				}
				const auto removed = ItemCodec::RemoveFrom(Shops::StockChest(*shop), a_key, a_count, nullptr);
				if (removed < a_count) {
					SKSE::log::warn("{} bought {} x{} but only {} were left in stock", a_buyer, a_key, a_count, removed);
				}
				const auto who = a_buyer.empty() ? std::string("A party member") : a_buyer;
				const auto what = a_count > 1 ? std::format("{} x{}", ItemCodec::DisplayName(a_key), a_count) : ItemCodec::DisplayName(a_key);
				Simulation::RecordSale(*shop, a_paid, Simulation::CurrentHour(), std::format("{} bought {}", who, what));
				// Don't add phantom supply when two offline buyers bought the same item.
				if (removed > 0) {
					if (const auto category = Categorize(ItemCodec::DecodeBase(a_key))) {
						Simulation::RecordMarketSale(*shop, *category, removed);
					}
				}
				Notify(std::format("{} bought {} from your {} for {} gold", who, what, ShopTitle(*shop), GoldText(a_paid)));
				MarkDirty(shop->uid);
			}
			Net::Broadcast(kChannel, std::format("ACK\t{}", a_purchaseId));
		}

		void OnAck(std::uint64_t a_purchaseId)
		{
			auto&      state = State::Get();
			const auto it = std::ranges::find(state.pending, a_purchaseId, &PendingPurchase::id);
			if (it == state.pending.end()) {
				return;
			}
			// The owner has taken it out of their stock; until their next listing arrives, take
			// it out of our copy too.
			if (auto* shop = state.FindRemote(it->shopUid)) {
				if (auto listing = std::ranges::find(shop->stock, it->key, &Listing::key); listing != shop->stock.end()) {
					listing->count -= it->count;
				}
				std::erase_if(shop->stock, [](const Listing& l) { return l.count <= 0; });
			}
			state.pending.erase(it);
		}

		void OnMessage(Net::Incoming&& a_in)
		{
			// Network thread: parse the header here, do the work on the game thread.
			SKSE::GetTaskInterface()->AddTask([payload = std::move(a_in.payload)]() {
				const auto lines = Split(payload, '\n');
				if (lines.empty()) {
					return;
				}
				const auto head = Split(lines[0], '\t');
				if (head.empty()) {
					return;
				}
				if (head[0] == "SHOP") {
					OnShop(head, lines);
				} else if (head[0] == "CLOSE" && head.size() >= 2) {
					std::uint64_t uid{};
					if (Parse(head[1], uid)) {
						OnClose(uid);
					}
				} else if (head[0] == "BUY" && head.size() >= 7) {
					std::uint64_t shopUid{}, id{};
					std::int32_t  count{}, paid{};
					if (Parse(head[1], shopUid) && Parse(head[2], id) && Parse(head[4], count) && Parse(head[5], paid) && count > 0) {
						OnBuy(shopUid, id, std::string(head[3]), count, std::max(paid, 0), ItemCodec::Canonical(head[6]));
					}
				} else if (head[0] == "ACK" && head.size() >= 2) {
					std::uint64_t id{};
					if (Parse(head[1], id)) {
						OnAck(id);
					}
				}
			});
		}

		// ---------- browsing ----------

		std::int32_t PendingCount(std::uint64_t a_uid, const std::string& a_key)
		{
			std::int32_t n = 0;
			for (const auto& p : State::Get().pending) {
				if (p.shopUid == a_uid && p.key == a_key) {
					n += p.count;
				}
			}
			return n;
		}

		// Compares the browse chest with how it was: anything taken is bought (or put back
		// if you can't afford it), anything added is handed back.
		void Reconcile()
		{
			if (!g_browse.active) {
				return;
			}
			auto& state = State::Get();
			auto* shop = state.FindRemote(g_browse.uid);
			auto* chest = MirrorChest();
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!chest || !player) {
				return;
			}
			const auto now = ItemCodec::Snapshot(chest);
			std::set<std::string> keys;
			for (const auto& [key, count] : g_browse.before) {
				keys.insert(key);
			}
			for (const auto& [key, count] : now) {
				keys.insert(key);
			}
			for (const auto& key : keys) {
				const auto was = g_browse.before.contains(key) ? g_browse.before.at(key) : 0;
				const auto is = now.contains(key) ? now.at(key) : 0;
				if (is > was) {
					ItemCodec::RemoveFrom(chest, key, is - was, player);
					Notify("You can't put items into someone else's shop");
					continue;
				}
				if (is == was) {
					continue;
				}
				const auto taken = was - is;
				const auto quote = g_browse.quotes.find(key);
				const auto name = ItemCodec::DisplayName(key);
				if (!shop || quote == g_browse.quotes.end() || quote->second <= 0) {
					ItemCodec::RemoveFrom(player, key, taken, chest);
					Notify("This listing is no longer available");
					continue;
				}
				// A listing refresh must not silently change the quote during browsing.
				const auto total = static_cast<std::int64_t>(quote->second) * taken;
				if (total > std::numeric_limits<std::int32_t>::max()) {
					ItemCodec::RemoveFrom(player, key, taken, chest);
					Notify("That purchase is too large");
					continue;
				}
				const auto cost = static_cast<std::int32_t>(total);
				if (!Shops::TakePlayerGold(cost)) {
					ItemCodec::RemoveFrom(player, key, taken, chest);
					Notify(std::format("You can't afford {} ({} gold)", name, GoldText(cost)));
					continue;
				}
				// The listing itself only changes when the owner confirms (OnAck); until then the
				// pending purchase keeps it out of the browse chest.
				PendingPurchase purchase{ NewUid(), shop->uid, key, taken, cost };
				state.pending.push_back(purchase);
				Net::Broadcast(kChannel, std::format("BUY\t{}\t{}\t{}\t{}\t{}\t{}", purchase.shopUid, purchase.id,
											 Clean(Net::OwnName()), purchase.count, purchase.paid, Clean(purchase.key)));
				const auto what = taken > 1 ? std::format("{} x{}", name, taken) : name;
				Notify(std::format("Bought {} for {} gold", what, GoldText(cost)));
			}
			g_browse.before = ItemCodec::Snapshot(chest);
		}

		void EndBrowse()
		{
			if (!g_browse.active) {
				return;
			}
			Reconcile();
			g_browse.active = false;
			ClearContainer(MirrorChest());
		}

		class EventSink final :
			public RE::BSTEventSink<RE::MenuOpenCloseEvent>,
			public RE::BSTEventSink<RE::TESContainerChangedEvent>
		{
		public:
			static EventSink* Get()
			{
				static EventSink singleton;
				return &singleton;
			}

			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (a_event && !a_event->opening && a_event->menuName == RE::ContainerMenu::MENU_NAME) {
					SKSE::GetTaskInterface()->AddTask([]() { EndBrowse(); });
				}
				return RE::BSEventNotifyControl::kContinue;
			}

			RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* a_event, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override
			{
				if (!a_event || !g_browse.active) {
					return RE::BSEventNotifyControl::kContinue;
				}
				const auto* chest = MirrorChest();
				const auto  id = chest ? chest->GetFormID() : 0;
				if (id != 0 && (a_event->oldContainer == id || a_event->newContainer == id)) {
					SKSE::GetTaskInterface()->AddTask([]() { Reconcile(); });
				}
				return RE::BSEventNotifyControl::kContinue;
			}

		private:
			EventSink() = default;
		};

		void SpawnCounters()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* base = Shops::StallBase();
			if (!player || !base || !player->GetParentCell() || player->GetParentCell()->IsInteriorCell()) {
				return;
			}
			const auto world = WorldID(player);
			const auto here = player->GetPosition();
			for (auto& shop : State::Get().remoteShops) {
				if (shop.world.empty() || shop.world != world || here.GetDistance(shop.position) > kSpawnDistance) {
					continue;
				}
				auto* existing = shop.counterRef ? RE::TESForm::LookupByID<RE::TESObjectREFR>(shop.counterRef) : nullptr;
				if (existing && !existing->IsDeleted()) {
					continue;
				}
				auto counter = player->PlaceObjectAtMe(base, true);
				if (!counter) {
					continue;
				}
				counter->SetPosition(shop.position);
				counter->SetAngle(RE::NiPoint3{ 0.0f, 0.0f, shop.angle });
				shop.counterRef = counter->GetFormID();
				SKSE::log::info("Placed {}'s {} in our world ({:08X})", shop.owner, shop.title, shop.counterRef);
			}
		}
	}

	void Install()
	{
		Net::RegisterChannel(kChannel, OnMessage);
		Net::OnPeerJoined([]() {
			SKSE::GetTaskInterface()->AddTask([]() {
				MarkAllDirty();
				SendPending();
			});
		});
		Net::TryInit();
		if (auto* ui = RE::UI::GetSingleton()) {
			ui->AddEventSink<RE::MenuOpenCloseEvent>(EventSink::Get());
		}
		if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
			events->AddEventSink<RE::TESContainerChangedEvent>(EventSink::Get());
		}
		if (!MirrorChest()) {
			SKSE::log::error("{} is missing its browse chest: buying from party shops won't work", kPluginFile);
		}
	}

	void OnGameReady()
	{
		g_browse = {};
		g_dirty.clear();
		g_lastSent.clear();
		g_wasConnected = false;
		ClearContainer(MirrorChest());
		auto& state = State::Get();
		for (auto& shop : state.shops) {
			if (shop.uid == 0) {
				shop.uid = NewUid();
			}
		}
		MarkAllDirty();
	}

	void Tick()
	{
		const auto now = Clock::now();
		if (!Net::IsReady()) {
			if (now - g_lastInitTry > std::chrono::seconds(5)) {
				g_lastInitTry = now;
				Net::TryInit();
			}
			return;
		}
		const bool connected = Net::IsConnected();
		if (connected && !g_wasConnected) {
			Net::DiscoverOwnName();
			MarkAllDirty();
			g_lastPendingSend = {};
		}
		g_wasConnected = connected;

		SpawnCounters();
		if (!connected) {
			return;
		}

		auto& state = State::Get();
		if (now - g_lastHeartbeat > kHeartbeat) {
			g_lastHeartbeat = now;
			MarkAllDirty();
		}
		for (auto it = g_dirty.begin(); it != g_dirty.end();) {
			const auto last = g_lastSent.contains(*it) ? g_lastSent[*it] : Clock::time_point{};
			if (now - last < kSendDelay) {
				++it;
				continue;
			}
			if (auto* shop = state.FindShopByUid(*it)) {
				SendShop(*shop);
			}
			it = g_dirty.erase(it);
		}
		if (!state.pending.empty() && now - g_lastPendingSend > kResendPending) {
			SendPending();
		}
	}

	void MarkDirty(std::uint64_t a_shopUid)
	{
		if (a_shopUid) {
			g_dirty.insert(a_shopUid);
		}
	}

	void ShopClosed(std::uint64_t a_shopUid)
	{
		g_dirty.erase(a_shopUid);
		auto& closed = State::Get().closedShops;
		closed.push_back(a_shopUid);
		while (closed.size() > 200) {
			closed.pop_front();
		}
		Net::Broadcast(kChannel, std::format("CLOSE\t{}", a_shopUid));
	}

	void Browse(std::uint64_t a_uid)
	{
		auto* shop = State::Get().FindRemote(a_uid);
		auto* chest = MirrorChest();
		if (!shop || !chest) {
			Notify("Couldn't open this shop");
			return;
		}
		ClearContainer(chest);
		std::int32_t shown = 0;
		std::map<std::string, std::int32_t> quotes;
		for (const auto& listing : shop->stock) {
			const auto count = listing.count - PendingCount(a_uid, listing.key);
			if (count > 0 && listing.price > 0 && ItemCodec::AddTo(chest, listing.key, count)) {
				shown += count;
				quotes[listing.key] = listing.price;
			}
		}
		if (shown == 0) {
			Notify("There's nothing for sale here right now");
			return;
		}
		g_browse = { a_uid, ItemCodec::Snapshot(chest), std::move(quotes), true };
		SKSE::GetTaskInterface()->AddTask([handle = chest->CreateRefHandle()]() {
			auto  ref = handle.get();
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (ref && player) {
				ref->ActivateRef(player, 0, nullptr, 0, false);
			}
		});
	}

	RemoteShop* RemoteNear(const RE::TESObjectREFR* a_counter)
	{
		if (!a_counter) {
			return nullptr;
		}
		const auto world = WorldID(a_counter);
		const auto pos = a_counter->GetPosition();
		for (auto& shop : State::Get().remoteShops) {
			if (shop.world == world && shop.position.GetDistance(pos) < kSameSpot) {
				return &shop;
			}
		}
		return nullptr;
	}

	std::string RemoteTitle(const RemoteShop& a_shop)
	{
		return std::format("{}'s {}", a_shop.owner.empty() ? "A party member" : a_shop.owner, a_shop.title);
	}
}
