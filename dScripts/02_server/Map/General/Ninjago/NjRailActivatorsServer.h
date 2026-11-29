#pragma once
#include "NjRailPostServer.h"

class NjRailActivatorsServer : public NjRailPostServer {
public:
	void OnUse(Entity* self, Entity* user) override;
};
