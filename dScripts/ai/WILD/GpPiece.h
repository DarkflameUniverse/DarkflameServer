#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

/**
 * The modular platformer prototype's pieces (L_GP_pad_01, L_GP_blockers_01, L_GP_climbers_01, L_GP_vine_01,
 * L_GP_crate, L_GP_blue-tele, L_GP_orange-tele, L_GP_fire-trap, L_GP_spike-trap, L_GP_allpad_01, L_GP_allvine_01 and
 * the bouncers below): at startup a piece finds the first object of its control group, and 0.2 seconds later tells it
 * that it loaded, so the control places it and loads its next piece.
 */
class GpPiece : public CppScripts::Script {
public:
	GpPiece(const std::string& group, const std::string& timer, const std::string& notifyName, bool timerOnlyWithControl = false)
		: m_Group{ group }, m_Timer{ timer }, m_NotifyName{ notifyName }, m_TimerOnlyWithControl{ timerOnlyWithControl } {}

	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);

	static constexpr const char16_t* CONTROL_OBJECT = u"ControlObject";
private:
	std::string m_Group;
	std::string m_Timer;
	std::string m_NotifyName;
	// L_GP_allpad_01 only starts its timer when it found the control (and prints when it did not)
	bool m_TimerOnlyWithControl;
};

/**
 * The bouncing pieces (L_GP_springpad_01, L_GP_allspringpad_01, L_GP_fan): a piece that also knocks whatever touches it
 * up, keeping its horizontal speed divided by the divisor.
 */
class GpBouncePiece : public GpPiece {
public:
	GpBouncePiece(const std::string& group, const std::string& timer, const std::string& notifyName, float divisor, float upward)
		: GpPiece(group, timer, notifyName), m_Divisor{ divisor }, m_Upward{ upward } {}

	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
private:
	float m_Divisor;
	float m_Upward;
};

// L_GP_allfan: straight up on entering, then up with the toucher's speed on leaving
class GpAllFan : public GpPiece {
public:
	GpAllFan() : GpPiece("GP_ALL", "AllNotify", "totalloaded") {}

	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
	void OnOffCollisionPhantom(Entity* self, GameMessages::OffCollisionPhantom& msg);
};

// L_GP_crate: the crate is pushed a tenth of the pusher's speed, who plays its push animation
class GpCrate : public GpPiece {
public:
	GpCrate() : GpPiece("GP_Misc", "MiscNotify", "miscloaded") {}

	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
};

// L_ALL_springpad_01: a bouncer that belongs to no control
class AllSpringpad : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
};
