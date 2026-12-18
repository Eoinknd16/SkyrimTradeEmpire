#include "Coop.h"
#include "Serialization.h"
#include "Settings.h"
#include "Shops.h"
#include "Simulation.h"
#include "Version.h"

#include <spdlog/sinks/basic_file_sink.h>

namespace
{
	void SetupLog()
	{
		auto folder = SKSE::log::log_directory();
		if (!folder) {
			return;
		}
		auto path = *folder / std::format("{}.log", ECO::kModName);
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
		auto logger = std::make_shared<spdlog::logger>(ECO::kModName, std::move(sink));
		logger->set_level(spdlog::level::info);
		logger->flush_on(spdlog::level::info);
		logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
		spdlog::set_default_logger(std::move(logger));
	}

	void OnSKSEMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		switch (a_msg->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			ECO::Settings::Get().Load();
			ECO::Shops::Install();
			ECO::Coop::Install();
			ECO::Simulation::StartTimer();
			break;
		case SKSE::MessagingInterface::kPreLoadGame:
			ECO::Simulation::SetInGame(false);
			ECO::Coop::OnGameLoading();
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
		case SKSE::MessagingInterface::kNewGame:
			ECO::Shops::OnGameReady();
			ECO::Coop::OnGameReady();
			ECO::Simulation::OnGameReady();
			break;
		default:
			break;
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SetupLog();
	SKSE::Init(a_skse);
	SKSE::log::info("{} {} loading on Skyrim {}", ECO::kModName, SKSE::PluginDeclaration::GetSingleton()->GetVersion().string("."),
		a_skse->RuntimeVersion().string("."));

	ECO::Serialization::Register();

	if (!SKSE::GetMessagingInterface()->RegisterListener(OnSKSEMessage)) {
		SKSE::log::critical("Could not register SKSE message listener");
		return false;
	}
	return true;
}
