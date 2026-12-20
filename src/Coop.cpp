#include "Coop.h"

#include "CoopRules.h"
#include "FormKey.h"
#include "ItemCodec.h"
#include "Net.h"
#include "Notify.h"
#include "Shops.h"
#include "Simulation.h"

namespace ECO::Coop
{
	namespace
	{
		// v2 deliberately does not settle v1 optimistic purchases. A mixed version
		// party must upgrade all clients before trading. Never send local FormIDs.
		constexpr char kChannel[] = "tradeempire.shop.v2";
		constexpr auto kSendDelay = std::chrono::seconds(3);
		constexpr auto kHeartbeat = std::chrono::seconds(30);
		constexpr auto kResendPending = std::chrono::seconds(15);
		constexpr float kSpawnDistance = 1500.0f;
		constexpr float kBrowseDistance = 700.0f;
		constexpr std::size_t kReceiptMax = 100000;
		using Clock = std::chrono::steady_clock;

		std::set<std::uint64_t> g_dirty;
		std::map<std::uint64_t, Clock::time_point> g_lastSent;
		std::map<std::uint64_t, STRPM::ConnectionID> g_listingSender;
		std::map<STRPM::ConnectionID, Clock::time_point> g_peers;
		std::map<std::string, STRPM::ConnectionID> g_ownerConnections;
		Clock::time_point g_lastHeartbeat{}, g_lastPendingSend{}, g_lastInitTry{}, g_lastWhoAmI{};
		STRPM::ConnectionID g_connection{};
		std::uint64_t g_revision{};
		struct MarketSnapshot
		{
			Market::State market;
			STRPM::ConnectionID sender{};
			std::uint64_t rev{};
			std::uint32_t receivedDay{};
		};
		std::map<std::string, MarketSnapshot> g_remoteMarkets;
		bool g_marketDirty{ true };
		Clock::time_point g_lastMarketSend{};
		std::uint32_t g_marketDay{};
		std::atomic<std::uint64_t> g_epoch{ 0 };
		std::atomic<bool> g_gameReady{ false };

		std::string Clean(std::string_view a_text)
		{
			std::string out(a_text);
			std::ranges::replace_if(out, [](char c) { return c == '\t' || c == '\n' || c == '\r'; }, ' ');
			return out;
		}

		std::vector<std::string_view> Split(std::string_view a_text, char a_sep)
		{
			std::vector<std::string_view> out;
			std::size_t start = 0;
			while (start <= a_text.size()) {
				const auto pos = a_text.find(a_sep, start);
				out.push_back(a_text.substr(start, pos == std::string_view::npos ? std::string_view::npos : pos - start));
				if (pos == std::string_view::npos) break;
				start = pos + 1;
			}
			return out;
		}

		template <class T>
		bool Parse(std::string_view a_text, T& a_value)
		{
			if constexpr (std::is_floating_point_v<T>) {
				try {
					std::size_t consumed{};
					const std::string token(a_text);
					a_value = static_cast<T>(std::stod(token, &consumed));
					return consumed == token.size() && std::isfinite(a_value);
				} catch (...) { return false; }
			} else {
				const auto [ptr, ec] = std::from_chars(a_text.data(), a_text.data() + a_text.size(), a_value);
				return ec == std::errc{} && ptr == a_text.data() + a_text.size();
			}
		}

		std::string WorldID(const RE::TESObjectREFR* a_ref)
		{
			const auto key = FormKey::From(a_ref ? a_ref->GetWorldspace() : nullptr);
			return key ? key->ToString() : "";
		}

		bool SameLocation(const RemoteShop& a_shop, const RE::TESObjectREFR* a_ref)
		{
			if (!a_ref || a_ref->IsDeleted() || a_shop.position.GetDistance(a_ref->GetPosition()) > 60.0f) return false;
			if (a_shop.trusted) return WorldID(a_ref) == a_shop.world;
			// Old co-saves stored worldspace editor IDs, not portable FormKeys.
			const auto* world = a_ref->GetWorldspace();
			const char* id = world ? world->GetFormEditorID() : nullptr;
			return id && a_shop.world == id;
		}

