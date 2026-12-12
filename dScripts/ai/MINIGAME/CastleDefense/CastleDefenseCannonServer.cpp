#include "CastleDefenseCannonServer.h"

#include "CastleDefenseServer.h"
#include "Entity.h"
#include "GameMessages.h"
#include "GeneralUtils.h"
#include "ObjectMessages.h"
#include "EntityManager.h"
#include "dZoneManager.h"

void CastleDefenseCannonServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&CastleDefenseCannonServer::OnUse>();
	registrar.Register<&CastleDefenseCannonServer::OnGetActiveSkillLoadLevel>();
	registrar.Register<&CastleDefenseCannonServer::OnFireEventServerSide>();
}

void CastleDefenseCannonServer::OnStartup(Entity* self) {
	GameMessages::SetProjectileLauncherParams params;
	params.target = self->GetObjectID();
	params.playerPosOffset = NiPoint3(0.0f, 0.0f, PlayerOffsetZ);
	params.cameraFOV = CameraFOV;
	self->HandleMsg(params);
}

void CastleDefenseCannonServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	if (event.user) self->SetVar<LWOOBJID>(u"playerID", event.user->GetObjectID());
}

int32_t CastleDefenseCannonServer::GetSuperShotCount(const LWOOBJID player) {
	auto* const zoneControl = Game::zoneManager->GetZoneControlObject();
	auto* const game = zoneControl ? dynamic_cast<CastleDefenseServer*>(zoneControl->GetScript()) : nullptr;
	return game ? game->GetSuperShotCount(zoneControl, player) : 0;
}

void CastleDefenseCannonServer::OnGetActiveSkillLoadLevel(Entity* self, GameMessages::GetActiveSkillLoadLevel& msg) {
	const auto player = self->GetVar<LWOOBJID>(u"playerID");
	msg.iLoadLevel = GetSuperShotCount(player) == CastleDefenseServer::MaxSuperShot ? SuperLoadout : NormalLoadout;
}

void CastleDefenseCannonServer::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	if (GeneralUtils::UTF16ToWTF8(event.msg.args) != "superShotCheck") return;
	const auto sender = event.msg.senderID;
	if (GetSuperShotCount(sender) != CastleDefenseServer::MaxSuperShot) return;
	// The super shot is spent
	auto* const zoneControl = Game::zoneManager->GetZoneControlObject();
	auto* const player = Game::entityManager->GetEntity(sender);
	if (zoneControl && player) zoneControl->OnFireEventServerSide(player, "resetSuperShotTbl");
}
