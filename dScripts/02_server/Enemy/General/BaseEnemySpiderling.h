#pragma once
#include "CppScripts.h"

class BaseEnemySpiderling : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
};
