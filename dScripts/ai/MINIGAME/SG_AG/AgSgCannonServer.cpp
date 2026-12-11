#include "AgSgCannonServer.h"

#include "AgShootingGalleryData.h"
#include "Entity.h"

#include <algorithm>

const ShootingGallery::Constants& AgSgCannonServer::GetConstants() const {
	return AgShootingGalleryData::GetConstants();
}

ShootingGallery::SpawnTable AgSgCannonServer::TargetSettings() const {
	return AgShootingGalleryData::GetTargetSettings();
}

void AgSgCannonServer::OnTargetFinishedPath(Entity* self, Entity* target) {
	CheckSpawn(self, target);

	auto& state = GetState(self);
	if (!state.WaveStatus || state.lastEscapeID == target->GetObjectID()) return;
	state.lastEscapeID = target->GetObjectID();

	// only a score above 0 has points taken off
	if (state.m_totalScore <= 0) return;
	TargetEscaped(self);
}

void AgSgCannonServer::TargetEscaped(Entity* self) {
	auto& state = GetState(self);
	self->SetNetworkVar<bool>(u"targetEscaped", true);
	// a score that would go under 0 is 0
	state.m_totalScore = std::max(state.m_totalScore + TARGET_ESCAPED_VALUE, 0);
	self->SetNetworkVar<int32_t>(u"updateScore", state.m_totalScore);
}
