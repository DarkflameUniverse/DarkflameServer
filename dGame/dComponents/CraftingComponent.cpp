#include "CraftingComponent.h"

#include "dClient/ClientVersion.h"
#include "dConfig.h"
#include "Game.h"
#include "GeneralUtils.h"

bool CraftingComponent::IsMade() {
	const auto version = Game::config
		? GeneralUtils::TryParse<uint16_t>(Game::config->GetValue("version_current")).value_or(ClientVersion::current)
		: ClientVersion::current;
	return version > LastVersionWithoutCrafting;
}
