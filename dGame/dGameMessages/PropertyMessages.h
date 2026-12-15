#ifndef PROPERTYMESSAGES_H
#define PROPERTYMESSAGES_H

#include "GameMessages.h"

#include "NiQuaternion.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

class AMFArrayValue;

// Game messages for properties: renting, the property data, browsing and entering properties, placing and editing
// models, property behaviors, reports and the news screen's top properties.
// Field names follow the client (legouniverse.exe 1.10.64); fields are listed in wire order.
// Messages received from a client hand their work to the property components (PropertyManagementComponent,
// PropertyVendorComponent, PropertyEntranceComponent, MultiZoneEntranceComponent) as the old handlers did.
namespace GameMessages {
	// Server -> client. No payload.
	struct OpenPropertyVendor : public NetGameMsg {
		OpenPropertyVendor() : NetGameMsg(MessageType::Game::OPEN_PROPERTY_VENDOR) {}
	};

	// Server -> client. No payload. Targets the property management object.
	struct OpenPropertyManagement : public NetGameMsg {
		OpenPropertyManagement() : NetGameMsg(MessageType::Game::OPEN_PROPERTY_MANAGEMENT) {}
	};

	// Server -> client. The client reads it with PropertyData::Deserialize.
	struct DownloadPropertyData : public NetGameMsg {
		DownloadPropertyData() : NetGameMsg(MessageType::Game::DOWNLOAD_PROPERTY_DATA) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		// PropertyData::moderationStatus
		enum RejectionStatus : uint32_t {
			REJECTION_STATUS_APPROVED = 0,
			REJECTION_STATUS_PENDING = 1,
			REJECTION_STATUS_REJECTED = 2
		};

		LWOOBJID propertyId{};
		int32_t templateId{};
		uint16_t mapId{};
		uint16_t vendorMapId{};
		uint32_t cloneId{};
		std::u16string name{};
		std::u16string description{};
		std::u16string ownerName{};
		LWOOBJID ownerId{};
		uint32_t propertyType{};
		uint32_t sizeCode{}; // the template's size code: 1 is the entire zone, where the client checks no build bounds
		int32_t minPrice{};      // the rent each term (PropertyTemplate.minimumPrice): the plaque's rent, the vendor's cost
		int32_t rentalPeriod{};  // the term's count (PropertyTemplate.rentDuration), as in "1 month"
		int64_t rentDueDate{};   // when the rent is due, UTC seconds: the plaque's time left
		int32_t rentAmount{};    // not shown by the client
		uint64_t reputation{};
		std::u16string spawnName{};
		std::u16string templateName{};
		std::u16string templateDescription{};
		int32_t periodType{};    // the term's unit (PropertyTemplate.durationType); 0 is free, with no Renew button
		uint32_t votes{};
		int32_t reputationPerMin{};
		uint8_t renew{};
		LWOOBJID ownerAccountID{};
		uint32_t moderationStatus{};
		std::u16string rejectionReason{};
		uint64_t lastLogoutTime{};
		uint32_t dueDateOfMonth{}; // the day of the month the rent is due
		uint32_t repAchievementReq{};
		NiPoint3 zonePosition{};
		float maxBuildHeight{};
		uint64_t rentalDate{};
		uint8_t accessType{};
		std::vector<NiPoint3> pathPositions{}; // u32 count, then the points
	};

	// Server -> client.
	struct PropertyRentalResponse : public NetGameMsg {
		PropertyRentalResponse() : NetGameMsg(MessageType::Game::PROPERTY_RENTAL_RESPONSE) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOCLONEID cloneid{};
		uint32_t code{};
		LWOOBJID propertyID{};
		int64_t rentdue{};
	};

	// Client -> server, to the property plaque, with no payload: the plaque window's Renew button (one more term).
	struct RenewProperty : public NetGameMsg {
		RenewProperty() : NetGameMsg(MessageType::Game::RENEW_PROPERTY) {}
	};
	using RenewPropertyEvent = NetGameMsgEvent<RenewProperty>;

	// Server -> client, to the property plaque: the answer to RenewProperty. result false shows UI_PROPERTY_NO_COINS.
	// newExpiration and remainingMoney are each a flag bit and, when not 0, an s64; result is a bit.
	struct RenewPropertyResult : public NetGameMsg {
		RenewPropertyResult() : NetGameMsg(MessageType::Game::RENEW_PROPERTY_RESULT) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		int64_t newExpiration{};  // the new due date, UTC seconds
		int64_t remainingMoney{}; // the player's coins after paying
		bool result{};
	};

