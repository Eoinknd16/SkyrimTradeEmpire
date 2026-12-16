#pragma once

// The merchant menus (message boxes). Game thread only.
namespace ECO::Menus
{
	// The menu key: your shop if you're at it, otherwise what you can do from here.
	void OpenFromHotkey();
	// Activating your stall, or picking it from the menu.
	void OpenShop(std::uint32_t a_shopId);
	// Activating a party member's stall.
	void OpenRemoteShop(std::uint64_t a_uid);
}
