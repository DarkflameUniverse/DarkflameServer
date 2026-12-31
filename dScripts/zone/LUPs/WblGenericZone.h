#pragma once
#include "CppScripts.h"
class WblGenericZone : public CppScripts::Script
{
public:
	void OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) override;
private:
	const LWOMAPID m_WblMainZone = 1600;
	const std::string m_WblAbortMsg = "AbortWBLZone";
};
