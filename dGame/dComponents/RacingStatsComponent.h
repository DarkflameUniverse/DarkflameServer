#ifndef RACINGSTATSCOMPONENT_H
#define RACINGSTATSCOMPONENT_H

#include "Component.h"
#include "eReplicaComponentType.h"
#include "RacingMessages.h"

#include <string>

/**
 * Racing stats, as the client's LWORacingStatsComponent (component 74, on the race car 8092).
 * Sums the five racing stats (top speed, acceleration, handling, stability, imagination) of the car's parts: every
 * part LOT in its module assembly that has a racing module component (63) adds its RacingModuleComponent row; parts
 * without one add nothing. Answers GetRacingStatModifiers with the totals; SetRacingStatModifiers replaces them.
 * The totals stay here: the client's car has no racing stats, so its physics (and imagination tank) use the plain
 * VehiclePhysics row, and nothing applies these totals to the car.
 * Nothing of it is sent in a construction.
 */
class RacingStatsComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::RACING_STATS;

	RacingStatsComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {}

	// Sums the module assembly's parts. Run again when the parts change (the server sets a race car's parts after
	// it is made; the client has them from the construction before its startup).
	void LoadDataFromTemplate() override;
	void Startup() override;

	bool MsgGetRacingStatModifiers(GameMessages::GetRacingStatModifiers& msg);
	bool MsgSetRacingStatModifiers(GameMessages::SetRacingStatModifiers& msg);

	const GameMessages::RacingStatModifiers& GetModifiers() const { return m_Modifiers; }

	// The totals of a module assembly part list ("lot;lot;..." or "lot+lot+...")
	static GameMessages::RacingStatModifiers SumParts(const std::u16string& parts);

	// One stat of the totals by its VehicleStatMap name (TopSpeed, Acceleration, Handling, Stability, Imagination);
	// 0 for any other name
	static float GetByStatName(const GameMessages::RacingStatModifiers& modifiers, const std::string& name);

private:
	GameMessages::RacingStatModifiers m_Modifiers{};
};

#endif // RACINGSTATSCOMPONENT_H
