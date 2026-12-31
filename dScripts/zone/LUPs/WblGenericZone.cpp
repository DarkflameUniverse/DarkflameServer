#include "WblGenericZone.h"
#include "GameMessages.h"
#include "CharacterComponent.h"

void WblGenericZone::OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) {
	if (event.args == m_WblAbortMsg) {
		auto* characterComponent = player.GetComponent<CharacterComponent>();
		if (characterComponent) characterComponent->SendToZone(m_WblMainZone);
	}
}
