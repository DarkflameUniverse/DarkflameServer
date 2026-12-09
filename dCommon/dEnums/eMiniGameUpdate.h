#ifndef __EMINIGAMEUPDATE__H__
#define __EMINIGAMEUPDATE__H__

#include <cstdint>

// What a MiniGameUpdateClient's data holds: a u32 of these, then that update's values. The client applies an update
// only when the data is exactly its type's size (in bytes, the type included).
enum class eMiniGameUpdate : uint32_t {
	TEAM_SKILLS = 0,    // 24: five skill IDs (i32) the local character gets, after losing its own
	TEAM_SCORE = 1,     // 16: team ID (u32), score type (u32, under 10), score (float)
	PLAYER_SCORE = 2,   // 20: player ID (u64), score type (u32, under 10), score (float)
	PLAYER_TEAM = 3,    // 16: player ID (u64), team ID (u32): the player leaves its team for this one
	SWAP_TEAMS = 4,     // 4: the first two teams change places
	REMOVE_PLAYER = 5,  // 12: player ID (u64): out of its team and the activity
	TEAM_COLOR = 6,     // 12: team ID (u32), color (i32)
	PARAMETERS = 7,     // 12: number of teams (u32), players per team (u32): new, empty teams
	TEAM_SCORES = 8,    // 48: team ID (u32), ten scores (float)
	PLAYER_SCORES = 9   // 52: player ID (u64), ten scores (float)
};

#endif  //!__EMINIGAMEUPDATE__H__
