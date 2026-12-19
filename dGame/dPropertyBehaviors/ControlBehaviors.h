#pragma once

#ifndef __CONTROLBEHAVIORS__H__
#define __CONTROLBEHAVIORS__H__

#include <map>
#include <optional>
#include <string>

#include "BlockDefinition.h"
#include "Singleton.h"

class Action;
class AMFArrayValue;
class Entity;
class ModelComponent;
class SystemAddress;

// Type definition to clarify what is used where
typedef std::string BlockName;					//! A block name

struct ControlBehaviorContext {
	ControlBehaviorContext(const AMFArrayValue& args, ModelComponent* modelComponent, Entity* modelOwner) noexcept
		: arguments{ args }, modelComponent{ modelComponent }, modelOwner{ modelOwner } {
	};

	operator bool() const {
		return modelComponent != nullptr && modelOwner != nullptr;
	}

	std::reference_wrapper<const AMFArrayValue> arguments;
	ModelComponent* modelComponent;
	Entity* modelOwner;
};

class ControlBehaviors: public Singleton<ControlBehaviors> {
public:
	ControlBehaviors();
	/**
	 * @brief Main driver for processing Property Behavior commands
	 *
	 * @param modelEntity The model that sent this command
	 * @param arguments The arguments formatted as an AMFArrayValue
	 * @param command The command to perform
	 * @param modelOwner The owner of the model which sent this command
	 */
	void ProcessCommand(Entity* const modelEntity, const AMFArrayValue& arguments, const std::string_view command, Entity* const modelOwner);

	/**
	 * @brief Gets a blocks parameter values by the name
	 * No exception will be thrown in this function.
	 * 
	 * @param blockName The block name to get the parameters of
	 * 
	 * @return A pair of the block parameter name to its typing
	 */
	[[nodiscard]] std::optional<BlockDefinition> GetBlockInfo(const std::string_view blockName);
private:
	void RequestUpdatedID(ControlBehaviorContext& context);
	void SendBehaviorListToClient(const ControlBehaviorContext& context);
	void SendBehaviorBlocksToClient(ControlBehaviorContext& context);

	/**
	 * @brief Checks an action from a client against the limits in the blocksdef file
	 *
	 * @param action The action to check
	 *
	 * @return true if the block exists and its value is within the limits
	 */
	[[nodiscard]] bool IsActionValid(const Action& action);

	std::map<BlockName, BlockDefinition, std::less<>> blockTypes{};

	// If false, property behaviors will not be able to be edited.
	bool isInitialized = false;
};

#endif  //!__CONTROLBEHAVIORS__H__
