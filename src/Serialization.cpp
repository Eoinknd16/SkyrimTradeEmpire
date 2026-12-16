#include "Serialization.h"

#include "State.h"

namespace ECO::Serialization
{
	namespace
	{
		constexpr std::uint32_t kUniqueID = 'ECON';
		constexpr std::uint32_t kRecordState = 'ESTA';
		constexpr std::uint32_t kStateVersion = 1;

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
			}

			Write(a_intfc, static_cast<std::uint32_t>(state.ledger.size()));
			for (const auto& line : state.ledger) {
				Write(a_intfc, line.hour);
				Write(a_intfc, line.shopId);
				Write(a_intfc, line.gold);
				WriteString(a_intfc, line.text);
			}
			SKSE::log::info("Saved {} shop(s), {} ledger line(s)", state.shops.size(), state.ledger.size());
		}

		bool LoadState(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version)
		{
			if (a_version != kStateVersion) {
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