		void RemoveMirror(RemoteShop& a_shop)
		{
			const auto id = std::exchange(a_shop.counterRef, 0u);
			if (!id || State::Get().ShopForCounter(id)) return;
			auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(id);
			if (!SameLocation(a_shop, ref)) return;
			auto* base = ref->GetBaseObject();
			// Legacy migration must never remove an owned stall or unrelated object.
			if (base == Shops::RemoteStallBase() || base == Shops::CounterBase(Tier::Stall, true) ||
				base == Shops::CounterBase(Tier::Storefront, true) || (!a_shop.trusted && base == Shops::StallBase())) {
				ref->Disable();
				ref->SetDelete(true);
			}
		}

		void ClearMirrors()
		{
			for (auto& shop : State::Get().remoteShops) RemoveMirror(shop);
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
				if (!category || Shops::RejectReason(a_shop,*entry)) {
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

		std::uint64_t NextRevision()
		{
			const auto wall = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
				std::chrono::system_clock::now().time_since_epoch()).count());
			return g_revision = std::max(g_revision + 1, wall);
		}

		bool SendMarket()
		{
			std::string payload = std::format("MARKET\t{}", NextRevision());
			const auto& market = State::Get().market;
			for (const auto& hold : market.pressure) {
				for (const auto pressure : hold) payload += std::format("\t{}", Market::CombinedPressure(pressure));
			}
			return Net::Broadcast(kChannel, payload);
		}

		bool SendShop(const Shop& a_shop)
		{
			auto* counter = Shops::Address(a_shop);
			if (!counter || Net::ConfirmedOwnName().empty()) return false;
			auto world = WorldID(counter);
			// A borrowed venue never spawns a mirror. Prefix the portable address
			// so even an older client cannot place a hall on top of a vanilla door.
			if (a_shop.venue && a_shop.tier != Tier::Stall) {
				const auto cell = FormKey::FromID(a_shop.venueCell);
				if (!a_shop.venueCell || !cell) return false;
				world = "room:" + cell->ToString();
			} else if (a_shop.venue && !world.empty()) {
				world = "pitch:" + world;
			}
			if (world.empty()) return false;
			const auto pos = counter->GetPosition();
			const auto rev = NextRevision();
			std::string payload = std::format("SHOP\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{:.1f}\t{:.1f}\t{:.1f}\t{:.4f}\n",
				a_shop.uid, rev, Clean(Net::ConfirmedOwnName()), Clean(ShopTitle(a_shop)), static_cast<int>(a_shop.hold),
				static_cast<int>(a_shop.tier), a_shop.markupPercent, a_shop.partyDiscount, world, pos.x, pos.y, pos.z, counter->GetAngleZ());
			if (a_shop.tier != Tier::Stall && counter->GetBaseObject() == Shops::CounterBase(a_shop.tier, false))
				payload += "H\t1\n";
			// Optional display-only line. Older clients skip unrecognised listing types.
			if (a_shop.job.due > Simulation::CurrentHour()) {
				const auto n = a_shop.job.Status();
				payload += std::format("J\t{}\t{}\t{}\t{}\n", static_cast<int>(n.goal), static_cast<int>(n.goods), n.target, n.progress);
			}
			for (const auto& listing : BuildListing(a_shop)) {
				const auto line = std::format("I\t{}\t{}\t{}\n", listing.count, listing.price, Clean(listing.key));
				if (payload.size() + line.size() > STRPM::kMaxPayloadBytes - 64) {
					SKSE::log::warn("{}: listing too long to send in full", ShopTitle(a_shop));
					break;
				}
				payload += line;
			}
			return Net::Broadcast(kChannel, payload);
		}

		void SendClosures()
		{
			std::string message = "CLOSED";
			for (const auto uid : State::Get().closedShops) {
				if (message.size() > 2000) {
					Net::Broadcast(kChannel, message);
					message = "CLOSED";
				}
				message += std::format("\t{}", uid);
			}
			if (message != "CLOSED") Net::Broadcast(kChannel, message);
		}

