#pragma once
#include "Market.h"
#include <string_view>
#include <cmath>

namespace ECO::Trader
{
	enum class Type : std::uint8_t { General, Smith, Alchemist, Magic, Jeweller, Hunter, Tailor, Tavern };
	inline constexpr std::array<std::string_view,8> names{
		"General goods","Blacksmith","Alchemist","Magic","Jeweller","Fletcher and hunter","Tailor","Tavern"
	};
	constexpr bool Accepts(Type type, Category cat, int value)
	{
		using C=Category;
		if (value<0 || value>500) return false;
		switch(type) {
		case Type::General: return cat==C::Food || cat==C::Misc || cat==C::Hides || cat==C::OreIngots ||
			((cat==C::Weapons || cat==C::Armour) && value<=50);
		case Type::Smith: return cat==C::Weapons || cat==C::Armour || cat==C::OreIngots;
		case Type::Alchemist: return cat==C::Potions || cat==C::Poisons || cat==C::Ingredients;
		case Type::Magic: return cat==C::Magic || cat==C::Books || cat==C::Jewellery;
		case Type::Jeweller: return cat==C::Jewellery || cat==C::OreIngots;
		case Type::Hunter: return cat==C::Arrows || cat==C::Hides || cat==C::Weapons;
		case Type::Tailor: return cat==C::Clothing || cat==C::Hides;
		case Type::Tavern: return cat==C::Food;
		}
		return false;
	}
	constexpr bool Eligible(int xp, std::int64_t sold, int speech, unsigned days)
	{
		return xp>=250 && sold>=2500 && speech>=30 && days>=7;
	}
	constexpr int MaxDays=30;
	inline bool Valid(int index,float v)
	{
		constexpr int limits[]={1000000,100,MaxDays,2};
		return index>=0 && index<4 && std::isfinite(v) && v>=0 && v<=limits[index] && std::floor(v)==v && (index!=2 || v>=1);
	}
}
