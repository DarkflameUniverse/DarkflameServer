#pragma once

#include <cstdint>

// Where a handler of an object's message runs among the object's other handlers: lowest first, and in the order they
// were registered among equals (the object's own, then its components' in the order they were made). A script hears a
// use before the components, and the level's trigger (made after every component) hears it before the script.
enum class MsgOrder : int8_t {
	BeforeScript = -2,
	Script = -1,
	Normal = 0,
};