		void SendPending()
		{
			for (const auto& p : State::Get().pending) {
				if (p.owner.empty()) continue; // unverifiable v1 purchase; never replay as a v2 debit
				Net::Broadcast(kChannel, std::format("BUY\t{}\t{}\t{}\t{}\t{}\t{}", p.shopUid, p.id, Clean(p.owner), p.count, p.paid, Clean(p.key)));
			}
			g_lastPendingSend = Clock::now();
		}

		void MarkAllDirty()
		{
			for (const auto& shop : State::Get().shops) g_dirty.insert(shop.uid);
		}

		void OnMarket(const std::vector<std::string_view>& head, const Net::Incoming& in)
		{
			if (head.size() != 2 + kHoldCount * kCategoryCount) return;
			MarketSnapshot snapshot;
			if (!Parse(head[1], snapshot.rev) || !snapshot.rev) return;
			snapshot.sender = in.sender;
			snapshot.receivedDay = Simulation::CurrentHour() / 24;
			std::size_t index = 2;
			for (auto& hold : snapshot.market.pressure) {
				for (auto& pressure : hold) {
					if (!Parse(head[index++], pressure) || pressure < -Market::kMaxPressure || pressure > Market::kMaxPressure) return;
				}
			}
			const auto name = Clean(in.senderName);
			const auto old = g_remoteMarkets.find(name);
			if (old != g_remoteMarkets.end() && !CoopRules::FreshRevision(snapshot.rev, old->second.rev, old->second.sender == in.sender)) return;
			const bool changed = old == g_remoteMarkets.end() || old->second.market.pressure != snapshot.market.pressure ||
				old->second.receivedDay != snapshot.receivedDay;
			g_remoteMarkets[name] = std::move(snapshot);
			if (changed) MarkAllDirty(); // refresh quotes, don't rebroadcast the other player's contribution
		}

		void OnShop(const std::vector<std::string_view>& head, const std::vector<std::string_view>& lines, const Net::Incoming& in)
		{
			if (head.size() != 14) return;
			RemoteShop incoming;
			int hold{}, tier{};
			if (!Parse(head[1], incoming.uid) || !incoming.uid || !Parse(head[2], incoming.rev) ||
				!Parse(head[5], hold) || hold < 0 || hold >= static_cast<int>(kHoldCount) ||
				!Parse(head[6], tier) || (tier != static_cast<int>(Tier::Stall) && tier != static_cast<int>(Tier::Storefront) && tier != static_cast<int>(Tier::ShopBuilding)) ||
				!Parse(head[7], incoming.markupPercent) || !Parse(head[8], incoming.partyDiscount) ||
				!Parse(head[10], incoming.position.x) || !Parse(head[11], incoming.position.y) ||
				!Parse(head[12], incoming.position.z) || !Parse(head[13], incoming.angle) ||
				head[9].empty() || !incoming.rev) return;
			auto& state = State::Get();
			incoming.owner = Clean(in.senderName); // ignore the untrusted claimed owner in the body
			incoming.title = std::string(head[4]);
			incoming.hold = static_cast<Hold>(hold);
			incoming.tier = static_cast<Tier>(tier);
			incoming.world = std::string(head[9]);
			incoming.trusted = true;
			if (state.FindShopByUid(incoming.uid)) {
				SKSE::log::error("Party shop UID collision {} from {}. Use independent saves; refusing to reassign ownership.", incoming.uid, incoming.owner);
				return;
			}
			if (const auto closed = state.remoteClosed.find(incoming.uid); closed != state.remoteClosed.end() &&
				CoopRules::OwnerMatches(closed->second, incoming.owner)) return;
			auto* existing = state.FindRemote(incoming.uid);
			if (existing && existing->trusted && !CoopRules::OwnerMatches(existing->owner, incoming.owner)) {
				SKSE::log::warn("Ignored listing {} from non-owner {}", incoming.uid, incoming.owner);
				return;
			}
			const bool sameConnection = g_listingSender.contains(incoming.uid) && g_listingSender.at(incoming.uid) == in.sender;
			if (existing && !CoopRules::FreshRevision(incoming.rev, existing->rev, sameConnection)) return;
			for (std::size_t i = 1; i < lines.size(); ++i) {
				const auto f = Split(lines[i], '\t');
				Listing listing;
				if (f.size() == 2 && f[0] == "H" && f[1] == "1" && incoming.tier != Tier::Stall) {
					incoming.walkIn = true;
					continue;
				}
				if (f.size() == 5 && f[0] == "J") {
					unsigned goal{}, goods{};
					Contracts::Notice notice;
					if (Parse(f[1], goal) && goal <= 2 && Parse(f[2], goods) && goods < kCategoryCount &&
						Parse(f[3], notice.target) && Parse(f[4], notice.progress)) {
						notice.goal = static_cast<Contracts::Goal>(goal);
						notice.goods = static_cast<Category>(goods);
						if (notice.Valid()) incoming.notice = notice;
					}
					continue;
				}
				if (f.size() == 4 && f[0] == "I" && Parse(f[1], listing.count) && Parse(f[2], listing.price) && listing.count > 0 && listing.price > 0) {
					listing.key = ItemCodec::Canonical(f[3]);
					if (!listing.key.empty()) incoming.stock.push_back(std::move(listing));
				}
			}
			g_listingSender[incoming.uid] = in.sender;
			if (!existing) {
				SKSE::log::info("Party shop {} from authenticated owner {} (connection {}, {} stacks)", incoming.uid, incoming.owner, in.sender, incoming.stock.size());
				Notify(std::format("{} has a {} you can buy from", incoming.owner, incoming.title));
				state.remoteShops.push_back(std::move(incoming));
				return;
			}
			if (!existing->trusted || existing->world != incoming.world || existing->position.GetDistance(incoming.position) > 10.0f) {
				RemoveMirror(*existing);
			}
			incoming.counterRef = existing->counterRef;
			*existing = std::move(incoming);
		}

