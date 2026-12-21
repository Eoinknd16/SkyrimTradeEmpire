#include "Serialization.h"

#include "State.h"

namespace ECO::Serialization
{
	namespace
	{
		constexpr std::uint32_t kUniqueID = 'ECON';
		constexpr std::uint32_t kRecordState = 'ESTA';
		constexpr std::uint32_t kStateVersion = 13;  // 2: shop uid + party discount, party shops, purchases; 3: trade licenses; 4: regional supply; 5: authenticated shops and receipts

		template <class T>
		bool Write(SKSE::SerializationInterface* a_intfc, const T& a_value)
		{
			return a_intfc->WriteRecordData(&a_value, sizeof(T));
		}

		template <class T>
		bool Read(SKSE::SerializationInterface* a_intfc, T& a_value)
		{
			return a_intfc->ReadRecordData(&a_value, sizeof(T)) == sizeof(T);
		}

		bool WriteString(SKSE::SerializationInterface* a_intfc, const std::string& a_text)
		{
			const auto size = static_cast<std::uint16_t>(std::min<std::size_t>(a_text.size(), 0xFFFF));
			return Write(a_intfc, size) && (size == 0 || a_intfc->WriteRecordData(a_text.data(), size));
		}

		bool ReadString(SKSE::SerializationInterface* a_intfc, std::string& a_text)
		{
			std::uint16_t size{};
			if (!Read(a_intfc, size)) {
				return false;
			}
			a_text.resize(size);
			return size == 0 || a_intfc->ReadRecordData(a_text.data(), size) == size;
		}

