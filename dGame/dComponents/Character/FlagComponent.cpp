#include "FlagComponent.h"

#include "CDPlayerFlagsTable.h"
#include "Character.h"
#include "Entity.h"
#include "GameMessages.h"
#include "Logger.h"
#include "MissionMessages.h"
#include "ePlayerFlag.h"

FlagComponent::FlagComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&FlagComponent::MsgGetFlag);
	RegisterMsg(&FlagComponent::MsgSetFlag);
}

bool FlagComponent::MsgGetFlag(GameMessages::GetFlag& msg) {
	if (auto* const character = m_Parent->GetCharacter()) msg.flag = character->GetPlayerFlag(msg.flagID);
	return true;
}

bool FlagComponent::MsgSetFlag(GameMessages::NetGameMsgEvent<GameMessages::SetFlag>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	const auto flagID = event.msg.iFlagID;
	const auto set = event.msg.bFlag;

	// PlayerFlags.OnlySetByServer: the client's flag component refuses to set these itself, and no live client SetFlag
	// named one (205 looked at). The saved flags are left as they are.
	if (event.IsFromClient()) {
		const auto flagEntry = CDPlayerFlagsTable::GetEntry(flagID);
		if (flagEntry && flagEntry->onlySetByServer) {
			LOG_DEBUG("Ignored SetFlag %i = %d from %llu: the flag can only be set by the server", flagID, set, m_Parent->GetObjectID());
			return true;
		}
	}

	auto* const character = m_Parent->GetCharacter();
	if (character) character->SetPlayerFlag(flagID, set);

	// This is always set the first time a player loads into a world from character select
	// and is used to know when to refresh the players inventory items so they show up.
	if (flagID == ePlayerFlag::IS_NEWS_SCREEN_VISIBLE && set) {
		m_Parent->SetVar<bool>(u"dlu_first_time_load", true);
	}
	return true;
}