		void OnClose(std::uint64_t uid, const std::string& owner)
		{
			auto& state = State::Get();
			if (!uid || state.FindShopByUid(uid)) return;
			bool verified = false;
			if (auto* shop = state.FindRemote(uid)) {
				if (shop->trusted && !CoopRules::OwnerMatches(shop->owner, owner)) return;
				verified = shop->trusted;
				RemoveMirror(*shop);
				std::erase_if(state.remoteShops, [uid](const RemoteShop& s) { return s.uid == uid; });
				SKSE::log::info("Party shop {} closed by {}", uid, owner);
			}
			if (state.remoteClosed.size() < 20000 || state.remoteClosed.contains(uid)) {
				// Do not let a different sender replace an existing authenticated tombstone.
				if (verified) state.remoteClosed.insert_or_assign(uid, owner);
				else state.remoteClosed.emplace(uid, owner);
			}
			g_listingSender.erase(uid);
		}

		void SendReceipt(const PurchaseReceipt& receipt)
		{
			Net::Broadcast(kChannel, std::format("RESULT\t{}\t{}\t{}\t{}", receipt.shopUid, receipt.id, Clean(receipt.buyer), receipt.accepted));
		}

		void OnBuy(std::uint64_t uid, std::uint64_t id, const std::string& buyer, std::string_view owner,
			std::int32_t count, std::int32_t paid, std::string key)
		{
			if (!id || !uid || !CoopRules::OwnerMatches(Net::ConfirmedOwnName(), owner)) return;
			auto& state = State::Get();
			if (auto existing = std::ranges::find(state.receipts, id, &PurchaseReceipt::id); existing != state.receipts.end()) {
				if (existing->shopUid == uid && CoopRules::OwnerMatches(existing->buyer, buyer)) SendReceipt(*existing);
				return;
			}
			auto* shop = state.FindShopByUid(uid);
			// A live stock-container UI is not a safe place to modify inventory.
			// The buyer's durable pending request will retry after the menu closes.
			if (shop && Shops::StockEditing(shop->id)) return;
			if (!shop && std::ranges::find(state.closedShops, uid) == state.closedShops.end()) return;
			if (state.receipts.size() >= kReceiptMax) {
				SKSE::log::error("Purchase receipt limit reached; refusing new purchases rather than discarding deduplication history");
				return;
			}
			PurchaseReceipt receipt{ id, uid, buyer, 0 };
			if (shop && !key.empty() && count > 0 && paid > 0) {
				const auto stock = BuildListing(*shop);
				const auto item = std::ranges::find(stock, key, &Listing::key);
				if (item != stock.end() && CoopRules::CanSettle(count, paid, item->count, item->price)) {
					receipt.accepted = std::clamp(ItemCodec::RemoveFrom(Shops::StockChest(*shop), key, count, nullptr), 0, count);
					if (receipt.accepted > 0) {
						const auto gold = item->price * receipt.accepted;
						Simulation::RecordSale(*shop, gold, Simulation::CurrentHour(), std::format("{} bought {}", buyer, ItemCodec::DisplayName(key)));
						if (const auto category = Categorize(ItemCodec::DecodeBase(key))) Simulation::RecordMarketSale(*shop, *category, receipt.accepted, gold, Simulation::CurrentHour());
						Notify(std::format("{} bought {} item(s) for {} gold", buyer, receipt.accepted, GoldText(gold)));
					}
				}
				MarkDirty(uid);
			}
			state.receipts.push_back(std::move(receipt));
			SendReceipt(state.receipts.back());
		}

