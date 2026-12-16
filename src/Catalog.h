#pragma once

// Fixed game data: item categories, holds, and what each hold's customers want.
namespace ECO
{
	enum class Category : std::uint8_t
	{
		Weapons,
		Armour,
		Arrows,
		Potions,
		Poisons,
		Ingredients,
		Food,
		OreIngots,
		Hides,
		Jewellery,
		Clothing,
		Magic,
		Books,
		Misc,
		kCount
	};
	inline constexpr std::size_t kCategoryCount = static_cast<std::size_t>(Category::kCount);

	enum class Hold : std::uint8_t
	{
		Whiterun,
		Eastmarch,
		Rift,
		Haafingar,
		Reach,
		Falkreath,
		Pale,
		Hjaalmarch,
		Winterhold,
		kCount
	};
	inline constexpr std::size_t kHoldCount = static_cast<std::size_t>(Hold::kCount);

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
