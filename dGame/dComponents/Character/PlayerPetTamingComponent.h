#ifndef PLAYERPETTAMINGCOMPONENT_H
#define PLAYERPETTAMINGCOMPONENT_H

#include "Component.h"
#include "eReplicaComponentType.h"

class PetComponent;

namespace GameMessages {
	struct PetTamingTryBuild;
	struct NotifyTamingBuildSuccess;
	struct RequestSetPetName;
	struct StartServerPetMinigameTimer;
	struct ClientExitTamingMinigame;
}

/**
 * The player's pet taming (87), as the client's: only the player the client controls has one (the client adds it with
 * the player's other own components, not from the registry). A client taming a pet sends its minigame messages to its
 * player; the pet being tamed (GetTamingPet) does the work, so a message is only heard from the player
 * that is taming it. Nothing of it is sent in a construction.
 */
class PlayerPetTamingComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::PET_TAMING_CONTROL;

	PlayerPetTamingComponent(Entity* parent, const int32_t componentID);

	// The player tried a build in the minigame
	bool MsgPetTamingTryBuild(GameMessages::NetGameMsgEvent<GameMessages::PetTamingTryBuild>& event);

	// The player's client finished the build
	bool MsgNotifyTamingBuildSuccess(GameMessages::NetGameMsgEvent<GameMessages::NotifyTamingBuildSuccess>& event);

	// The player names the pet they tamed, or their pet that is out
	bool MsgRequestSetPetName(GameMessages::NetGameMsgEvent<GameMessages::RequestSetPetName>& event);

	// The minigame's timer starts
	bool MsgStartServerPetMinigameTimer(GameMessages::NetGameMsgEvent<GameMessages::StartServerPetMinigameTimer>& event);

	// The player leaves the minigame
	bool MsgClientExitTamingMinigame(GameMessages::NetGameMsgEvent<GameMessages::ClientExitTamingMinigame>& event);

	// The pet the player is taming, nullptr when none is (or it is gone)
	PetComponent* GetTamingPet() const;

	// The player started taming the pet
	void SetTamingPet(LWOOBJID petObjectId) { m_TamingPet = petObjectId; }

	// The taming of the pet ended; a pet the player is no longer taming changes nothing
	void ClearTamingPet(LWOOBJID petObjectId);

private:
	// The object ID of the pet being tamed
	LWOOBJID m_TamingPet = LWOOBJID_EMPTY;

	// The pet the player is taming, when the message may act for them (a client's only for its own player)
	template<typename Msg>
	PetComponent* TamingPet(const GameMessages::NetGameMsgEvent<Msg>& event) const;
};

#endif // PLAYERPETTAMINGCOMPONENT_H