		void OnSave(SKSE::SerializationInterface* a_intfc)
		{
			const auto& state = State::Get();
			if (!a_intfc->OpenRecord(kRecordState, kStateVersion)) {
				SKSE::log::error("Couldn't save: no record");
				return;
			}
			Write(a_intfc, state.seed);
			Write(a_intfc, state.lastHour);
			Write(a_intfc, static_cast<std::uint8_t>(state.started));
			Write(a_intfc, state.xp);
			Write(a_intfc, state.xpProgress);
			Write(a_intfc, state.nextShopId);

			Write(a_intfc, static_cast<std::uint32_t>(state.shops.size()));
			for (const auto& shop : state.shops) {
				Write(a_intfc, shop.id);
				Write(a_intfc, static_cast<std::uint8_t>(shop.tier));
				Write(a_intfc, static_cast<std::uint8_t>(shop.hold));
				Write(a_intfc, shop.counterRef);
				Write(a_intfc, shop.stockSlot);
				Write(a_intfc, shop.till);
				Write(a_intfc, shop.debt);
				Write(a_intfc, shop.markupPercent);
				Write(a_intfc, shop.reputation);
				Write(a_intfc, shop.weekSales);
				Write(a_intfc, shop.lifetimeSales);
				Write(a_intfc, shop.repProgress);
				Write(a_intfc, shop.openedDay);
				Write(a_intfc, shop.emptyDays);
				Write(a_intfc, shop.customersToday);
				Write(a_intfc, shop.awaySales);
				Write(a_intfc, shop.awayItems);
				Write(a_intfc, shop.uid);
				Write(a_intfc, shop.partyDiscount);
			}

			Write(a_intfc, static_cast<std::uint32_t>(state.ledger.size()));
			for (const auto& line : state.ledger) {
				Write(a_intfc, line.hour);
				Write(a_intfc, line.shopId);
				Write(a_intfc, line.gold);
				WriteString(a_intfc, line.text);
			}

			Write(a_intfc, static_cast<std::uint32_t>(state.remoteShops.size()));
			for (const auto& shop : state.remoteShops) {
				Write(a_intfc, shop.uid);
				Write(a_intfc, shop.rev);
				WriteString(a_intfc, shop.owner);
				WriteString(a_intfc, shop.title);
				Write(a_intfc, static_cast<std::uint8_t>(shop.hold));
				Write(a_intfc, static_cast<std::uint8_t>(shop.tier));
				Write(a_intfc, shop.markupPercent);
				Write(a_intfc, shop.partyDiscount);
				WriteString(a_intfc, shop.world);
				Write(a_intfc, shop.position.x);
				Write(a_intfc, shop.position.y);
				Write(a_intfc, shop.position.z);
				Write(a_intfc, shop.angle);
				Write(a_intfc, shop.counterRef);
				Write(a_intfc, static_cast<std::uint32_t>(shop.stock.size()));
				for (const auto& listing : shop.stock) {
					WriteString(a_intfc, listing.key);
					Write(a_intfc, listing.count);
					Write(a_intfc, listing.price);
				}
			}

			Write(a_intfc, static_cast<std::uint32_t>(state.pending.size()));
			for (const auto& p : state.pending) {
				Write(a_intfc, p.id);
				Write(a_intfc, p.shopUid);
				WriteString(a_intfc, p.key);
				Write(a_intfc, p.count);
				Write(a_intfc, p.paid);
			}

			Write(a_intfc, static_cast<std::uint32_t>(state.applied.size()));
			for (const auto id : state.applied) {
				Write(a_intfc, id);
			}
			Write(a_intfc, static_cast<std::uint32_t>(state.closedShops.size()));
			for (const auto id : state.closedShops) {
				Write(a_intfc, id);
			}
			Write(a_intfc, state.licenses);
			Write(a_intfc, state.licenseAsked);
			for (const auto& hold : state.market.pressure) {
				for (const auto supply : hold) {
					Write(a_intfc, supply);
				}
			}
			// Appended schema v5 preserves the byte layout of versions 1-4.
			for (const auto& shop : state.remoteShops) {
				Write(a_intfc, static_cast<std::uint8_t>(shop.trusted));
			}
			for (const auto& p : state.pending) {
				WriteString(a_intfc, p.owner);
			}
			Write(a_intfc, static_cast<std::uint32_t>(state.receipts.size()));
			for (const auto& receipt : state.receipts) {
				Write(a_intfc, receipt.id);
				Write(a_intfc, receipt.shopUid);
				WriteString(a_intfc, receipt.buyer);
				Write(a_intfc, receipt.accepted);
			}
			Write(a_intfc, static_cast<std::uint32_t>(state.remoteClosed.size()));
			for (const auto& [uid, owner] : state.remoteClosed) {
				Write(a_intfc, uid);
				WriteString(a_intfc, owner);
			}
			Write(a_intfc,state.extraDays);
			Write(a_intfc,static_cast<std::uint8_t>(state.bypassStorefront));
			for (auto& shop : state.shops) Write(a_intfc,static_cast<std::uint8_t>(shop.type));
			// v7 appends property records in the same order as the shop vector.
			Write(a_intfc, static_cast<std::uint8_t>(state.bypassDeed));
			Write(a_intfc, state.guideCity);
			Write(a_intfc, state.advice);
			for (const auto& shop : state.shops) {
				Write(a_intfc, shop.property.flags);
				Write(a_intfc, shop.property.lastSales);
				Write(a_intfc, shop.property.lastCharges);
			}
			Write(a_intfc, state.trip.due);
			Write(a_intfc, state.trip.destination);
			Write(a_intfc, state.trip.goods);
			Write(a_intfc, state.trip.cost);
			Write(a_intfc, state.trip.payout);
			Write(a_intfc, state.trip.guarded);
			Write(a_intfc, state.trip.completed);
			Write(a_intfc, state.trip.profit);
			for (const auto& town : state.towns) Write(a_intfc, town.prosperity);
			for (const auto& stake : state.stakes) {
				Write(a_intfc, stake.due);
				Write(a_intfc, stake.balance);
				Write(a_intfc, stake.last);
			}
			for (const auto& shop : state.shops) {
				if (!Contracts::Job::Fields(shop.job, [a_intfc](const auto& field) { return Write(a_intfc, field); })) {
					SKSE::log::error("Could not save merchant contracts");
					return;
				}
			}
			// Append only. Never resolve a borrowed door into an owned activator.
			for (const auto& shop : state.shops) {
				Write(a_intfc, shop.venue);
				Write(a_intfc, shop.venueDoor);
				Write(a_intfc, shop.venueCell);
			}
			Write(a_intfc, state.draft.has_value());
			if (state.draft) {
				const auto& d = *state.draft;
				Write(a_intfc,d.city);
				Write(a_intfc,d.type);
				Write(a_intfc,d.anchor);
				Write(a_intfc,d.door);
				Write(a_intfc,d.cell);
			}
			const auto& book = state.rivals;
			Write(a_intfc,book.target);
			Write(a_intfc,book.deadline);
			Write(a_intfc,book.points);
			Write(a_intfc,state.rivalDoor);
			Write(a_intfc,state.rivalCell);
			for (const auto& b : book.branches) {
				Write(a_intfc,b.share);
				Write(a_intfc,b.policy);
				Write(a_intfc,b.due);
				Write(a_intfc,b.balance);
				Write(a_intfc,b.last);
				Write(a_intfc,b.weeks);
				Write(a_intfc,b.lockedUntil);
			}
			Write(a_intfc,state.opening);
			Write(a_intfc,state.openingDoor);
			Write(a_intfc,state.openingCell);
			for (const auto& shop:state.shops) {
				Write(a_intfc,static_cast<std::uint8_t>(shop.branch));
				const auto& order=shop.order;
				Write(a_intfc,order.source);
				Write(a_intfc,order.goods);
				Write(a_intfc,order.due);
				Write(a_intfc,order.status);
				Write(a_intfc,order.last);
			}
			for (const auto& c:state.rivals.competition) {
				Write(a_intfc,c.pressure);
				Write(a_intfc,c.until);
			}
			SKSE::log::info("Saved {} shop(s), {} party shop(s), {} pending purchase(s)", state.shops.size(), state.remoteShops.size(), state.pending.size());
		}

