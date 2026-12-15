#ifndef HEADSPACEPICKER_H
#define HEADSPACEPICKER_H

#include "dCommonVars.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class Entity;
struct CDPropertyTemplate;
struct ZoneFile;

namespace GameMessages {
	struct MessageBoxRespond;
	struct UIMessageServerToSingleClient;
}

/**
 * The Headspace picker: the HomeSpaceCustomizationConfirm window (res/ui/ingame), five slots of a Headspace map's name
 * and picture (res/textures/ui/homespace/<mapID>.tga). The server opens it with the UI message
 * StartHomeSpaceCustomization, whose args are HomeSpace01_Name .. HomeSpace05_Name and HomeSpace01_mapID ..
 * HomeSpace05_mapID; an empty slot has neither. The player picks a slot; OK and Cancel answer with MessageBoxRespond
 * to the player: identifier HomeSpaceCustomizationConfirmed, iButton 1 (OK) or 0 (Cancel), userData the chosen
 * map ID.
 *
 * It is shown by a Headspace's launcher to a player who has no Headspace yet. The object that showed it acts on the
 * answer (Answer).
 */
namespace HeadspacePicker {
	constexpr std::string_view StartMessage = "StartHomeSpaceCustomization";
	constexpr std::u16string_view AnswerIdentifier = u"HomeSpaceCustomizationConfirmed";
	constexpr size_t SlotCount = 5;
	constexpr int32_t OkButton = 1;

	/**
	 * The maps the picker offers: every Headspace map (a PropertyTemplate row of type 3) that `accessible` allows, once
	 * each, in template ID order, with `first` ahead of the others when it is one of them; at most SlotCount.
	 */
	std::vector<LWOMAPID> ChooseMaps(const std::vector<CDPropertyTemplate>& templates, LWOMAPID first, const std::function<bool(LWOMAPID)>& accessible);

	// ChooseMaps over the loaded PropertyTemplate rows and the maps this server can load
	std::vector<LWOMAPID> Maps(LWOMAPID first);

	// Every Headspace map in the PropertyTemplate rows, in template ID order
	std::vector<LWOMAPID> AllMaps();

	// The display name of the zone's property path named `pathName` (a template's spawnName); nullopt when the zone has
	// no such property path or it has no name
	std::optional<std::string> PropertyPathName(const ZoneFile& zone, std::string_view pathName);

	// A slot's name: its property path's display name, or without one the zone's display name, which the window looks
	// up in the client's locale
	std::string SlotName(LWOMAPID map, const std::optional<std::string>& pathName);

	// SlotName with the map's own zone file and template: the path is the one the map's PropertyTemplate row names
	// (spawnName). The files are read once.
	std::string SlotName(LWOMAPID map);

	// The message that opens the window for player with these maps (at most SlotCount are used), each named by name
	GameMessages::UIMessageServerToSingleClient MakeStart(LWOOBJID player, const std::vector<LWOMAPID>& maps,
		const std::function<std::string(LWOMAPID)>& name = [](LWOMAPID map) { return SlotName(map); });

	// Whether a MessageBoxRespond is the window's answer
	bool IsAnswer(const GameMessages::MessageBoxRespond& msg);

	// The map the player chose: an OK naming one of the offered maps. Nothing for Cancel or any other answer.
	std::optional<LWOMAPID> ChosenMap(const GameMessages::MessageBoxRespond& msg, const std::vector<LWOMAPID>& offered);

	// Whether the character with this property clone owns a Headspace
	bool OwnsHeadspace(LWOCLONEID cloneId);

	/**
	 * Opens the window for player on behalf of source (a Headspace launcher), `first` first. The
	 * player's CharacterComponent remembers what was offered for the answer. False, and nothing is sent, when there is
	 * no Headspace map to offer.
	 */
	bool Show(Entity& player, const Entity& source, LWOMAPID first);

	// The answer reached the player: the object that showed the window acts on it (nothing chosen is a Cancel)
	void Answer(Entity& player, LWOOBJID source, std::optional<LWOMAPID> chosen);
}

#endif  //!HEADSPACEPICKER_H
