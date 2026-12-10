#include "FlagComponent.h"

#include "Amf3.h"
#include "CDPlayerFlagsTable.h"
#include "Entity.h"
#include "GameMessages.h"
#include "GeneralUtils.h"
#include "Logger.h"
#include "MissionComponent.h"
#include "MissionMessages.h"
#include "eMissionState.h"
#include "eMissionTaskType.h"
#include "ePlayerFlag.h"
#include "tinyxml2.h"

#include <sstream>

FlagComponent::FlagComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&FlagComponent::MsgGetFlag);
	RegisterMsg(&FlagComponent::MsgSetFlag);
	RegisterMsg(&FlagComponent::OnGetObjectReportInfo);
}

void FlagComponent::LoadFromSaveData(const tinyxml2::XMLDocument& doc) {
	const auto* const obj = doc.FirstChildElement("obj");
	const auto* const flags = obj ? obj->FirstChildElement("flag") : nullptr;
	if (!flags) return;

	for (const auto* entry = flags->FirstChildElement(); entry; entry = entry->NextSiblingElement()) {
		const auto* const value = entry->Attribute("v");
		const auto* const id = entry->Attribute("id");
		const auto* const si = entry->Attribute("si");
		if (value && id) {
			const auto index = GeneralUtils::TryParse<uint32_t>(id);
			const auto bits = GeneralUtils::TryParse<uint64_t>(value);

			if (index && bits) {
				m_PlayerFlags.insert(std::make_pair(index.value(), bits.value()));
			} else {
				// Not a number: keep the entry as it was read so the next save writes it back unchanged
				if (m_RawFlagEntries.empty()) LOG("Player %llu has a flag entry that is not a number (id '%s' v '%s'), keeping it as is", m_Parent->GetObjectID(), id, value);
				m_RawFlagEntries.emplace_back(id, value);
			}
		} else if (const auto sessionFlag = si ? GeneralUtils::TryParse<uint32_t>(si) : std::nullopt) {
			m_SessionFlags.insert(sessionFlag.value());
		} else {
			// Neither a flag bucket nor a session flag (the client reads only those two): kept whole as read and
			// written back unchanged
			if (!m_KeptEntries.FirstChild()) LOG("Player %llu has a flag entry that is neither a flag bucket nor a session flag, keeping it as is", m_Parent->GetObjectID());
			m_KeptEntries.InsertEndChild(entry->DeepClone(&m_KeptEntries));
		}
	}
}

void FlagComponent::WriteSaveData(tinyxml2::XMLDocument& doc) {
	auto* const obj = doc.FirstChildElement("obj");
	if (!obj) return;

	auto* flags = obj->FirstChildElement("flag");
	if (!flags) {
		flags = doc.NewElement("flag");
		obj->LinkEndChild(flags);
	}

	// Written whole each time, so nothing is in it twice
	flags->DeleteChildren();
	for (const auto& [index, bits] : m_PlayerFlags) {
		auto* const f = flags->InsertNewChildElement("f");
		f->SetAttribute("id", index);
		f->SetAttribute("v", bits);
	}

	for (const auto sessionFlag : m_SessionFlags) {
		auto* const s = flags->InsertNewChildElement("s");
		s->SetAttribute("si", sessionFlag);
	}

	for (const auto& [rawId, rawValue] : m_RawFlagEntries) {
		auto* const f = flags->InsertNewChildElement("f");
		f->SetAttribute("id", rawId.c_str());
		f->SetAttribute("v", rawValue.c_str());
	}

	for (const auto* kept = m_KeptEntries.FirstChildElement(); kept; kept = kept->NextSiblingElement()) {
		flags->InsertEndChild(kept->DeepClone(&doc));
	}
}

void FlagComponent::SetFlag(const uint32_t flagId, const bool value) {
	// Already so: nothing to do
	if (GetFlag(flagId) == value) return;

	if (value) {
		auto* const missionComponent = m_Parent->GetComponent<MissionComponent>();
		if (missionComponent) missionComponent->Progress(eMissionTaskType::PLAYER_FLAG, flagId);
	}

	const auto flagEntry = CDPlayerFlagsTable::GetEntry(flagId);

	if (flagEntry && flagEntry->sessionOnly) {
		if (value) m_SessionFlags.insert(flagId);
		else m_SessionFlags.erase(flagId);
	} else {
		const auto flagIndex = flagId / 64;
		const auto shiftedValue = 1ULL << flagId % 64;

		const auto it = m_PlayerFlags.find(flagIndex);
		if (it != m_PlayerFlags.end()) {
			if (value) it->second |= shiftedValue;
			else it->second &= ~shiftedValue;
		} else if (value) {
			m_PlayerFlags.insert(std::make_pair(flagIndex, shiftedValue));
		}
	}

	// The client keeps its own copy of the flags
	GameMessages::NotifyClientFlagChange flagChange;
	flagChange.target = m_Parent->GetObjectID();
	flagChange.iFlagID = flagId;
	flagChange.bFlag = value;
	flagChange.SendToClient(m_Parent->GetSystemAddress());
}

