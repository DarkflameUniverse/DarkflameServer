#include "CastleDefenseWallServer.h"

#include "DestroyableComponent.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "GeneralUtils.h"
#include "dZoneManager.h"
#include "eQuickBuildState.h"

void CastleDefenseWallServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&CastleDefenseWallServer::OnHitOrHealResult>();
	registrar.Register<&CastleDefenseWallServer::OnFireEventServerSide>();
}

void CastleDefenseWallServer::OnStartup(Entity* self) {
	// The max health, read once: it never changes
	const auto* const destroyable = self->GetComponent<DestroyableComponent>();
	self->SetVar<int32_t>(u"maxHealth", destroyable ? destroyable->GetMaxHealth() : DefaultHealth);

	// The team's group, for an integer team of 1 or 2 (a team given as text is no number to the original script)
	const auto team = self->GetVar<int32_t>(u"team");
	if (team == 1 || team == 2) self->AddToGroup("Team" + std::to_string(team));
}

// The builder is a build closer to their super shot
void CastleDefenseWallServer::OnQuickBuildComplete(Entity* self, Entity* target) {
	auto* const zoneControl = Game::zoneManager->GetZoneControlObject();
	if (zoneControl) zoneControl->OnFireEventServerSide(target, "incSuperShotTbl");
}

// The damage state. The original script picks one of five by health, then sets hit5 whatever it picked (its last
// else branch closes before that line), so every hit shows hit5.
void CastleDefenseWallServer::OnHitOrHealResult(Entity* self, GameMessages::HitOrHealResult& msg) {
	const auto* const destroyable = self->GetComponent<DestroyableComponent>();
	if (destroyable && destroyable->GetHealth() <= 0) return; // dead: no more updates

	GameMessages::StopFXEffect(self->GetObjectID(), false, "fx").Send(UNASSIGNED_SYSTEM_ADDRESS);
	GameMessages::PlayFXEffect(self->GetObjectID(), DamageEffectID, u"hit5", "fx").Send(UNASSIGNED_SYSTEM_ADDRESS);
}

void CastleDefenseWallServer::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	if (GeneralUtils::UTF16ToWTF8(event.msg.args) != "Rebuild") return;
	GameMessages::SetRebuildState setState;
	setState.target = self->GetObjectID();
	setState.iState = static_cast<int32_t>(eQuickBuildState::COMPLETED);
	self->HandleMsg(setState);
}
