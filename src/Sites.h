#pragma once
#include "Market.h"
#include <cmath>
#include <string_view>

namespace ECO::Sites
{
	struct Landmark { std::string_view key, name; };
	inline constexpr std::array<std::array<Landmark,2>,5> markets{{
		{{ {"belethor","Belethor's"}, {"banneredmare","Bannered Mare"} }},
		{{ {"whitephial","White Phial"}, {"sadri","Sadri's"} }},
		{{ {"pawnedprawn","Pawned Prawn"}, {"beeandbarb","Bee and Barb"} }},
		{{ {"bitsandpieces","Bits and Pieces"}, {"radiantraiment","Radiant Raiment"} }},
		{{ {"arnleif","Arnleif and Sons"}, {"silverbloodinn","Silver-Blood Inn"} }}
	}};
	// Offsets are measured from the shop door in its outward-facing frame.
	// Keep the centre line free for people leaving the original building.
	struct Plot { float side, forward; std::string_view name; };
	inline constexpr std::array<Plot,6> plots{{
		{-350,300,"left"}, {350,300,"right"},
		{-360,620,"left court"}, {360,620,"right court"},
		{-660,420,"far left"}, {660,420,"far right"}
	}};
	struct Point { float x,y,z; };
	inline Point Offset(Point origin, float angle, float side, float forward)
	{
		const float sn = std::sin(angle), cs = std::cos(angle);
		return {origin.x + cs*side + sn*forward, origin.y - sn*side + cs*forward, origin.z};
	}
	inline bool Inside(float dx, float dy, float dz, float angle)
	{
		const float sn = std::sin(angle), cs = std::cos(angle);
		return std::abs(cs*dx-sn*dy) < 150 && std::abs(sn*dx+cs*dy) < 145 && dz >= -5 && dz < 182;
	}
	constexpr bool Level(float low,float high,bool hall)
	{
		return low <= high && high-low <= (hall ? 10.0f : 5.0f);
	}
	constexpr bool Valid(unsigned anchor,unsigned plot) { return anchor < 2 && plot < plots.size(); }
}
