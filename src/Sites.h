#pragma once
#include "Market.h"
#include <cmath>
#include <algorithm>
#include <string_view>

namespace ECO::Sites
{
	enum class Style { Custom, Plain, Table };

	// Only plain tables. Avoid clutter sets, crafting stations and ruined models.
	constexpr bool TableModel(std::string_view file)
	{
		if (!file.ends_with(".nif")) return false;
		file.remove_suffix(4);
		while (!file.empty() && file.back()>='0' && file.back()<='9') file.remove_suffix(1);
		return file=="commontable" || file=="commontablesquare" || file=="commontableround" ||
			file=="nobletable" || file=="farmtable" || file=="furntable" || file=="smalltable" ||
			file=="commontablesmall" || file=="upperclasstable";
	}

	// Respect the surveyed footprint, including objects with an off-centre origin.
	constexpr float ModelScale(bool stand, bool table, int x0, int y0, int z0, int x1, int y1, int z1)
	{
		if (x1<=x0 || y1<=y0 || z1<=z0 || (table && !stand)) return 0;
		const auto w = static_cast<float>(std::max(-x0,x1));
		const auto d = static_cast<float>(std::max(-y0,y1));
		const auto h = static_cast<float>(z1-z0);
		const float scale = std::min({1.f, (stand ? 34.f : 14.f)/w, (stand ? 18.f : 10.f)/d, (stand ? 81.f : 17.f)/h});
		if (scale < 0.2f || (table && (h*scale < 34.f || (x1-x0)*scale < 32.f))) return 0;
		return scale;
	}

	struct Landmark { std::string_view key, name, keeper, pitch; };
	inline constexpr std::array<std::array<Landmark,2>,5> markets{{
		{{ {"belethor","Belethor's","Belethor","General goods frontage"}, {"banneredmare","Bannered Mare","Hulda","Inn forecourt"} }},
		{{ {"whitephial","White Phial","Nurelion","Apothecary frontage"}, {"sadri","Sadri's","Revyn Sadri","Used wares frontage"} }},
		{{ {"pawnedprawn","Pawned Prawn","Bersi Honey-Hand","Canal traders"}, {"beeandbarb","Bee and Barb","Keerava","Inn frontage"} }},
		{{ {"bitsandpieces","Bits and Pieces","Sayma","Sundries frontage"}, {"radiantraiment","Radiant Raiment","Endarie","Cloth traders"} }},
		{{ {"arnleif","Arnleif and Sons","Lisbet","Trading company frontage"}, {"silverbloodinn","Silver-Blood Inn","Kleppr","Inn terrace"} }}
	}};
	// A shared pitch or indoor concession is an agreement with a venue.
	// Its existing door is never stored in the list of spawned objects.
	constexpr bool Available(unsigned city, unsigned anchor, unsigned door, unsigned cell)
	{
		return city < markets.size() && anchor < markets[city].size() && door && cell;
	}
	constexpr bool AtVenue(bool pitch, bool sameMarket, bool interior, unsigned cell,
		unsigned expected, float distance)
	{
		return pitch ? !interior && sameMarket && distance >= 0 && distance <= 450.f :
			interior && expected && cell == expected;
	}
	constexpr bool Occupied(bool pitch, unsigned cell, unsigned otherCell, bool otherPitch)
	{
		return !pitch && !otherPitch && cell && otherCell == cell;
	}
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
	// Only designated curbside locations relative to a verified entrance.
	// Keep the centre line clear and the entire desk within the tending radius.
	struct Bay { float side, forward; std::string_view name; };
	inline constexpr std::array<Bay,6> bays{{
		{-170,152,"left of door"}, {170,152,"right of door"},
		{-252,220,"left court"}, {252,220,"right court"},
		{-156,322,"left outer"}, {156,322,"right outer"}
	}};
	inline constexpr std::array<float,4> reaches{54.f,72.f,90.f,108.f};
	constexpr bool Support(bool desk, float low, float high)
	{
		// Relative to the player's feet indoors and the door landing outside.
		if (desk) return low >= -64 && high <= 64 && high >= low && high-low <= 4;
		return low >= 38 && high <= 106 && high >= low && high-low <= 1.5f;
	}
	constexpr bool InReach(bool desk, float distance, float doorDistance)
	{
		return desk ? distance >= 79 && distance <= 440 && doorDistance >= 150 && doorDistance <= 405 :
			distance >= 50 && distance <= 110;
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