		void OnResult(std::uint64_t uid, std::uint64_t id, std::string_view buyer, std::int32_t accepted, const std::string& sender)
		{
			if (!CoopRules::OwnerMatches(Net::ConfirmedOwnName(), buyer)) return;
			auto& state = State::Get();
			const auto it = std::ranges::find(state.pending, id, &PendingPurchase::id);
			if (it == state.pending.end() || it->shopUid != uid || !CoopRules::OwnerMatches(it->owner, sender)) return;
			const auto refund = CoopRules::Refund(it->paid, it->count, accepted);
			if (refund < 0) return;
			// Only the confirmed quantity is delivered. Failed decode retains escrow
			// and retries the owner's same durable receipt; no phantom grant/refund.
			if (accepted > 0 && !ItemCodec::AddTo(RE::PlayerCharacter::GetSingleton(), it->key, accepted)) {
				SKSE::log::error("Couldn't deliver confirmed purchase {}; kept it pending", id);
				return;
			}
			if (refund > 0) Shops::GivePlayerGold(refund);
			Notify(std::format("Purchase from {} settled: {} item(s), {} gold refunded", sender, accepted, GoldText(refund)));
			state.pending.erase(it);
		}

		void OnMessage(Net::Incoming&& incoming)
		{
			if (!g_gameReady) return;
			const auto epoch = g_epoch.load();
			SKSE::GetTaskInterface()->AddTask([in = std::move(incoming), epoch]() {
				if (!g_gameReady || g_epoch.load() != epoch || !CoopRules::AcceptSender(Net::LocalConnectionID(), in.sender, in.senderName)) return;
				const auto lines = Split(in.payload, '\n');
				if (lines.empty()) return;
				const auto head = Split(lines[0], '\t');
				if (head.empty()) return;
				const auto sender = Clean(in.senderName);
				// STRPM authenticates the connection and display name, not a durable
				// account. Refuse simultaneous duplicate usernames instead of
				// letting one connection impersonate another shop owner.
				if (sender == Clean(Net::ConfirmedOwnName())) return;
				if (const auto old = g_ownerConnections.find(sender); old != g_ownerConnections.end() &&
					old->second != in.sender && g_peers.contains(old->second) &&
					Clock::now() - g_peers.at(old->second) < std::chrono::seconds(90)) {
					SKSE::log::warn("Duplicate STR name '{}'; ignored second connection {}", sender, in.sender);
					return;
				}
				g_ownerConnections[sender] = in.sender;
				g_peers[in.sender] = Clock::now();
				if (head[0] == "HELLO") {
					MarkAllDirty();
					g_marketDirty = true;
					SendClosures();
					SendPending();
				} else if (head[0] == "MARKET") {
					OnMarket(head, in);
				} else if (head[0] == "SHOP") {
					OnShop(head, lines, in);
				} else if (head[0] == "CLOSED" || head[0] == "CLOSE") {
					for (std::size_t i = 1; i < head.size(); ++i) {
						std::uint64_t uid{};
						if (Parse(head[i], uid)) OnClose(uid, sender);
					}
				} else if (head[0] == "BUY" && head.size() == 7) {
					std::uint64_t uid{}, id{};
					std::int32_t count{}, paid{};
					if (Parse(head[1], uid) && Parse(head[2], id) && Parse(head[4], count) && Parse(head[5], paid) &&
						count > 0 && count <= 1000 && paid > 0) OnBuy(uid, id, sender, head[3], count, paid, ItemCodec::Canonical(head[6]));
				} else if (head[0] == "RESULT" && head.size() == 5) {
					std::uint64_t uid{}, id{};
					std::int32_t accepted{};
					if (Parse(head[1], uid) && Parse(head[2], id) && Parse(head[4], accepted)) OnResult(uid, id, head[3], accepted, sender);
				}
			});
		}

