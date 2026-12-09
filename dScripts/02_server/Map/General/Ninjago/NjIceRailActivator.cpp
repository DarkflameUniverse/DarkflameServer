#include "NjIceRailActivator.h"
#include "GeneralUtils.h"
#include "EntityManager.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "RenderComponent.h"

// L_ICE_RAIL_ACTIVATOR_SERVER: at the break point the first ice block of the group plays "explode" at once and
// dies violently when the animation is done (half a second when it has none)
void NjIceRailActivator::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	NjRailActivatorsServer::RegisterMessages(registrar);
	registrar.Register<&NjIceRailActivator::OnPlayerRailArrived>();
}

void NjIceRailActivator::OnPlayerRailArrived(Entity* self, GameMessages::PlayerRailArrivedNotificationEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] const std::u16string& pathName = event.msg.pathName;
	[[maybe_unused]] int32_t waypoint = event.msg.waypointNumber;
	if (!self->HasVar(BreakpointVariable) || self->GetVar<int32_t>(BreakpointVariable) != waypoint) return;

	const auto& blockGroup = self->GetVar<std::u16string>(BlockGroupVariable);
	if (blockGroup.empty()) return;

	for (auto* block : Game::entityManager->GetEntitiesInGroup(GeneralUtils::UTF16ToWTF8(blockGroup))) {
		if (!block) continue;

		GameMessages::PlayAnimation playAnimation(block->GetObjectID(), u"explode");
		playAnimation.bPlayImmediate = true;
		playAnimation.Send(UNASSIGNED_SYSTEM_ADDRESS);

		auto animTime = RenderComponent::GetAnimationTime(block, u"explode");
		if (animTime <= 0.0f) animTime = 0.5f;

		const auto blockID = block->GetObjectID();
		self->AddCallbackTimer(animTime, [blockID]() {
			auto* block = Game::entityManager->GetEntity(blockID);
			// RequestDie with no killer: the block dies through its destroyable, so the client is sent the violent Die
			if (block) block->Smash(LWOOBJID_EMPTY, eKillType::VIOLENT);
			});
		break;
	}
}
