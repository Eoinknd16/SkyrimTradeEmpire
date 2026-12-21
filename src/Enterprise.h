#pragma once
#include "Rivals.h"
#include <bit>

namespace ECO::Enterprise
{
	// Original slots and the party preview chest must retain their FormIDs.
	inline constexpr unsigned slots=8+Rivals::none;
	constexpr unsigned Chest(unsigned slot)
	{
		return slot<8 ? 0x810+slot : slot<slots ? 0x830+(slot-8) : 0;
	}
	constexpr unsigned House(Hold hold, unsigned venue)
	{
		return static_cast<unsigned>(hold)<5 && venue>=1 && venue<=2 ?
			2*static_cast<unsigned>(hold)+venue-1 : Rivals::none;
	}
	enum class Report : std::uint8_t { Waiting, Delivered, Full, Empty, Funds, Missing };
	inline constexpr std::array<std::string_view,6> reports{
		"Awaiting dispatch","Delivered","Stock sufficient or shelves full","No eligible surplus","Source till short or in debt","Source unavailable"
	};
	struct Order {
		std::uint64_t source{};
		Category goods{};
		std::uint32_t due{};
		Report status{};
		int last{};
		constexpr bool Valid() const
		{
			return static_cast<unsigned>(goods)<kCategoryCount && static_cast<unsigned>(status)<reports.size() &&
				last>=0 && last<=10 && (source ? due!=0 : due==0);
		}
		constexpr void Finish(std::uint32_t hour, Report result, int count=0)
		{
			status=result; last=count; due=hour+24;
		}
	};
	constexpr int Fee(Hold from, Hold to) { return from==to ? 5 : 20; }
	// Keep five units of the chosen item at source and up to twenty
	// units of the whole category on the receiving shelves.
	constexpr int Load(int available, int stocked, bool space)
	{
		return !space || available<=5 || stocked<0 || stocked>=20 ? 0 :
			std::min({10,available-5,20-stocked});
	}
	struct Reach {
		unsigned count{}, mask{}, upgrades{};
		std::int64_t sold{};
		constexpr void Include(Hold city, std::int64_t sales, bool improved)
		{
			if (static_cast<unsigned>(city)>=5) return;
			++count;
			mask|=1u<<static_cast<unsigned>(city);
			upgrades+=improved;
			sold+=std::clamp<std::int64_t>(sales,0,1000000000);
		}
		constexpr int Cities() const { return std::popcount(mask); }
		constexpr int Step() const
		{
			if (!count) return 10;
			if (sold<1000) return 20;
			if (!upgrades) return 30;
			if (Cities()<2) return 40;
			if (sold<10000) return 50;
			if (Cities()<5) return 60;
			return 100;
		}
		constexpr int Bonus() const { return Cities()==5 ? 20 : Cities()>=2 ? 10 : 0; }
	};
}
