#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

struct SpyDialogue {
	std::string token;
	uint32_t conversationID;
};

struct SpyData {
	int32_t flagID;
	LOT itemID;
	uint32_t missionID;
};

class NtFactionSpyServer : public virtual CppScripts::Script {
	void OnStartup(Entity* self) override;
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
	void OnCinematicUpdate(Entity* self, GameMessages::CinematicUpdateEvent& gameMsg);
protected:
	virtual void SetVariables(Entity* self);
	bool IsSpy(Entity* self, Entity* possibleSpy);
	LWOOBJID ParamObjectForConversationID(Entity* self, uint32_t conversationID);

	const std::string m_ProximityName = "SpyDistance";
	const std::u16string m_SpyDialogueNotification = u"displayDialogueLine";
	const std::u16string m_SpyCinematicVariable = u"SpyCinematic";
	const std::u16string m_SpyCinematicObjectsVariable = u"SpyCinematicObjects";
	const std::u16string m_CinematicRootVariable = u"CinematicRoot";
	const std::u16string m_SpyProximityVariable = u"Proximity";
	const std::u16string m_SpyDialogueTableVariable = u"SpyDialogueTable";
	const std::u16string m_SpyDataVariable = u"SpyData";
};
