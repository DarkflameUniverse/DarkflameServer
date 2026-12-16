#ifndef EPETNOTIFICATIONTYPE_H
#define EPETNOTIFICATIONTYPE_H

#include <cstdint>

// NotifyPet / ClientNotifyPet's iPetNotificationType: the client's values that are known. The client hides its pet
// over 2 s for OWNER_DIED and shows it over 8 s for OWNER_RESURRECTED; it sends OWNER_USED_BOUNCER to its pet when its
// player bounces with the pet out.
enum class ePetNotificationType : int32_t {
	OWNER_DIED = 1,
	OWNER_USED_BOUNCER = 3,
	OWNER_RESURRECTED = 11,
};

#endif // EPETNOTIFICATIONTYPE_H
