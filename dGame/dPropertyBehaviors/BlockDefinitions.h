#pragma once

#ifndef __BLOCKDEFINITIONS__H__
#define __BLOCKDEFINITIONS__H__

#include <istream>
#include <optional>
#include <string_view>

#include "BlockDefinition.h"

/**
 * The client's block definitions (ui/ingame/blocksdef.xml): for each behavior block, the default and the limits of its
 * value. They are read once, the first time a behavior editor command needs them, and never change. Without them
 * property behaviors cannot be edited (the definitions are what the server checks a client's values against).
 */
namespace BlockDefinitions {
	// Whether the definitions are read: a model takes no editor commands until they are
	[[nodiscard]] bool Loaded();

	// Reads them from the client's file when that has not been tried yet (nothing without the client's files)
	void Load();

	// Reads them from a definitions file's text instead of the client's file
	bool Parse(std::istream& blocksDef);

	// Forgets the definitions (a new world, tests)
	void Clear();

	/**
	 * @brief Gets a block's definition by its name
	 *
	 * @return the block's default value and limits, or nothing for a block that is not defined
	 */
	[[nodiscard]] std::optional<BlockDefinition> Get(std::string_view blockName);
}

#endif  //!__BLOCKDEFINITIONS__H__
