#ifndef MODULARBUILDCOMPONENT_H
#define MODULARBUILDCOMPONENT_H

#include "Component.h"
#include "eReplicaComponentType.h"

#include "NiPoint3.h"

#include <vector>

namespace GameMessages {
	struct CheckWithinBounds;
	struct ModularBuildFinish;
	struct SetBuildMode;
}

/**
 * Modular build (rocket and car building), as the client's LWOModularBuildComponent makes it from the registry. Nothing of it is sent in a construction.
 * The build border next to it (BuildBorderComponent) starts the build; this takes the player's messages of it.
 */
class ModularBuildComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::REBUILD;

	static constexpr const char16_t* BOUNDARY_MESSAGE = u"%[PRECONDITION_BUILD_BOUNDARY]";

	ModularBuildComponent(Entity* parent, const int32_t componentID);

	// The build area of the component's row (its border)
	void LoadDataFromTemplate() override;

	// A within shape precondition (the thinking hat): whether the point is in the build area, its border taken where
	// the object stands (X and Z only). The reason is always the build boundary line.
	bool MsgCheckWithinBounds(GameMessages::CheckWithinBounds& msg);

	const std::vector<NiPoint3>& GetBorder() const { return m_Border; }
	void SetBorder(std::vector<NiPoint3> border) { m_Border = std::move(border); }

	// The player finished the build with these parts (3: a rocket, 7: a car). Only a player that used this border is
	// heard, and the parts must be theirs: the finished build goes to their models.
	bool MsgModularBuildFinish(GameMessages::NetGameMsgEvent<GameMessages::ModularBuildFinish>& event);

	// The player started or stopped building here (the client's SetBuildMode): they name themselves, and going in needs
	// that they used this border. They alone are told.
	bool MsgSetBuildMode(GameMessages::NetGameMsgEvent<GameMessages::SetBuildMode>& event);

private:
	// The build area's corners in object space
	std::vector<NiPoint3> m_Border;
};

#endif // MODULARBUILDCOMPONENT_H
