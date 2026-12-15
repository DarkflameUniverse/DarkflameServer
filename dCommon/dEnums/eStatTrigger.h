#ifndef ESTATTRIGGER_H
#define ESTATTRIGGER_H

#include <cstdint>

// A stat trigger's stat (AddStatTrigger, StatEventTriggered), as the faction trigger component numbers it
enum class eStatTriggerStat : int32_t {
	INVALID_STAT = 0,
	HEALTH = 1,
	ARMOR = 2,
	IMAGINATION = 3
};

// How a stat trigger compares the stat with its value
enum class eStatTriggerOperator : int32_t {
	INVALID_OPER = 0,
	EQUAL = 1,
	NOT_EQUAL = 2,
	GREATER = 3,
	GREATER_EQUAL = 4,
	LESS = 5,
	LESS_EQUAL = 6
};

#endif // ESTATTRIGGER_H
