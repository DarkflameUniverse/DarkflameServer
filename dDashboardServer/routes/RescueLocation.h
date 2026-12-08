#pragma once

#include <cstdint>
#include <string>

#include "tinyxml2.h"

namespace RescueLocation {
	// Moves a saved character to a zone's spawn point. The saved location is one block the world server writes together
	// (lzid is the zone, instance and clone packed together, lwid the zone again, lnzid the last non-instance zone,
	// lzcs the checksum of the zone, tscene the spawn point), and Character::Load reads both lzid and lwid, so all of
	// them are rewritten for the destination (a plain world, no instance or clone) rather than only lwid. A zeroed
	// position makes the world use the zone's default spawn point.
	inline void Apply(tinyxml2::XMLElement& charEl, uint32_t zoneId, const std::string& spawnPoint) {
		charEl.SetAttribute("lzid", static_cast<uint64_t>(zoneId));
		charEl.SetAttribute("lwid", static_cast<uint32_t>(zoneId));
		charEl.SetAttribute("lnzid", static_cast<uint32_t>(zoneId));
		// The checksum belongs to the zone the character was saved in; the world writes the right one on its next save
		charEl.DeleteAttribute("lzcs");
		for (const char* attr : { "lzx", "lzy", "lzz", "lzrx", "lzry", "lzrz" }) charEl.SetAttribute(attr, "0");
		charEl.SetAttribute("lzrw", "1");
		// The world puts an arriving character on the spawn point its target scene names (Entity::Initialize)
		charEl.SetAttribute("tscene", spawnPoint.c_str());
	}
}
