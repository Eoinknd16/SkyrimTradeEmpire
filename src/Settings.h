#pragma once

namespace ECO
{
	struct Settings
	{
		// [General]
		int  menuKey{ 0x44 };             // F10 (DirectInput scan code): the merchant menu
		bool showNotifications{ true };   // top-left messages (sales summaries, rank-ups, taxes)
		bool saleNotifications{ true };   // "Sold Iron Dagger for 12 gold" while you tend your shop

		// [Economy]
		bool regionalPrices{ true };     // hold specialties and dynamic player-shop prices
		int  incomePercent{ 100 };        // scales every shop's NPC sales (50-200)
		bool robberies{ true };           // till robberies when a till holds a lot of gold
		bool audits{ true };              // tax audits (used once the back room exists)
		bool licenseFromMenu{ false };    // buy trade licenses from the merchant menu instead of the steward

		static Settings& Get() noexcept
		{
			static Settings singleton;
			return singleton;
		}

		// Reads the shipped defaults, then the Esc-menu user file on top.
		void Load();
		// Reloads if a settings file changed on disk (e.g. from the Esc menu). Returns true if so.
		bool ReloadIfChanged();
	};
}
