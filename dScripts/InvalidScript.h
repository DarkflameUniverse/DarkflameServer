#pragma once
#include "CppScripts.h"

// The script of an object whose script has no C++ port: it handles nothing
class InvalidScript : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override {}
};
