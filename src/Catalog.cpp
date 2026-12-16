#include "Catalog.h"

namespace ECO
{
	namespace
	{
		constexpr std::array<std::string_view, kCategoryCount> kCategoryNames{
			"Weapons", "Armour", "Arrows", "Potions", "Poisons", "Ingredients", "Food",
			"Ore and ingots", "Hides and pelts", "Gems and jewellery", "Clothing", "Magic items", "Books", "Goods"
		};

		constexpr std::array<std::string_view, kHoldCount> kHoldNames{
			"Whiterun", "Eastmarch", "The Rift", "Haafingar", "The Reach", "Falkreath", "The Pale", "Hjaalmarch", "Winterhold"
		};

		constexpr std::array<std::string_view, kHoldCount> kCityNames{
			"Whiterun", "Windhelm", "Riften", "Solitude", "Markarth", "Falkreath", "Dawnstar", "Morthal", "Winterhold"
		};

		bool HasKeyword(const RE::TESBoundObject* a_item, std::string_view a_editorID)
		{
			const auto* keywords = a_item ? a_item->As<RE::BGSKeywordForm>() : nullptr;
			return keywords && keywords->HasKeywordString(a_editorID);
		}

		// Base customers a day per category, for a city of ordinary size and prosperity.
		constexpr std::array<float, kCategoryCount> kBasePool{
			12.0f,  // Weapons
			12.0f,  // Armour
			8.0f,   // Arrows
			10.0f,  // Potions
			3.0f,   // Poisons
			10.0f,  // Ingredients
			20.0f,  // Food
			8.0f,   // Ore and ingots
			8.0f,   // Hides and pelts
			6.0f,   // Gems and jewellery
			8.0f,   // Clothing
			5.0f,   // Magic items
			5.0f,   // Books
			12.0f,  // Goods
		};

		// Hold specialties from the design doc: what's produced locally sells less (fewer
		// buyers), what's scarce sells more. Applied to the customer pool.
		float Specialty(Hold a_hold, Category a_category)
		{
			using C = Category;
			const auto is = [a_category](std::initializer_list<C> a_list) {
				return std::ranges::find(a_list, a_category) != a_list.end();
			};
			switch (a_hold) {
			case Hold::Whiterun:
				return is({ C::Weapons, C::Armour }) ? 1.2f : is({ C::Food }) ? 0.8f : 1.0f;
			case Hold::Eastmarch:
				return is({ C::Weapons, C::Armour, C::Food }) ? 1.2f : is({ C::Hides, C::OreIngots }) ? 0.8f : 1.0f;
			case Hold::Rift:
				return is({ C::OreIngots }) ? 1.2f : is({ C::Ingredients }) ? 0.8f : 1.0f;
			case Hold::Haafingar:
				return is({ C::Clothing, C::Jewellery }) ? 1.2f : 1.0f;
			case Hold::Reach:
				return is({ C::Food }) ? 1.2f : is({ C::Jewellery }) ? 0.8f : 1.0f;
			case Hold::Falkreath:
				return is({ C::Potions }) ? 1.2f : is({ C::Hides, C::Arrows }) ? 0.8f : 1.0f;
			case Hold::Pale:
				return is({ C::Food, C::Clothing }) ? 1.2f : is({ C::OreIngots }) ? 0.8f : 1.0f;
			case Hold::Hjaalmarch:
				return is({ C::Weapons, C::Potions }) ? 1.2f : is({ C::Ingredients }) ? 0.8f : 1.0f;
			case Hold::Winterhold:
				return is({ C::Food }) ? 1.2f : is({ C::Magic }) ? 1.35f : 1.0f;
			default:
				return 1.0f;
			}
		}

		// Smaller capitals have fewer customers.
		float CitySize(Hold a_hold)
		{
			switch (a_hold) {
			case Hold::Whiterun:
			case Hold::Haafingar:
			case Hold::Eastmarch:
			case Hold::Rift:
			case Hold::Reach:
				return 1.0f;
			case Hold::Winterhold:
				return 0.4f;
			default:
				return 0.6f;
			}
		}
	}

	std::string_view CategoryName(Category a_category)
	{
		const auto i = static_cast<std::size_t>(a_category);
		return i < kCategoryCount ? kCategoryNames[i] : "Goods";
	}

	std::string_view HoldName(Hold a_hold)
	{
		const auto i = static_cast<std::size_t>(a_hold);
		return i < kHoldCount ? kHoldNames[i] : "Skyrim";
	}

	std::string_view CityName(Hold a_hold)
	{
		const auto i = static_cast<std::size_t>(a_hold);
		return i < kHoldCount ? kCityNames[i] : "Skyrim";
	}