bool FlagComponent::GetFlag(const uint32_t flagId) const {
	const auto flagEntry = CDPlayerFlagsTable::GetEntry(flagId);
	if (flagEntry && flagEntry->sessionOnly) return m_SessionFlags.contains(flagId);

	const auto it = m_PlayerFlags.find(flagId / 64);
	return it != m_PlayerFlags.end() && (it->second & (1ULL << flagId % 64)) != 0;
}

void FlagComponent::SetRetroactiveFlags() {
	// A player who joined a faction before the joined-a-faction flag existed
	if (GetFlag(ePlayerFlag::VENTURE_FACTION) || GetFlag(ePlayerFlag::ASSEMBLY_FACTION) || GetFlag(ePlayerFlag::PARADOX_FACTION) || GetFlag(ePlayerFlag::SENTINEL_FACTION)) {
		SetFlag(ePlayerFlag::JOINED_A_FACTION, true);
	}
}

void FlagComponent::OnPlayerLoaded() {
	// The monument race finish line: built for everyone who finished its mission
	auto* const missionComponent = m_Parent->GetComponent<MissionComponent>();
	if (missionComponent && missionComponent->GetMissionState(319) >= eMissionState::READY_TO_COMPLETE) {
		SetFlag(ePlayerFlag::AG_FINISH_LINE_BUILT, true);
	}
}

bool FlagComponent::ClearSessionFlags(tinyxml2::XMLDocument& doc, const std::string& characterName, const uint64_t characterId) {
	auto* const obj = doc.FirstChildElement("obj");
	auto* const flags = obj ? obj->FirstChildElement("flag") : nullptr;
	if (!flags) return false;

	bool removed = false;
	auto* entry = flags->FirstChildElement();
	while (entry) {
		auto* const next = entry->NextSiblingElement();
		if (entry->Attribute("si")) {
			LOG("Removed session flag (%s) from character %llu:%s, saving character to database", entry->Attribute("si"), characterId, characterName.c_str());
			flags->DeleteChild(entry);
			removed = true;
		}
		entry = next;
	}
	return removed;
}

bool FlagComponent::MsgGetFlag(GameMessages::GetFlag& msg) {
	msg.flag = GetFlag(msg.flagID);
	return true;
}

bool FlagComponent::MsgSetFlag(GameMessages::NetGameMsgEvent<GameMessages::SetFlag>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	const auto flagID = event.msg.iFlagID;
	const auto set = event.msg.bFlag;

	// PlayerFlags.OnlySetByServer: the client's flag component refuses to set these itself, and no live client SetFlag
	// named one (205 looked at). The saved flags are left as they are.
	if (event.IsFromClient()) {
		const auto flagEntry = CDPlayerFlagsTable::GetEntry(flagID);
		if (flagEntry && flagEntry->onlySetByServer) {
			LOG_DEBUG("Ignored SetFlag %i = %d from %llu: the flag can only be set by the server", flagID, set, m_Parent->GetObjectID());
			return true;
		}
	}

	SetFlag(flagID, set);

	// This is always set the first time a player loads into a world from character select
	// and is used to know when to refresh the players inventory items so they show up.
	if (flagID == ePlayerFlag::IS_NEWS_SCREEN_VISIBLE && set) {
		m_Parent->SetVar<bool>(u"dlu_first_time_load", true);
	}
	return true;
}

bool FlagComponent::OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo) {
	auto& flagCmptType = reportInfo.info->PushDebug("Player Flag");
	auto& allFlags = flagCmptType.PushDebug("All flags");

	for (const auto& [id, bits] : m_PlayerFlags) {
		const auto base = id * 64;
		auto remaining = bits;
		for (int i = 0; i < 64; i++) {
			if (static_cast<bool>(remaining & 1)) {
				std::stringstream stream;
				stream << "Flag: " << base + i;
				allFlags.PushDebug(stream.str());
			}
			remaining >>= 1;
		}
	}

	auto& sessionFlags = flagCmptType.PushDebug("Session Only Flags");
	for (const auto flagId : m_SessionFlags) {
		std::stringstream stream;
		stream << "Flag: " << flagId;
		sessionFlags.PushDebug(stream.str());
	}

	return true;
}
