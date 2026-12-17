#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

#include <array>

/**
 * The modular platformer prototype's place piece (L_GP_place_01, notify Selected) and trash (L_GP_trash_01, notify
 * Trashed): using one tells the first object of each control group, so the active control moves its next piece here.
 */
class GpPlace : public CppScripts::Script {
public:
	explicit GpPlace(const std::string& notifyName) : m_NotifyName{ notifyName } {}

	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
private:
	std::string m_NotifyName;
};

// L_GP_reset: tells every control to clear its pieces
class GpReset : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
};

/**
 * The speed skills the prototype's client scripts add and cast on the player themselves: the setup speed after a
 * control's use (66, L_GP_control-console_client and the pillars'), the play speed after play's (170, L_GP_play_client)
 * and the normal speed back from stop and reset (174, L_GP_stop-play_client, L_GP_reset_client). The server lets the
 * player start each one as the use that makes the script cast it is handled.
 */
namespace GpSpeed {
	constexpr uint32_t SETUP_SKILL = 66;
	constexpr uint32_t PLAY_SKILL = 170;
	constexpr uint32_t NORMAL_SKILL = 174;
	// The stop buttons and reset, whose scripts cast the normal speed at once on their use, before the server hears of it
	constexpr std::array<LOT, 3> NORMAL_SPEED_BUTTONS = { 5879, 5936, 5951 };

	// user used self, whose client script casts skillID at self a moment later: the user may start it, and then the
	// normal speed at a stop button or reset
	void AllowCast(Entity& user, const Entity& self, uint32_t skillID);

	/**
	 * Ends the speeds the user has from earlier uses, on the server and in the user's client (CancelSkillCast ends
	 * every running duration there). The client only counts the slowest slow while one is on, and the normal speed's
	 * 500 counts for nothing, so play's slow would otherwise stay after stop and reset.
	 */
	void End(Entity& user);
}

/**
 * Every use of the prototype's controls and buttons ends there: the client keeps the used object as the player's
 * interaction until it is told the use is over, and skips another use of the same object until then. The place
 * pieces, trash, reset, controls and buttons are used again and again.
 */
namespace GpUse {
	// Tells the user's client its use of self is over (TerminateInteraction from the interaction, self ending it)
	void End(const Entity& user, const Entity& self);
}

// The cancel button (L_GP_cancel, an empty script): the use only ends
class GpEndUse : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
};

// L_GP_stop-play_client and _02 (stop buttons with no server script): the use ends, and with it the play speed
class GpStopPlay : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
};

// L_GP_play_client and L_GP_play_02_client (play buttons with no server script): the play speed
class GpPlay : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
};

// L_GP_level: the level piece joins the Level group (the client's play button lowers it)
class GpLevel : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
};

/**
 * The death planes in the water (L_GP_death-left_client and L_GP_death-right_client): a player who falls in is held,
 * drowns, and 2 s later is put back on its side's bank. The scripts' check for players can never pass in the client,
 * so the server does it on its own collision with the plane. The fire and spike traps do the same with their own
 * animation (GpTrap).
 */
class GpDeathPlane : public CppScripts::Script {
public:
	GpDeathPlane(std::string timerName, const NiPoint3& bank, std::u16string animation = u"drown")
		: m_TimerName{ std::move(timerName) }, m_Bank{ bank }, m_Animation{ std::move(animation) } {}

	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);

	static constexpr const char16_t* DROWNING = u"DrownPlayer";
	static constexpr float DROWN_TIME = 2.0f;

	static GpDeathPlane Left() { return { "LeftDeathTeleport", { -173.5f, 190.0f, -561.74f } }; }
	static GpDeathPlane Right() { return { "RightDeathTeleport", { -106.02f, 189.99f, -561.75f } }; }
	// L_GP_fire-trap_client and L_GP_spike-trap_client: both put the player on the right bank
	static GpDeathPlane Fire() { return { "FireDeathTeleport", { -106.02f, 189.99f, -561.75f }, u"burn" }; }
	static GpDeathPlane Spike() { return { "SpikeDeathTeleport", { -106.02f, 189.99f, -561.75f }, u"shocked" }; }
private:
	std::string m_TimerName;
	NiPoint3 m_Bank;
	std::u16string m_Animation;
};
