#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

#include <utility>
#include <vector>

/**
 * The modular platformer prototype's controls (L_GP_control-platforms, -blockers, -bouncer, -traps, -misc, -climber and
 * L_GP_control-console). Using one clears its pieces and loads its set one by one (each piece tells the control it
 * loaded, then the next loads), and tells the other controls to stop placing. Each place piece the player uses then
 * moves the next loaded piece to it, and the trash moves it 200 to the side; reset clears the pieces.
 */
class GpControl : public CppScripts::Script {
public:
	struct Config {
		std::vector<LOT> spawns;
		NiPoint3 start;
		// The offset grows along x (the console) or z (the pillars)
		bool alongX = false;
		float step = 5.0f;
		std::string loadedName;
		std::string cancelName;
		// The notify each other control gets on use, by its LOT
		std::vector<std::pair<LOT, std::string>> cancels;
		// Only the climber spawns without an owner, with each piece's climbable config
		bool climber = false;
	};

	explicit GpControl(Config config) : m_Config{ std::move(config) } {}

	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	void OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event);

	// Per object state (the original script's file locals)
	static constexpr const char16_t* SECTIONS = u"sections";
	static constexpr const char16_t* PLACE_INDEX = u"currentPlaceIndex";
	static constexpr const char16_t* LOAD_INDEX = u"currentLoadIndex";
	static constexpr const char16_t* OFFSET = u"offset";

	static constexpr LOT CLIMB_TOP = 5914;
	static constexpr LOT CLIMB_SIDE = 5915;
	static constexpr LOT CLIMB_WALL = 5916;
private:
	void LoadNextSpawn(Entity* self) const;
	void DeleteSpawns(Entity* self) const;

	Config m_Config;
};

// L_GP_control-console: also joins GP_Control and GP_ALL at startup
class GpControlConsole : public GpControl {
public:
	GpControlConsole();
	void OnStartup(Entity* self) override;
};

namespace GpControls {
	GpControl::Config Platforms();
	GpControl::Config Blockers();
	GpControl::Config Bouncer();
	GpControl::Config Traps();
	GpControl::Config Misc();
	GpControl::Config Climber();
}