	// Server -> client. No payload. Opens the property browser of a property launch pad.
	struct PropertyEntranceBegin : public NetGameMsg {
		PropertyEntranceBegin() : NetGameMsg(MessageType::Game::PROPERTY_ENTRANCE_BEGIN) {}
	};

	// Server -> client. One page of the property browser.
	struct PropertySelectQuery : public NetGameMsg {
		PropertySelectQuery() : NetGameMsg(MessageType::Game::PROPERTY_SELECT_QUERY) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		// One property, as the client's PropertyInfo.
		struct PropertyInfo {
			LWOCLONEID cloneId{ LWOCLONEID_INVALID };
			std::u16string ownerName{};
			std::u16string name{};
			std::u16string description{};
			float reputation{};
			bool isBff{};
			bool isFriend{};
			bool isModApproved{};
			bool isAlt{};
			bool isOwned{};
			uint32_t accessType{};
			uint64_t dateLastPublished{};
			float performanceCost{};
		};

		int32_t navOffset{};
		bool thereAreMore{};
		int32_t cloneId{};
		bool hasFeaturedProperty{};
		bool wasFriends{};
		std::vector<PropertyInfo> properties{}; // u32 count, then the entries
	};

	// Server -> client. Every model on the property: pairs of (model object, model item).
	struct GetModelsOnProperty : public NetGameMsg {
		GetModelsOnProperty() : NetGameMsg(MessageType::Game::GET_MODELS_ON_PROPERTY) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		std::vector<std::pair<LWOOBJID, LWOOBJID>> models{}; // u32 count, then both IDs of each pair
	};

	// Server -> client. Laid out as the client's PlaceModelResponse::Deserialize reads it: every field is
	// optional and the rotation is a w, x, y, z quaternion. response is 14 when a model was placed and 16 when one was
	// taken off the property (picked up or put away).
	struct PlaceModelResponse : public NetGameMsg {
		PlaceModelResponse() : NetGameMsg(MessageType::Game::PLACE_MODEL_RESPONSE) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		NiPoint3 position{ NiPoint3Constant::ZERO }; // optional
		LWOOBJID propertyPlaqueID{ LWOOBJID_EMPTY }; // optional
		int32_t response{}; // optional
		NiQuaternion rotation{ QuatUtils::IDENTITY }; // optional
	};

	// Server -> client. No payload. Makes the client ask for the property's models again (PropertyContentsFromClient);
	// a live server sent it after a brick by brick save and after placing a model.
	struct RequeryPropertyModels : public NetGameMsg {
		RequeryPropertyModels() : NetGameMsg(MessageType::Game::REQUERY_PROPERTY_MODELS) {}
	};

	// Server -> client. Sent with id HANDLE_UGC_POST_CREATE_BASED_ON_EDIT_MODE (1301), which the client names
	// HandleUGCEquipPreCreateBasedOnEditMode.
	struct HandleUGCEquipPreCreateBasedOnEditMode : public NetGameMsg {
		HandleUGCEquipPreCreateBasedOnEditMode() : NetGameMsg(MessageType::Game::HANDLE_UGC_POST_CREATE_BASED_ON_EDIT_MODE) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		int32_t modelCount{};
		LWOOBJID modelID{};
	};

	// Server -> client.
	struct HandleUGCEquipPostDeleteBasedOnEditMode : public NetGameMsg {
		HandleUGCEquipPostDeleteBasedOnEditMode() : NetGameMsg(MessageType::Game::HANDLE_UGC_POST_DELETE_BASED_ON_EDIT_MODE) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID invItem{};
		int32_t itemsTotal{}; // optional
	};

	// Client -> server.
	struct SetPropertyAccess : public NetGameMsg {
		SetPropertyAccess() : NetGameMsg(MessageType::Game::SET_PROPERTY_ACCESS) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		uint8_t accessType{}; // optional
		int32_t renew{}; // optional
	};
	using SetPropertyAccessEvent = NetGameMsgEvent<SetPropertyAccess>;

	// Client -> server. A new name and description for the property (isProperty) or for a placed model (worldId: its object,
	// ugcId: its user model id).
	struct UpdatePropertyOrModelForFilterCheck : public NetGameMsg {
		UpdatePropertyOrModelForFilterCheck() : NetGameMsg(MessageType::Game::UPDATE_PROPERTY_OR_MODEL_FOR_FILTER_CHECK) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		bool isProperty{};
		LWOOBJID ugcId{};
		LWOOBJID playerId{};
		LWOOBJID worldId{};
		std::u16string newDescription{};
		std::u16string newName{};
	};
	using UpdatePropertyOrModelForFilterCheckEvent = NetGameMsgEvent<UpdatePropertyOrModelForFilterCheck>;