		bool LoadState(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version)
		{
			if (a_version < 1 || a_version > kStateVersion) {
				SKSE::log::warn("Save data version {} isn't supported", a_version);
				return false;
			}
			auto& state = State::Get();
			std::uint8_t started{};
			if (!Read(a_intfc, state.seed) || !Read(a_intfc, state.lastHour) || !Read(a_intfc, started) ||
				!Read(a_intfc, state.xp) || !Read(a_intfc, state.xpProgress) || !Read(a_intfc, state.nextShopId)) {
				return false;
			}
			state.started = started != 0;

			std::uint32_t shopCount{};
			if (!Read(a_intfc, shopCount) || shopCount > 1000) {
				return false;
			}
			for (std::uint32_t i = 0; i < shopCount; ++i) {
				Shop         shop;
				std::uint8_t tier{}, hold{};
				if (!Read(a_intfc, shop.id) || !Read(a_intfc, tier) || !Read(a_intfc, hold) || !Read(a_intfc, shop.counterRef) ||
					!Read(a_intfc, shop.stockSlot) || !Read(a_intfc, shop.till) || !Read(a_intfc, shop.debt) ||
					!Read(a_intfc, shop.markupPercent) || !Read(a_intfc, shop.reputation) || !Read(a_intfc, shop.weekSales) ||
					!Read(a_intfc, shop.lifetimeSales) || !Read(a_intfc, shop.repProgress) || !Read(a_intfc, shop.openedDay) ||
					!Read(a_intfc, shop.emptyDays) || !Read(a_intfc, shop.customersToday) || !Read(a_intfc, shop.awaySales) ||
					!Read(a_intfc, shop.awayItems)) {
					return false;
				}
				if (a_version >= 2 && (!Read(a_intfc, shop.uid) || !Read(a_intfc, shop.partyDiscount))) {
					return false;
				}
				shop.tier = static_cast<Tier>(tier);
				shop.hold = static_cast<Hold>(std::min<std::uint8_t>(hold, static_cast<std::uint8_t>(kHoldCount) - 1));
				// Placed stalls are created references (0xFF......); load-order-dependent IDs get fixed up.
				RE::FormID resolved{};
				shop.counterRef = (shop.counterRef != 0 && a_intfc->ResolveFormID(shop.counterRef, resolved)) ? resolved : 0;
				state.shops.push_back(shop);
			}

			std::uint32_t lineCount{};
			if (!Read(a_intfc, lineCount) || lineCount > 10000) {
				return false;
			}
			for (std::uint32_t i = 0; i < lineCount; ++i) {
				LedgerLine line;
				if (!Read(a_intfc, line.hour) || !Read(a_intfc, line.shopId) || !Read(a_intfc, line.gold) || !ReadString(a_intfc, line.text)) {
					return false;
				}
				state.ledger.push_back(std::move(line));
			}
			while (state.ledger.size() > kLedgerMax) {
				state.ledger.pop_front();
			}
			if (a_version < 2) {
				return true;  // shop uids are filled in by Coop::OnGameReady
			}

			std::uint32_t remoteCount{};
			if (!Read(a_intfc, remoteCount) || remoteCount > 1000) {
				return false;
			}
			for (std::uint32_t i = 0; i < remoteCount; ++i) {
				RemoteShop   shop;
				std::uint8_t hold{}, tier{};
				std::uint32_t stockCount{};
				if (!Read(a_intfc, shop.uid) || !Read(a_intfc, shop.rev) || !ReadString(a_intfc, shop.owner) ||
					!ReadString(a_intfc, shop.title) || !Read(a_intfc, hold) || !Read(a_intfc, tier) ||
					!Read(a_intfc, shop.markupPercent) || !Read(a_intfc, shop.partyDiscount) || !ReadString(a_intfc, shop.world) ||
					!Read(a_intfc, shop.position.x) || !Read(a_intfc, shop.position.y) || !Read(a_intfc, shop.position.z) ||
					!Read(a_intfc, shop.angle) || !Read(a_intfc, shop.counterRef) || !Read(a_intfc, stockCount) || stockCount > 5000) {
					return false;
				}
				shop.hold = static_cast<Hold>(std::min<std::uint8_t>(hold, static_cast<std::uint8_t>(kHoldCount) - 1));
				shop.tier = static_cast<Tier>(std::min<std::uint8_t>(tier, 3));
				RE::FormID resolved{};
				shop.counterRef = (shop.counterRef != 0 && a_intfc->ResolveFormID(shop.counterRef, resolved)) ? resolved : 0;
				for (std::uint32_t j = 0; j < stockCount; ++j) {
					Listing listing;
					if (!ReadString(a_intfc, listing.key) || !Read(a_intfc, listing.count) || !Read(a_intfc, listing.price)) {
						return false;
					}
					shop.stock.push_back(std::move(listing));
				}
				state.remoteShops.push_back(std::move(shop));
			}

			std::uint32_t pendingCount{};
			if (!Read(a_intfc, pendingCount) || pendingCount > 10000) {
				return false;
			}
			for (std::uint32_t i = 0; i < pendingCount; ++i) {
				PendingPurchase p;
				if (!Read(a_intfc, p.id) || !Read(a_intfc, p.shopUid) || !ReadString(a_intfc, p.key) || !Read(a_intfc, p.count) || !Read(a_intfc, p.paid)) {
					return false;
				}
				state.pending.push_back(std::move(p));
			}

			std::uint32_t appliedCount{};
			if (!Read(a_intfc, appliedCount) || appliedCount > 100000) {
				return false;
			}
			for (std::uint32_t i = 0; i < appliedCount; ++i) {
				std::uint64_t id{};
				if (!Read(a_intfc, id)) {
					return false;
				}
				state.applied.push_back(id);
			}
			std::uint32_t closedCount{};
			if (!Read(a_intfc, closedCount) || closedCount > 10000) {
				return false;
			}
			for (std::uint32_t i = 0; i < closedCount; ++i) {
				std::uint64_t id{};
				if (!Read(a_intfc, id)) {
					return false;
				}
				state.closedShops.push_back(id);
			}
			if (a_version >= 3 && (!Read(a_intfc, state.licenses) || !Read(a_intfc, state.licenseAsked))) {
				return false;
			}
			// Versions 1-3 start with normal supply; their existing records are unchanged.
			if (a_version >= 4) {
				for (auto& hold : state.market.pressure) {
					for (auto& supply : hold) {
						if (!Read(a_intfc, supply)) {
							return false;
						}
						supply = std::clamp<std::int32_t>(supply, -Market::kMaxPressure, Market::kMaxPressure);
					}
				}
			}
			if (a_version >= 5) {
				for (auto& shop : state.remoteShops) {
					std::uint8_t trusted{};
					if (!Read(a_intfc, trusted)) return false;
					shop.trusted = trusted != 0;
				}
				for (auto& p : state.pending) {
					if (!ReadString(a_intfc, p.owner)) return false;
				}
				std::uint32_t count{};
				if (!Read(a_intfc, count) || count > 100000) return false;
				for (std::uint32_t i = 0; i < count; ++i) {
					PurchaseReceipt receipt;
					if (!Read(a_intfc, receipt.id) || !Read(a_intfc, receipt.shopUid) ||
						!ReadString(a_intfc, receipt.buyer) || !Read(a_intfc, receipt.accepted)) return false;
					state.receipts.push_back(std::move(receipt));
				}
				if (!Read(a_intfc, count) || count > 20000) return false;
				for (std::uint32_t i = 0; i < count; ++i) {
					std::uint64_t uid{};
					std::string owner;
					if (!Read(a_intfc, uid) || !ReadString(a_intfc, owner)) return false;
					state.remoteClosed.emplace(uid, std::move(owner));
				}
			}
			if (a_version>=6) {
				std::uint8_t bypass{};
				if (!Read(a_intfc,state.extraDays) || state.extraDays>100000 || !Read(a_intfc,bypass)) return false;
				state.bypassStorefront=bypass!=0;
				for (auto& shop : state.shops) {
					std::uint8_t type{};
					if (!Read(a_intfc,type) || type>=Trader::names.size()) return false;
					shop.type=static_cast<Trader::Type>(type);
				}
			}
			if (a_version >= 7) {
				std::uint8_t bypass{};
				if (!Read(a_intfc, bypass) || bypass > 1) return false;
				state.bypassDeed = bypass != 0;
				if (!Read(a_intfc, state.guideCity) || (state.guideCity >= 5 && state.guideCity != 255) ||
					!Read(a_intfc, state.advice) || state.advice > 3) return false;
				for (auto& shop : state.shops) {
					auto& p = shop.property;
					if (!Read(a_intfc, p.flags) || !Read(a_intfc, p.lastSales) ||
						!Read(a_intfc, p.lastCharges) || !p.Valid()) return false;
				}
			}
			if (a_version >= 8) {
				auto& trip = state.trip;
				if (!Read(a_intfc, trip.due) ||
					!Read(a_intfc, trip.destination) ||
					!Read(a_intfc, trip.goods) ||
					!Read(a_intfc, trip.cost) ||
					!Read(a_intfc, trip.payout) ||
					!Read(a_intfc, trip.guarded) ||
					!Read(a_intfc, trip.completed) ||
					!Read(a_intfc, trip.profit) || !trip.Valid()) return false;
			}
			if (a_version >= 9) {
				for (auto& town : state.towns) {
					if (!Read(a_intfc, town.prosperity) || !town.Valid()) return false;
				}
				for (auto& stake : state.stakes) {
					if (!Read(a_intfc, stake.due) || !Read(a_intfc, stake.balance) ||
						!Read(a_intfc, stake.last) || !stake.Valid()) return false;
				}
				for (auto& shop : state.shops) {
					if (!Contracts::Job::Fields(shop.job, [a_intfc](auto& field) { return Read(a_intfc, field); }) ||
						!shop.job.Valid()) return false;
				}
			}
			if (a_version >= 10) {
				for (auto& shop : state.shops) {
					RE::FormID door{}, cell{};
					if (!Read(a_intfc, shop.venue) || !Read(a_intfc, door) ||
						!Read(a_intfc, cell) || shop.venue > 2) return false;
					if (!shop.venue) continue;
					// v11 uses the existing counter slot for the optional, plugin-owned furniture.
					if ((a_version == 10 && shop.counterRef) || static_cast<unsigned>(shop.hold) >= 5) return false;
					RE::FormID resolved{};
					if (door && a_intfc->ResolveFormID(door, resolved)) shop.venueDoor = resolved;
					if (cell && a_intfc->ResolveFormID(cell, resolved)) shop.venueCell = resolved;
				}
				bool pending{};
				if (!Read(a_intfc,pending)) return false;
				if (pending) {
					LeaseDraft d{};
					RE::FormID door{}, cell{};
					if (!Read(a_intfc,d.city) || !Read(a_intfc,d.type) || !Read(a_intfc,d.anchor) ||
						!Read(a_intfc,door) || !Read(a_intfc,cell)) return false;
					if (static_cast<unsigned>(d.city)<5 && d.anchor<2 && static_cast<unsigned>(d.type)<Trader::names.size() &&
						door && cell && a_intfc->ResolveFormID(door,d.door) && a_intfc->ResolveFormID(cell,d.cell) &&
						!state.Storefront()) state.draft = d;
				}
			}
			if (a_version>=12) {
				Rivals::Book book;
				RE::FormID door{}, cell{};
				bool ok=Read(a_intfc,book.target) && Read(a_intfc,book.deadline) &&
					Read(a_intfc,book.points) && Read(a_intfc,door) && Read(a_intfc,cell);
				for (auto& b : book.branches) {
					ok=ok && Read(a_intfc,b.share) && Read(a_intfc,b.policy) && Read(a_intfc,b.due) &&
						Read(a_intfc,b.balance) && Read(a_intfc,b.last) && Read(a_intfc,b.weeks) && Read(a_intfc,b.lockedUntil);
				}
				if (ok && book.Valid()) {
					state.rivals=book;
					if (book.target!=Rivals::none && door && cell) {
						a_intfc->ResolveFormID(door,state.rivalDoor);
						a_intfc->ResolveFormID(cell,state.rivalCell);
					}
				} else SKSE::log::warn("Invalid rivalry data. Keeping the original shops.");
			}
			if (a_version>=13) {
				unsigned index{};
				RE::FormID door{},cell{};
				if (!Read(a_intfc,index) || !Read(a_intfc,door) || !Read(a_intfc,cell)) return false;
				if (index<Rivals::none && state.rivals.branches[index].share==Rivals::Share::Owner &&
					door && cell && a_intfc->ResolveFormID(door,state.openingDoor) &&
					a_intfc->ResolveFormID(cell,state.openingCell)) state.opening=index;
				std::array<bool,Enterprise::slots> used{};
				std::array<bool,Rivals::none> offices{};
				for (auto& shop:state.shops) {
					std::uint8_t branch{};
					auto& order=shop.order;
					if (!Read(a_intfc,branch) || branch>1 || !Read(a_intfc,order.source) ||
						!Read(a_intfc,order.goods) || !Read(a_intfc,order.due) ||
						!Read(a_intfc,order.status) || !Read(a_intfc,order.last)) return false;
					if (shop.stockSlot>=used.size() || used[shop.stockSlot]) return false;
					used[shop.stockSlot]=true;
					if (branch) {
						const auto house=shop.HouseIndex();
						if (house>=Rivals::none || offices[house] || shop.tier!=Tier::ShopBuilding) return false;
						offices[house]=true;
						shop.branch=true;
					}
					if (!branch || !order.Valid() || order.source==shop.uid) order={};
				}
				for (auto& c:state.rivals.competition) {
					if (!Read(a_intfc,c.pressure) || !Read(a_intfc,c.until) || !c.Valid()) c={};
				}
			}
			return true;
		}

		void OnLoad(SKSE::SerializationInterface* a_intfc)
		{
			State::Get().Reset();
			std::uint32_t type{}, version{}, length{};
			while (a_intfc->GetNextRecordInfo(type, version, length)) {
				if (type == kRecordState) {
					if (!LoadState(a_intfc, version)) {
						SKSE::log::error("Couldn't read the save data; starting fresh");
						State::Get().Reset();
					} else {
						SKSE::log::info("Loaded {} shop(s)", State::Get().shops.size());
					}
				} else {
					SKSE::log::warn("Unknown save record {:08X}", type);
				}
			}
		}

		void OnRevert(SKSE::SerializationInterface*)
		{
			State::Get().Reset();
		}
	}

	void Register()
	{
		auto* serialization = SKSE::GetSerializationInterface();
		serialization->SetUniqueID(kUniqueID);
		serialization->SetSaveCallback(OnSave);
		serialization->SetLoadCallback(OnLoad);
		serialization->SetRevertCallback(OnRevert);
	}
}
