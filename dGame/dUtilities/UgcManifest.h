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
 * (UgcRenderer makes car and rocket icons on demand) and answered once it is made, with Update looking again every few seconds for a while.
 * Nothing is answered unless ugc_manifest is 1: a client that can't connect to its UGC server when downloading is logged out.
 * The other files (LXFML, NIF, HKX) are of placed models, which the client builds itself from the LXFML it is sent, so they are not answered.
 */
namespace UgcManifest {
	void OnRequest(const SystemAddress& sysAddr, const LWOOBJID blueprintId, const WorldPackets::eUgcResourceType resourceType);

	// Answers the waiting requests whose icons have been made since and forgets the ones that waited too long
	void Update();

	// The client left or went back to character select: its waiting requests are dropped
	void OnDisconnect(const SystemAddress& sysAddr);
};
