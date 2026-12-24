#pragma once

#include "dCommonVars.h"

struct SystemAddress;

namespace WorldPackets {
	enum class eUgcResourceType : uint8_t;
};

/**
 * Answers the client's REQUEST_UGC_MANIFEST_INFO for icons (DDS). The client sends it when its UGCUSE3DSERVICES is off (its default),
 * and needs the MD5 and size of the icon before it uses or downloads the icon from its UGCSERVERDIR
 * (BrickModels/UserMade/<id % 1000>/<id>.dds.sd0).
 *
 * The answer is the checksum stored in ugc_file_checksums by whatever made the icon. An icon not made yet is asked of the master
 * (UgcRenderer makes car and rocket icons on demand), which answers with UGC_ICON_RESPONSE once it is made or at once when it won't be.
 * Checksums are kept for 10 minutes and the master's no for 10 seconds, so the models a client sees don't each cost a query and a master round trip.
 * An icon whose file was deleted from ugc_output_dir is asked of the master again, which makes it again.
 * Nothing is answered unless ugc_manifest is 1: a client that can't connect to its UGC server when downloading is logged out.
 * For the same reason the answers are held while the master says the UGC server doesn't serve icons, and sent once it does.
 * The other files (LXFML, NIF, HKX) are of placed models, which the client builds itself from the LXFML it is sent, so they are not answered.
 */
namespace UgcManifest {
	void OnRequest(const SystemAddress& sysAddr, const LWOOBJID blueprintId, const WorldPackets::eUgcResourceType resourceType);

	/**
	 * The master's answer to the request for a blueprint's icon: the clients waiting for it are answered when it was made
	 * @param made Whether the icon was made
	 */
	void OnIconResponse(const LWOOBJID blueprintId, const bool made);

	/**
	 * The master tells whether the UGC server serves icons. Until it first does, it is taken not to.
	 * @param isUp Whether it does: the answers held until it did are sent
	 */
	void OnUgcServerStatus(const bool isUp);

	// Forgets the requests nobody answered
	void Update();

	// The client went back to character select: its waiting requests are dropped. Its request limit is kept, so going back can't refill it.
	void OnCharacterSelect(const SystemAddress& sysAddr);

	// The client left: its waiting requests and its request limit are dropped
	void OnDisconnect(const SystemAddress& sysAddr);
};
