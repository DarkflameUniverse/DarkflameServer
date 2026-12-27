#ifndef WORLDPACKETS_H
#define WORLDPACKETS_H

#include "dCommonVars.h"
#include <array>
#include <vector>
#include <string>

class User;
struct SystemAddress;
enum class eGameMasterLevel : uint8_t;
enum class eCharacterCreationResponse : uint8_t;
enum class eRenameResponse : uint8_t;
namespace RakNet {
	class BitStream;
};

struct HTTPMonitorInfo {
	uint16_t port = 80;
	bool openWeb = false;
	bool supportsSum = false;
	bool supportsDetail = false;
	bool supportsWho = false;
	bool supportsObjects = false;
	void Serialize(RakNet::BitStream &bitstream) const;
};

namespace WorldPackets {
	// The kinds of file the client keeps for a UGC blueprint
	enum class eUgcResourceType : uint8_t {
		LXFML = 0,
		NIF,
		HKX,
		DDS
	};

	// Client -> world, when the client's UGCUSE3DSERVICES is off (its default): asks for the MD5 and size of one of a blueprint's files.
	struct RequestUgcManifestInfo {
		bool Deserialize(RakNet::BitStream& bitStream);

		LWOOBJID blueprintId{};
		eUgcResourceType resourceType{};
	};

	// Client -> world, each time the client finishes loading a UGC file without downloading it with HTTP status 200
	// (FinishResourceRequest), including when it loads a copy it already has, which it reports as status 0.
	// The client logs itself out when a download fails to connect.
	struct UgcDownloadFailed {
		bool Deserialize(RakNet::BitStream& bitStream);

		uint32_t resourceType{}; // eUgcResourceType, as a uint32_t
		LWOOBJID blueprintId{};
		uint32_t statusCode{}; // The HTTP status, or 0 when nothing was downloaded or it couldn't connect
		LWOOBJID characterId{};
	};

	// World -> client, the answer to RequestUgcManifestInfo. The client checks a file it has against it and downloads the file when it differs.
	// With valid false it uses a file it has as it is and downloads one only when it has none.
	// The client ignores the answer unless it is exactly 37 bytes after the 0x53 byte.
	struct UgcManifestResponse {
		void Serialize(RakNet::BitStream& bitStream) const;

		LWOOBJID blueprintId{};
		eUgcResourceType resourceType{};
		bool valid{};
		uint32_t fileSize{}; // Of the inflated file
		std::array<uint8_t, 16> md5{}; // Of the inflated file
	};

	void SendLoadStaticZone(const SystemAddress& sysAddr, float x, float y, float z, uint32_t checksum, LWOZONEID zone);
	void SendCharacterCreationResponse(const SystemAddress& sysAddr, eCharacterCreationResponse response);
	void SendCharacterRenameResponse(const SystemAddress& sysAddr, eRenameResponse response);
	void SendCharacterDeleteResponse(const SystemAddress& sysAddr, bool response);
	void SendTransferToWorld(const SystemAddress& sysAddr, const std::string& serverIP, uint32_t serverPort, bool mythranShift);
	void SendServerState(const SystemAddress& sysAddr);
	void SendCreateCharacter(const SystemAddress& sysAddr, int64_t reputation, LWOOBJID player, const std::string& xmlData, const std::u16string& username, eGameMasterLevel gm, const LWOCLONEID cloneID);
	void SendChatModerationResponse(const SystemAddress& sysAddr, bool requestAccepted, uint32_t requestID, const std::string& receiver, std::set<std::pair<uint8_t, uint8_t>> unacceptedItems);
	void SendGMLevelChange(const SystemAddress& sysAddr, bool success, eGameMasterLevel highestLevel, eGameMasterLevel prevLevel, eGameMasterLevel newLevel);
	void SendHTTPMonitorInfo(const SystemAddress& sysAddr, const HTTPMonitorInfo& info);
	void SendDebugOuput(const SystemAddress& sysAddr, const std::string& data);
	void SendUgcManifestResponse(const SystemAddress& sysAddr, const UgcManifestResponse& response);
}

#endif // WORLDPACKETS_H
