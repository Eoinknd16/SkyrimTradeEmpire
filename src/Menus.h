#pragma once

#include "Catalog.h"
#include "Trader.h"

// The merchant menus (message boxes). Game thread only.
namespace ECO::Menus
{
	// The menu key: your shop if you're at it, otherwise what you can do from here.
	void OpenFromHotkey();
	void RivalHouse(unsigned index);
	void OpenBranch(unsigned index);
	// Activating your stall, or picking it from the menu.
	void OpenShop(std::uint32_t a_shopId);
	// Activating a party member's stall.
	void OpenRemoteShop(std::uint64_t a_uid);
	// After talking to a hold's steward: offer them a trade license.
	void PresentTerms(Hold city, Trader::Type type, unsigned anchor, RE::FormID door, RE::FormID cell);
	void StewardAdvice(Hold city);
	void OfferLicense(Hold a_hold, const std::string& a_seller);
}