		bool Near(const RemoteShop& shop, float distance)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* cell = player ? player->GetParentCell() : nullptr;
			if (!cell || shop.world.empty()) return false;
			if (cell->IsInteriorCell()) {
				const auto key = FormKey::From(cell);
				return key && shop.tier != Tier::Stall && shop.world == "room:" + key->ToString();
			}
			const auto world = WorldID(player);
			if (world.empty()) return false;
			if (shop.world == "pitch:" + world) return shop.tier == Tier::Stall &&
				player->GetPosition().GetDistance(shop.position) <= Shops::kTendDistance;
			return shop.world == world && player->GetPosition().GetDistance(shop.position) <= distance;
		}

		void SpawnCounters()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) return;
			for (auto& shop : State::Get().remoteShops) {
				if (!shop.trusted || shop.world.starts_with("room:") || shop.world.starts_with("pitch:") ||
					!Near(shop, kSpawnDistance)) continue;
				auto* base = shop.tier != Tier::Stall && !shop.walkIn ?
					Shops::RemoteStallBase() : Shops::CounterBase(shop.tier, true);
				if (!base) continue;
				auto* existing = shop.counterRef ? RE::TESForm::LookupByID<RE::TESObjectREFR>(shop.counterRef) : nullptr;
				if (existing && existing->GetBaseObject() == base && SameLocation(shop, existing) &&
					!State::Get().ShopForCounter(shop.counterRef)) continue;
				RemoveMirror(shop);
				auto counter = player->PlaceObjectAtMe(base, true);
				if (!counter) continue;
				counter->SetPosition(shop.position);
				counter->SetAngle(RE::NiPoint3{ 0.0f, 0.0f, shop.angle });
				shop.counterRef = counter->GetFormID();
				SKSE::log::info("Mirrored shop {} for {} as local party ref {:08X}", shop.uid, shop.owner, shop.counterRef);
			}
		}
	}

	void Install()
	{
		Net::RegisterChannel(kChannel, OnMessage);
		Net::OnPeerJoined([]() {
			const auto epoch = g_epoch.load();
			SKSE::GetTaskInterface()->AddTask([epoch]() {
				if (!g_gameReady || g_epoch.load() != epoch) return;
				MarkAllDirty();
				Net::Broadcast(kChannel, "HELLO");
				SendClosures();
				SendPending();
			});
		});
		Net::TryInit();
	}

	void OnGameLoading()
	{
		g_gameReady = false;
		++g_epoch;
	}

	void OnGameReady()
	{
		++g_epoch;
		g_gameReady = false;
		g_dirty.clear();
		g_lastSent.clear();
		g_listingSender.clear();
		g_peers.clear();
		g_ownerConnections.clear();
		g_remoteMarkets.clear();
		g_marketDirty = true;
		g_marketDay = 0;
		g_lastMarketSend = {};
		g_connection = 0;
		g_lastHeartbeat = g_lastWhoAmI = g_lastPendingSend = {};
		ItemCodec::Reset();
		Net::ResetIdentity();
		auto& state = State::Get();
		for (auto& shop : state.shops) {
			if (!shop.uid) shop.uid = NewUid();
		}
		// Remove legacy visual clones carefully, retaining the actual owner's stall.
		ClearMirrors();
		std::erase_if(state.remoteShops, [](const RemoteShop& shop) { return !shop.trusted; });
		const auto legacy = std::ranges::count_if(state.pending, [](const PendingPurchase& p) { return p.owner.empty(); });
		if (legacy) SKSE::log::warn("{} legacy v1 purchases were not replayed; reconcile these manually with the seller", legacy);
		MarkAllDirty();
		g_gameReady = true;
	}

	void Tick()
	{
		if (!g_gameReady) return;
		const auto now = Clock::now();
		if (!Net::IsReady() && now - g_lastInitTry > std::chrono::seconds(5)) {
			g_lastInitTry = now;
			Net::TryInit();
		}
		const auto connection = Net::LocalConnectionID();
		if (connection != g_connection) {
			ClearMirrors();
			g_connection = connection;
			g_listingSender.clear();
			g_peers.clear();
			g_ownerConnections.clear();
			g_remoteMarkets.clear();
			g_marketDirty = true;
			g_lastMarketSend = {};
			Net::ResetIdentity();
			g_lastWhoAmI = g_lastHeartbeat = g_lastPendingSend = {};
			g_lastSent.clear();
			MarkAllDirty();
			SKSE::log::info("Trade Empire v2 multiplayer connection: {}", connection);
			if (connection) Net::Broadcast(kChannel, "HELLO");
		}
		if (!connection) return;
		if (Net::ConfirmedOwnName().empty() && now - g_lastWhoAmI > std::chrono::seconds(5)) {
			g_lastWhoAmI = now;
			Net::DiscoverOwnName();
		}
		SpawnCounters();
		const auto day = Simulation::CurrentHour() / 24;
		if (day != g_marketDay) {
			g_marketDay = day;
			MarkAllDirty(); // offline cached contributions age even if local supply is unchanged
		}
		if (now - g_lastHeartbeat > kHeartbeat) {
			g_lastHeartbeat = now;
			g_marketDirty = true;
			MarkAllDirty();
			SendClosures();
			Net::Broadcast(kChannel, "PING");
		}
		if (g_marketDirty && now - g_lastMarketSend >= kSendDelay) {
			g_lastMarketSend = now;
			g_marketDirty = !SendMarket();
		}
		for (auto it = g_dirty.begin(); it != g_dirty.end();) {
			const auto last = g_lastSent.contains(*it) ? g_lastSent.at(*it) : Clock::time_point{};
			if (now - last < kSendDelay) { ++it; continue; }
			auto* shop = State::Get().FindShopByUid(*it);
			g_lastSent[*it] = now;
			// Keep failed transmissions dirty: a busy relay or loading cell must not lose updates.
			if (!shop || SendShop(*shop)) it = g_dirty.erase(it);
			else ++it;
		}
		if (now - g_lastPendingSend > kResendPending) SendPending();
	}

	void MarkDirty(std::uint64_t uid)
	{
		if (uid) g_dirty.insert(uid);
	}

	void MarkMarketDirty()
	{
		g_marketDirty = true;
		MarkAllDirty();
	}

	int MarketPressure(Hold hold, Category category)
	{
		std::int64_t total = State::Get().market.Pressure(hold, category);
		if (g_connection && Net::IsConnected()) {
			const auto day = Simulation::CurrentHour() / 24;
			for (const auto& [owner, snapshot] : g_remoteMarkets) {
				const auto age = day >= snapshot.receivedDay ? day - snapshot.receivedDay : 0u;
				total += Market::AgedPressure(snapshot.market.Pressure(hold, category), age);
			}
		}
		return Market::CombinedPressure(total);
	}

	int MarketRate(Hold hold, Category category)
	{
		return Market::RateForPressure(hold, category, MarketPressure(hold, category));
	}

	void ShopClosed(std::uint64_t uid)
	{
		g_dirty.erase(uid);
		g_lastSent.erase(uid);
		auto& closed = State::Get().closedShops;
		if (uid && std::ranges::find(closed, uid) == closed.end()) closed.push_back(uid);
		while (closed.size() > 2000) closed.pop_front();
		Net::Broadcast(kChannel, std::format("CLOSE\t{}", uid));
	}

	bool CanBrowse(const RemoteShop& shop)
	{
		return g_gameReady && shop.trusted && Net::IsConnected() && Near(shop, kBrowseDistance);
	}

	std::int32_t Available(const RemoteShop& shop, const Listing& listing)
	{
		std::int64_t count = listing.count;
		for (const auto& p : State::Get().pending) {
			if (p.shopUid == shop.uid && p.key == listing.key && CoopRules::OwnerMatches(p.owner, shop.owner)) count -= p.count;
		}
		return static_cast<std::int32_t>(std::clamp<std::int64_t>(count, 0, std::numeric_limits<std::int32_t>::max()));
	}

	void RequestPurchase(std::uint64_t uid, std::string key, std::int32_t count, std::int32_t quotedPrice)
	{
		auto& state = State::Get();
		auto* shop = state.FindRemote(uid);
		if (!shop || !CanBrowse(*shop) || Net::ConfirmedOwnName().empty()) {
			Notify("Trade Empire multiplayer is not ready. Check F10 > Party shops.");
			return;
		}
		auto listing = std::ranges::find(shop->stock, key, &Listing::key);
		const auto cost = CoopRules::Cost(count, quotedPrice);
		if (listing == shop->stock.end() || !cost || listing->price != quotedPrice || Available(*shop, *listing) < count) {
			Notify("Stock or price changed. Browse this stall again.");
			return;
		}
		if (state.pending.size() >= 10000 || !ItemCodec::DecodeBase(key) || !Shops::TakePlayerGold(cost)) {
			Notify("Couldn't reserve gold or recreate this item.");
			return;
		}
		PendingPurchase purchase{ NewUid(), uid, std::move(key), count, cost, shop->owner };
		state.pending.push_back(std::move(purchase));
		SendPending();
		Notify(std::format("{} gold reserved. Waiting for {} to confirm your purchase.", GoldText(cost), shop->owner));
	}

	std::vector<std::uint64_t> NearbyShops()
	{
		std::vector<std::uint64_t> ids;
		for (const auto& shop : State::Get().remoteShops) if (CanBrowse(shop)) ids.push_back(shop.uid);
		return ids;
	}

	bool PositionOccupied(const RE::TESObjectREFR* context, const RE::NiPoint3& position, float radius)
	{
		if (!Net::IsConnected()) return false;
		const auto world = WorldID(context);
		for (const auto& shop : State::Get().remoteShops) {
			if (shop.trusted && shop.world == world && shop.position.GetDistance(position) < radius + Merchant::Radius(shop.tier == Tier::Stall)) return true;
		}
		return false;
	}

	std::string Status()
	{
		const auto& state = State::Get();
		const auto now = Clock::now();
		const auto peers = std::ranges::count_if(g_peers, [now](const auto& peer) { return now - peer.second < std::chrono::minutes(2); });
		const auto legacy = std::ranges::count_if(state.pending, [](const PendingPurchase& p) { return p.owner.empty(); });
		return std::format("Trade Empire protocol v2\nSTRPM: {}\nConnection: {}\nIdentity: {}\nActive compatible peers: {}\nKnown party shops: {}\nMarket contributors: {}\nPending purchases: {}{}",
			Net::IsReady() ? "loaded" : "not loaded", Net::IsConnected() ? "connected" : "offline",
			Net::ConfirmedOwnName().empty() ? "awaiting relay" : Net::ConfirmedOwnName(), peers,
			state.remoteShops.size(), g_remoteMarkets.size() + 1, state.pending.size(),
			legacy ? std::format("\n{} legacy purchases need manual reconciliation", legacy) : "");
	}

	std::string RemoteTitle(const RemoteShop& shop)
	{
		return std::format("{}'s {}", shop.owner.empty() ? "A party member" : shop.owner, shop.title);
	}
}
