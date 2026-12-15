#ifndef GFRACEINSTANCER_H
#define GFRACEINSTANCER_H

#include "CppScripts.h"

namespace GameMessages {
	struct CheckWithinBounds;
	struct MatchGetDataForPlayer;
}

// The race activators (GF, FV): drag a car onto them or double-click the car near them to join the race's lobby
class GfRaceInstancer : public CppScripts::Script {
public:
	static constexpr LOT RACE_CAR = 8092;
	static constexpr const char* DOUBLE_CLICK_MESSAGE = "MINGAME_LOBBY_DOUBLE_CLICK_MESSAGE";
	static constexpr const char* DONT_DISPLAY = "__DONT_DISPLAY_DIALOG__";

	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;

	// A dragged car: approved when it is a race car the player holds, for this activator's activity
	void OnMatchGetDataForPlayer(Entity* self, GameMessages::MatchGetDataForPlayer& msg);
	// A double-clicked car (its within shape precondition): when its owner is in range, bPassedCheck starts the
	// client's lobby, and the tooltip says the race is loading (or nothing, when the activator's precondition fails)
	void OnCheckWithinBounds(Entity* self, GameMessages::CheckWithinBounds& msg);
};

#endif  //!GFRACEINSTANCER_H
