#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

// A vanity object the player uses to travel to another zone, like the alpha maps' teleport signs: the player is held,
// plays the teleport animation and effect, then is sent to the zone in the object's config (zoneID, or
// transferZoneID), at its optional spawnPoint
class DLUVanityZoneTransfer : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);

	// The zone the object sends players to, 0 if its config names none
	static LWOMAPID GetTransferZone(const Entity& self);
	static void Transfer(Entity* self, Entity* player);

	static constexpr int32_t TeleportEffect = 6478;
	static constexpr float DefaultTransferDelay = 2.0f;
};
