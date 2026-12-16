#ifndef ERACINGPLAYEREVENTTYPE_H
#define ERACINGPLAYEREVENTTYPE_H

#include <cstdint>

// RacingPlayerEvent event types (scripts give them by name)
enum class eRacingPlayerEventType : int32_t {
	INVALID = 0,
	SMASHED_SOMETHING,
	POWERUP_IMAGINATION,
	PLAYER_SMASHED,
	FINISHED_RACE,
};

#endif // ERACINGPLAYEREVENTTYPE_H