	// Client -> server. No payload.
	struct QueryPropertyData : public NetGameMsg {
		QueryPropertyData() : NetGameMsg(MessageType::Game::QUERY_PROPERTY_DATA) {}
	};
	using QueryPropertyDataEvent = NetGameMsgEvent<QueryPropertyData>;

	// Client -> server.
	struct PropertyEditorBegin : public NetGameMsg {
		PropertyEditorBegin() : NetGameMsg(MessageType::Game::PROPERTY_EDITOR_BEGIN) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		int32_t distanceType{}; // optional
		LWOOBJID propertyObjectID{ LWOOBJID_EMPTY }; // optional
		int32_t startMode{ 1 }; // optional
		bool startPaused{};
	};
	using PropertyEditorBeginEvent = NetGameMsgEvent<PropertyEditorBegin>;

	// Client -> server. No payload.
	struct PropertyEditorEnd : public NetGameMsg {
		PropertyEditorEnd() : NetGameMsg(MessageType::Game::PROPERTY_EDITOR_END) {}
	};
	using PropertyEditorEndEvent = NetGameMsgEvent<PropertyEditorEnd>;

	// Client -> server, to the property plaque. The owner started editing a property whose moderation status is not
	// 0 and asks for it to be 0 again (LWOPropertyManagementComponent). Laid out as the client writes it
	// (PropertyModerationAction::Serialize). Live sent no answer to it (3 in the captures).
	struct PropertyModerationAction : public NetGameMsg {
		PropertyModerationAction() : NetGameMsg(MessageType::Game::PROPERTY_MODERATION_ACTION) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID characterID{ LWOOBJID_EMPTY }; // optional
		std::u16string info;
		int32_t newModerationStatus{ -1 }; // optional
	};
	using PropertyModerationActionEvent = NetGameMsgEvent<PropertyModerationAction>;

	// Client -> server, to the property plaque, with no payload. A visitor answered the "the owner is starting to
	// build" dialog by leaving (LWOPropertyManagementComponent::onBuildModeVisitorConfirm).
	struct RequestLeaveProperty : public NetGameMsg {
		RequestLeaveProperty() : NetGameMsg(MessageType::Game::REQUEST_LEAVE_PROPERTY) {}
	};
	using RequestLeavePropertyEvent = NetGameMsgEvent<RequestLeaveProperty>;

	// Client -> server.
	struct PropertyContentsFromClient : public NetGameMsg {
		PropertyContentsFromClient() : NetGameMsg(MessageType::Game::PROPERTY_CONTENTS_FROM_CLIENT) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		bool queryDB{};
	};
	using PropertyContentsFromClientEvent = NetGameMsgEvent<PropertyContentsFromClient>;

	// Client -> server (DLU never sends it).
	struct ZonePropertyModelEquipped : public NetGameMsg {
		ZonePropertyModelEquipped() : NetGameMsg(MessageType::Game::ZONE_PROPERTY_MODEL_EQUIPPED) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID playerID{ LWOOBJID_EMPTY }; // optional
		LWOOBJID propertyID{ LWOOBJID_EMPTY }; // optional
	};
	using ZonePropertyModelEquippedEvent = NetGameMsgEvent<ZonePropertyModelEquipped>;

	// Client -> server.
	struct ZonePropertyModelRotated : public NetGameMsg {
		ZonePropertyModelRotated() : NetGameMsg(MessageType::Game::ZONE_PROPERTY_MODEL_ROTATED) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID playerID{ LWOOBJID_EMPTY }; // optional
		LWOOBJID propertyID{ LWOOBJID_EMPTY }; // optional
	};
	using ZonePropertyModelRotatedEvent = NetGameMsgEvent<ZonePropertyModelRotated>;

	// Client -> server.
	struct PlacePropertyModel : public NetGameMsg {
		PlacePropertyModel() : NetGameMsg(MessageType::Game::PLACE_PROPERTY_MODEL) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID modelID{};
	};
	using PlacePropertyModelEvent = NetGameMsgEvent<PlacePropertyModel>;

	// Client -> server. The client names message 793 CreateModelFromClient.
	struct UpdateModelFromClient : public NetGameMsg {
		UpdateModelFromClient() : NetGameMsg(MessageType::Game::CREATE_MODEL_FROM_CLIENT) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID modelID{};
		NiPoint3 position{};
		NiQuaternion rotation{ QuatUtils::IDENTITY }; // optional
	};
	using UpdateModelFromClientEvent = NetGameMsgEvent<UpdateModelFromClient>;

	// Client -> server.
	struct DeleteModelFromClient : public NetGameMsg {
		DeleteModelFromClient() : NetGameMsg(MessageType::Game::DELETE_MODEL_FROM_CLIENT) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID modelID{ LWOOBJID_EMPTY }; // optional
		int32_t reason{}; // optional
	};
	using DeleteModelFromClientEvent = NetGameMsgEvent<DeleteModelFromClient>;

