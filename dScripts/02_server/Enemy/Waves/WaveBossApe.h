#include "BaseWavesGenericEnemy.h"
#include "ScriptMessages.h"
#include "02_server/Enemy/General/BaseEnemyApe.h"

class WaveBossApe : public BaseEnemyApe, public BaseWavesGenericEnemy {
	uint32_t GetPoints() override { return 5000; }
	void OnStartup(Entity* self) override;
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnDie(Entity* self, GameMessages::DieEvent& event);
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
};
