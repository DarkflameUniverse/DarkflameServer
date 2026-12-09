#pragma once

#include "CppScripts.h"
#include "ScriptMessages.h"
#include "ShootingGalleryTypes.h"

#include <map>

class ShootingGalleryCannon;

/**
 * A shooting gallery's zone control: L_GF_SG.lua (every gallery's zone script includes it). It puts the player in
 * the cannon once both are loaded, and passes on to the cannon what the cannon asked to be told
 * (SendLuaNotificationRequest: ActivityStateChangeRequest, MessageBoxRespond, ObjectLoaded).
 */
class ShootingGalleryZone : public CppScripts::Script {
public:
	// The gallery's zone CONSTANTS
	virtual const ShootingGallery::Constants& GetConstants() const = 0;

	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnPlayerLoaded(Entity* self, GameMessages::PlayerLoadedEvent& event);
	void OnActivityStateChangeRequest(Entity* self, GameMessages::ActivityStateChangeRequestEvent& event);
	void OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event);

	struct State {
		LWOOBJID cannonObject = LWOOBJID_EMPTY;
		LWOOBJID activityPlayer = LWOOBJID_EMPTY;
		bool bLoaded = false;
	};
	State& GetState(const Entity* self) { return m_States[self->GetObjectID()]; }

protected:
	// The stored cannon and its script, or nullptr
	Entity* GetCannon(Entity* self);
	ShootingGalleryCannon* GetCannonScript(Entity* self);

	// mainObjectLoaded: sent from an object after loading into zone
	virtual void MainObjectLoaded(Entity* self, LWOOBJID objectID, LOT templateID);

private:
	void EnterCannon(Entity* self);
	static void FreezePlayer(Entity* player, bool bFreeze);
	bool OnObjectLoaded(Entity* self, GameMessages::ObjectLoaded& objectLoaded);

	std::map<LWOOBJID, State> m_States{};
};
