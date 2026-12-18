#include "Settings.h"

#include "Version.h"

namespace ECO
{
	namespace
	{
		std::filesystem::path DllPath()
		{
			wchar_t buffer[MAX_PATH]{};
			HMODULE self = nullptr;
			GetModuleHandleExW(
				GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
				reinterpret_cast<LPCWSTR>(&DllPath),
				&self);
			GetModuleFileNameW(self, buffer, MAX_PATH);
			return std::filesystem::path(buffer);
		}

		// Data/SKSE/Plugins/<mod>.dll -> Data
		std::filesystem::path DataDir()
		{
			return DllPath().parent_path().parent_path().parent_path();
		}

		// Read in this order; each file only overrides the keys it actually contains.
		std::vector<std::filesystem::path> SettingsFiles()
		{
			return {
				DataDir() / L"MCM" / L"Config" / kModNameW / L"settings.ini",            // defaults (shipped)
				DataDir() / L"MCM" / L"Settings" / (std::wstring(kModNameW) + L".ini"),  // changes made in the Esc menu
			};
		}

		constexpr wchar_t kMissing[] = L"\x01";

		std::optional<std::string> ReadRaw(const std::wstring& a_path, const wchar_t* a_section, const wchar_t* a_key)
		{
			wchar_t buffer[1024]{};
			GetPrivateProfileStringW(a_section, a_key, kMissing, buffer, static_cast<DWORD>(std::size(buffer)), a_path.c_str());
			if (std::wstring_view(buffer) == kMissing) {
				return std::nullopt;
			}
			const int   len = WideCharToMultiByte(CP_UTF8, 0, buffer, -1, nullptr, 0, nullptr, nullptr);
			std::string out(len > 0 ? len - 1 : 0, '\0');
			if (len > 1) {
				WideCharToMultiByte(CP_UTF8, 0, buffer, -1, out.data(), len, nullptr, nullptr);
			}
			if (const auto semi = out.find(';'); semi != std::string::npos) {
				out.erase(semi);
			}
			while (!out.empty() && std::isspace(static_cast<unsigned char>(out.back()))) {
				out.pop_back();
			}
			return out;
		}

		void Read(const std::wstring& a_path, const wchar_t* a_section, const wchar_t* a_key, bool& a_value)
		{
			if (auto raw = ReadRaw(a_path, a_section, a_key)) {
				a_value = !raw->empty() && raw != "0" && raw != "false";
			}
		}

		void Read(const std::wstring& a_path, const wchar_t* a_section, const wchar_t* a_key, int& a_value)
		{
			if (auto raw = ReadRaw(a_path, a_section, a_key)) {
				int v{};
				if (std::from_chars(raw->data(), raw->data() + raw->size(), v).ec == std::errc{}) {
					a_value = v;
				}
			}
		}

		std::map<std::filesystem::path, std::filesystem::file_time_type> g_fileTimes;

		std::map<std::filesystem::path, std::filesystem::file_time_type> CurrentFileTimes()
		{
			std::map<std::filesystem::path, std::filesystem::file_time_type> times;
			for (const auto& file : SettingsFiles()) {
				std::error_code ec;
				const auto      time = std::filesystem::last_write_time(file, ec);
				times[file] = ec ? std::filesystem::file_time_type{} : time;
			}
			return times;
		}
	}

	void Settings::Load()
	{
		Settings fresh;
		for (const auto& file : SettingsFiles()) {
			if (!std::filesystem::exists(file)) {
				continue;
			}
			const auto p = file.wstring();
			Read(p, L"General", L"iMenuHotkey", fresh.menuKey);
			Read(p, L"General", L"bShowNotifications", fresh.showNotifications);
			Read(p, L"General", L"bSaleNotifications", fresh.saleNotifications);
			Read(p, L"Economy", L"bRegionalPrices", fresh.regionalPrices);
			Read(p, L"Economy", L"iIncomePercent", fresh.incomePercent);
			Read(p, L"Economy", L"bRobberies", fresh.robberies);
			Read(p, L"Economy", L"bAudits", fresh.audits);
			Read(p, L"Economy", L"bLicenseFromMenu", fresh.licenseFromMenu);
		}
		fresh.incomePercent = std::clamp(fresh.incomePercent, 50, 200);
		*this = fresh;
		g_fileTimes = CurrentFileTimes();
		SKSE::log::info("Settings: menuKey={} notify={} saleNotify={} income={}% regionalPrices={} robberies={} audits={} licenseFromMenu={}",
			menuKey, showNotifications, saleNotifications, incomePercent, regionalPrices, robberies, audits, licenseFromMenu);
	}

	bool Settings::ReloadIfChanged()
	{
		if (CurrentFileTimes() == g_fileTimes) {
			return false;
		}
		Load();
		return true;
	}
}