	std::optional<Category> Categorize(const RE::TESBoundObject* a_item)
	{
		if (!a_item) {
			return std::nullopt;
		}
		switch (a_item->GetFormType()) {
		case RE::FormType::Weapon:
			{
				const auto* weapon = a_item->As<RE::TESObjectWEAP>();
				return weapon && weapon->IsStaff() ? Category::Magic : Category::Weapons;
			}
		case RE::FormType::Ammo:
			return Category::Arrows;
		case RE::FormType::Armor:
			{
				if (HasKeyword(a_item, "VendorItemJewelry") || HasKeyword(a_item, "ArmorJewelry")) {
					return Category::Jewellery;
				}
				const auto* armor = a_item->As<RE::TESObjectARMO>();
				if (HasKeyword(a_item, "VendorItemClothing") || (armor && armor->IsClothing())) {
					return Category::Clothing;
				}
				return Category::Armour;
			}
		case RE::FormType::AlchemyItem:
			{
				const auto* potion = a_item->As<RE::AlchemyItem>();
				if (potion && potion->IsPoison()) {
					return Category::Poisons;
				}
				if (potion && potion->IsFood()) {
					return Category::Food;
				}
				return Category::Potions;
			}
		case RE::FormType::Ingredient:
			return Category::Ingredients;
		case RE::FormType::Book:
			{
				const auto* book = a_item->As<RE::TESObjectBOOK>();
				return book && book->TeachesSpell() ? Category::Magic : Category::Books;
			}
		case RE::FormType::Scroll:
		case RE::FormType::SoulGem:
			return Category::Magic;
		case RE::FormType::Misc:
			if (HasKeyword(a_item, "VendorItemOreIngot")) {
				return Category::OreIngots;
			}
			if (HasKeyword(a_item, "VendorItemAnimalHide") || HasKeyword(a_item, "VendorItemAnimalPart")) {
				return Category::Hides;
			}
			if (HasKeyword(a_item, "VendorItemGem") || HasKeyword(a_item, "VendorItemJewelry")) {
				return Category::Jewellery;
			}
			return Category::Misc;
		case RE::FormType::Light:  // torches
			return Category::Misc;
		default:
			return std::nullopt;
		}
	}

	float CustomerPool(Hold a_hold, Category a_category)
	{
		const auto i = static_cast<std::size_t>(a_category);
		if (i >= kCategoryCount) {
			return 0.0f;
		}
		return kBasePool[i] * Specialty(a_hold, a_category) * CitySize(a_hold);
	}

	const LicenseSeller& LicenseSellerFor(Hold a_hold)
	{
		// Hold stewards. Only the five market cities have stalls so far.
		static const std::array<LicenseSeller, kHoldCount> kSellers{ {
			{ { "Proventus Avenicci", "Brill" }, "Dragonsreach" },
			{ { "Jorleif", "" }, "the Palace of the Kings" },
			{ { "Anuriel", "" }, "Mistveil Keep" },
			{ { "Falk Firebeard", "" }, "the Blue Palace" },
			{ { "Raerek", "" }, "Understone Keep" },
			{ { "Nenya", "" }, "the Jarl's Longhouse" },
			{ { "", "" }, "the White Hall" },
			{ { "Aslfur", "" }, "Highmoon Hall" },
			{ { "Malur Seloth", "" }, "the Jarl's Longhouse" },
		} };
		const auto i = static_cast<std::size_t>(a_hold);
		return kSellers[i < kHoldCount ? i : 0];
	}

	std::optional<Hold> HoldForLicenseSeller(std::string_view a_name)
	{
		if (a_name.empty()) {
			return std::nullopt;
		}
		const auto same = [](std::string_view a, std::string_view b) {
			return a.size() == b.size() && std::ranges::equal(a, b, [](char x, char y) {
				return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
			});
		};
		for (std::size_t i = 0; i < kHoldCount; ++i) {
			for (const auto name : LicenseSellerFor(static_cast<Hold>(i)).names) {
				if (!name.empty() && same(name, a_name)) {
					return static_cast<Hold>(i);
				}
			}
		}
		return std::nullopt;
	}

	std::optional<Hold> MarketCityAt(const RE::TESObjectREFR* a_ref)
	{
		const auto* world = a_ref ? a_ref->GetWorldspace() : nullptr;
		const char* edid = world ? world->GetFormEditorID() : nullptr;
		if (!edid || !*edid) {
			return std::nullopt;
		}
		const std::string_view id{ edid };
		const auto             eq = [id](std::string_view a_name) {
            return id.size() == a_name.size() &&
                   std::ranges::equal(id, a_name, [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); });
		};
		if (eq("WhiterunWorld")) {
			return Hold::Whiterun;
		}
		if (eq("RiftenWorld")) {
			return Hold::Rift;
		}
		if (eq("WindhelmWorld")) {
			return Hold::Eastmarch;
		}
		if (eq("SolitudeWorld")) {
			return Hold::Haafingar;
		}
		if (eq("MarkarthWorld")) {
			return Hold::Reach;
		}
		return std::nullopt;
	}
}