	// Client -> server. Asks a property launch pad for a page of properties.
	struct PropertyEntranceSync : public NetGameMsg {
		PropertyEntranceSync() : NetGameMsg(MessageType::Game::PROPERTY_ENTRANCE_SYNC) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		bool includeNullAddress{};
		bool includeNullDescription{};
		bool playersOwn{};
		bool updateUI{};
		int32_t numResults{};
		int32_t reputationTime{};
		int32_t sortMethod{};
		int32_t startIndex{};
		std::string filterText{};
	};
	using PropertyEntranceSyncEvent = NetGameMsgEvent<PropertyEntranceSync>;

	// Client -> server. The player picked a property (or a world, on a multi zone entrance).
	struct EnterProperty1 : public NetGameMsg {
		EnterProperty1() : NetGameMsg(MessageType::Game::ENTER_PROPERTY1) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		int32_t index{};
		bool returnToZone{ true };
	};
	using EnterProperty1Event = NetGameMsgEvent<EnterProperty1>;

	// Client -> server.
	struct UpdatePropertyPerformanceCost : public NetGameMsg {
		UpdatePropertyPerformanceCost() : NetGameMsg(MessageType::Game::UPDATE_PROPERTY_PERFORMANCE_COST) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		float performanceCost{}; // optional
	};
	using UpdatePropertyPerformanceCostEvent = NetGameMsgEvent<UpdatePropertyPerformanceCost>;

	// Client -> server.
	struct ReportOffensiveModel : public NetGameMsg {
		ReportOffensiveModel() : NetGameMsg(MessageType::Game::REPORT_OFFENSIVE_MODEL) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		std::u16string description{};
		LWOOBJID offensiveObjectID{};
	};

	// Client -> server.
	struct ReportOffensiveProperty : public NetGameMsg {
		ReportOffensiveProperty() : NetGameMsg(MessageType::Game::REPORT_OFFENSIVE_PROPERTY) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		std::u16string description{};
		LWOOBJID propertyPlaqueObjectID{};
	};

	/**
	 * Client -> server. Every property behavior (model behavior editor) command.
	 * args is an AMF3 array; for AMF3 see https://rtmp.veriskope.com/pdf/amf3-file-format-spec.pdf
	 */
	struct ControlBehaviors : public NetGameMsg {
		ControlBehaviors();
		ControlBehaviors(ControlBehaviors&&) noexcept;
		~ControlBehaviors() override;
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		// The event takes the command's data over (the message cannot be copied)
		static constexpr bool kMoveIntoEvent = true;

		std::unique_ptr<AMFArrayValue> args{};
		std::string command{};
	};
	using ControlBehaviorsEvent = NetGameMsgEvent<ControlBehaviors>;

	// Client -> server. No payload. The news screen asks for today's top properties.
	struct GetHotPropertyData : public NetGameMsg {
		GetHotPropertyData() : NetGameMsg(MessageType::Game::GET_HOT_PROPERTY_DATA) {}
	};
	using GetHotPropertyDataEvent = NetGameMsgEvent<GetHotPropertyData>;

	/**
	 * Server -> client. The news screen's "Today's Top Properties" (GM 1510), the answer to GetHotPropertyData (GM 1511).
	 * Client: GameMessage::NewsSendHotPropertiesInfoToClient, entries read by NewsHotPropertyInfo::Deserialize
	 * (in 1.10.64) and shown by LWOCharacterComponent::HotPropertyData. See HotPropertySlots.h.
	 */
	struct NewsSendHotPropertiesInfoToClient : public NetGameMsg {
		NewsSendHotPropertiesInfoToClient() : NetGameMsg(MessageType::Game::SEND_HOT_PROPERTY_DATA) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		struct HotPropertyInfo {
			LWOOBJID propertyId{};
			LWOOBJID ownerId{};
			std::u16string ownerName;
			uint64_t reputation{};
			int32_t templateId{};        // PropertyTemplate id: picks the news screen slot
			std::u16string name;
			std::u16string description;
			float performanceCost{};
			uint64_t lastPublished{};    // unix time
			uint32_t cloneId{};
		};

		std::vector<HotPropertyInfo> properties;
	};

	struct PlayBehaviorSound : public NetGameMsg {
		PlayBehaviorSound() : NetGameMsg(MessageType::Game::PLAY_BEHAVIOR_SOUND) {}

		void Serialize(RakNet::BitStream& stream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		int32_t soundID{ -1 };
	};
};

#endif // PROPERTYMESSAGES_H
