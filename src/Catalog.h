#pragma once

#include "Market.h"

// Fixed game data: item categories, holds, and what each hold's customers want.
namespace ECO
{
	std::string_view CategoryName(Category a_category);
	std::string_view HoldName(Hold a_hold);   // "Whiterun", "Eastmarch" ...
	std::string_view CityName(Hold a_hold);   // "Whiterun", "Windhelm" ...

	// Which category an item sells as, or nothing for things that can't be sold in a shop
	// (gold, keys, quest items are checked separately).
	std::optional<Category> Categorize(const RE::TESBoundObject* a_item);

	// NPC customers a day for a category in a hold, before competition (design: customer pool).
	float CustomerPool(Hold a_hold, Category a_category);

	// Who sells trade licenses in a hold, and where to find them. Several names cover
	// whoever holds the job after the civil war changes a court.
	struct LicenseSeller
	{
		std::array<std::string_view, 2> names;
		std::string_view                place;
	};
	const LicenseSeller& LicenseSellerFor(Hold a_hold);
	std::optional<Hold>  HoldForLicenseSeller(std::string_view a_name);

	// The market city whose walled worldspace the reference is standing in, if any.
	// Phase 1 stalls: Whiterun, Riften, Windhelm, Solitude, Markarth.
	std::optional<Hold> MarketCityAt(const RE::TESObjectREFR* a_ref);
}
