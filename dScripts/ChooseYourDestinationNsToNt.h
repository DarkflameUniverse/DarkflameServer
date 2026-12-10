#pragma once

class AMFArrayValue;

class ChooseYourDestinationNsToNt
{
public:
	// The choice box's arguments, built for each use: named for this door (its callback) with both destinations
	static void FillChoiceBoxArgs(const Entity& self, AMFArrayValue& args);
	bool CheckChoice(Entity* self, Entity* player);
	void SetDestination(Entity* self, Entity* player);
	void BaseChoiceBoxRespond(Entity* self, Entity* sender, int32_t button, const std::u16string& buttonIdentifier, const std::u16string& identifier);
};
