#ifndef NEWSHOTPROPERTIES_H
#define NEWSHOTPROPERTIES_H

#include "PropertyMessages.h"

#include <chrono>
#include <functional>
#include <vector>

/**
 * The properties the news screen shows as "Today's Top Properties", read from the property tables and the dashboard's
 * choices (see HotPropertySlots.h). The answer is the same for every player, so the server keeps one copy for a
 * little while. CharacterComponent sends it (GetHotPropertyData).
 */
namespace NewsHotProperties {
	using Info = GameMessages::NewsSendHotPropertiesInfoToClient::HotPropertyInfo;

	/**
	 * What each slot shows, as chosen on the dashboard (featured_properties, featured_properties_settings), resolved by
	 * HotPropertySlots::Resolve so no property is shown twice. Every entry carries its slot's template id, whatever
	 * world the property is on: that is what puts it in the slot. Empty slots are left out. Main thread (database).
	 */
	std::vector<Info> Load();

	// Keeps what a loader returned for MAX_AGE; a loader that throws leaves an empty list (until the next load)
	class Cache {
	public:
		using Loader = std::function<std::vector<Info>()>;
		static constexpr std::chrono::seconds MAX_AGE{ 30 };

		explicit Cache(Loader loader);
		const std::vector<Info>& Get(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());

	private:
		Loader m_Loader;
		std::vector<Info> m_Properties;
		std::chrono::steady_clock::time_point m_LoadedAt{};
		bool m_Loaded = false;
	};

	// The server's copy, loaded with Load
	Cache& Shared();
}

#endif // NEWSHOTPROPERTIES_H
