#include "ZoneSGServer.h"
#include "EntityManager.h"

void ZoneSGServer::OnStartup(Entity* self) {
	const auto cannons = Game::entityManager->GetEntitiesByLOT(1864);
	for (const auto& cannon : cannons)
		self->SetVar<LWOOBJID>(CannonIDVariable, cannon->GetObjectID());
}

void ZoneSGServer::OnActivityStateChangeRequest(Entity* self, const LWOOBJID senderID, const int32_t value1,
	const int32_t value2, const std::u16string& stringValue) {

	auto* cannon = Game::entityManager->GetEntity(self->GetVar<LWOOBJID>(CannonIDVariable));
	if (cannon != nullptr) {
		cannon->OnActivityStateChangeRequest(senderID, value1, value2, stringValue);
	}
}
