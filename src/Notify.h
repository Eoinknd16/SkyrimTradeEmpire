#pragma once

#include "Settings.h"

namespace ECO
{
	// Top-left message. Game thread only.
	inline void Notify(const std::string& a_text)
	{
		SKSE::log::info("{}", a_text);
		if (Settings::Get().showNotifications) {
			RE::SendHUDMessage::ShowHUDMessage(a_text.c_str(), nullptr, false);
		}
	}

	inline std::string FormName(const RE::TESForm* a_form)
	{
		const char* name = a_form ? a_form->GetName() : nullptr;
		if (name && *name) {
			return name;
		}
		const char* edid = a_form ? a_form->GetFormEditorID() : nullptr;
		return (edid && *edid) ? edid : "something";
	}

	// "1,250"
	inline std::string GoldText(std::int64_t a_amount)
	{
		auto digits = std::to_string(a_amount < 0 ? -a_amount : a_amount);
		for (auto i = static_cast<std::ptrdiff_t>(digits.size()) - 3; i > 0; i -= 3) {
			digits.insert(static_cast<std::size_t>(i), ",");
		}
		return a_amount < 0 ? "-" + digits : digits;
	}
}
