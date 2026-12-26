#include "RenderComponent.h"

#include <algorithm>
#include <sstream>
#include <string>
#include <utility>
#include <iomanip>

#include "Entity.h"

#include "CDClientManager.h"
#include "GameMessages.h"
#include "Game.h"
#include "Logger.h"
#include "CDAnimationsTable.h"
#include "CDRenderComponentTable.h"

namespace {
	// The server has one render component for both kinds, but the client makes a skinned one if the asset, or the asset
	// it wraps the object in, is a kfm. This follows the client's ObjectLoader2::CreateRenderComponent, except for the
	// wrapper it gives property models that have a modelType of 0.
	bool IsSkinned(const Entity& entity, const CDRenderComponent& renderEntry) {
		// Like the client, only look at the last letter
		if (!entity.GetVar<bool>(u"renderUserGen")) {
			const auto nifName = entity.GetVarAsString(u"nif_name");
			if ((nifName.empty() ? renderEntry.renderAsset : nifName).ends_with('m')) return true;
		}

		return renderEntry.defaultWrapperAsset.ends_with('m') && !entity.GetVar<bool>(u"preventRenderWrapping");
	}
}

std::unordered_map<int32_t, float> RenderComponent::m_DurationCache{};

RenderComponent::RenderComponent(Entity* const parentEntity, const int32_t componentID) : Component{ parentEntity, componentID } {
	RegisterMsg(&RenderComponent::MsgGetObjectReportInfo);
	m_LastAnimationName = "";
	if (componentID == -1) return;

	const auto& renderEntry = CDClientManager::GetTable<CDRenderComponentTable>()->GetByID(componentID);
	m_IsSkinned = IsSkinned(*m_Parent, renderEntry);
	m_animationGroupIds = renderEntry.animationGroupIDs;
	if (m_animationGroupIds.empty()) return;

	auto* animationsTable = CDClientManager::GetTable<CDAnimationsTable>();
	for (const auto groupId : m_animationGroupIds) animationsTable->CacheAnimationGroup(groupId);
}

void RenderComponent::Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) {
	if (!bIsInitialUpdate) return;

	outBitStream.Write<uint32_t>(m_Effects.size());

	for (auto& eff : m_Effects) {
		outBitStream.Write<uint8_t>(eff.name.size());
		// if there is no name, then we don't write anything else
		if (eff.name.empty()) continue;

		for (const auto& value : eff.name) outBitStream.Write<uint8_t>(value);

		outBitStream.Write(eff.effectID);

		outBitStream.Write<uint8_t>(eff.type.size());
		for (const auto& value : eff.type) outBitStream.Write<uint16_t>(value);

		outBitStream.Write<float_t>(eff.priority);
		outBitStream.Write<int64_t>(eff.secondary);
	}
}

Effect& RenderComponent::AddEffect(const int32_t effectId, const std::string& name, const std::u16string& type, const float priority) {
	return m_Effects.emplace_back(effectId, name, type, priority);
}

void RenderComponent::RemoveEffect(const std::string& name) {
	if (m_Effects.empty()) return;

	const auto effectToRemove = std::ranges::find_if(m_Effects, [&name](auto&& effect) { return effect.name == name; });
	if (effectToRemove == m_Effects.end()) return; // Return early if effect is not present

	const auto lastEffect = m_Effects.rbegin();
	*effectToRemove = std::move(*lastEffect); // Move-overwrite
	m_Effects.pop_back();
}

void RenderComponent::Update(const float deltaTime) {	
	for (auto& effect : m_Effects) {
		if (effect.time == 0) continue; // Skip persistent effects

		const auto result = effect.time - deltaTime;
		if (result <= 0) continue;

		effect.time = result;
	}
}

void RenderComponent::PlayEffect(const int32_t effectId, const std::u16string& effectType, const std::string& name, const LWOOBJID secondary, const float priority, const float scale, const bool serialize) {
	RemoveEffect(name);

	GameMessages::SendPlayFXEffect(m_Parent, effectId, effectType, name, secondary, priority, scale, serialize);

	auto& effect = AddEffect(effectId, name, effectType, priority);

	const auto& pair = m_DurationCache.find(effectId);

	if (pair != m_DurationCache.end()) {
		effect.time = pair->second;

		return;
	}

	const std::string effectType_str = GeneralUtils::UTF16ToWTF8(effectType);

	auto query = CDClientDatabase::CreatePreppedStmt(
		"SELECT animation_length FROM Animations WHERE animation_type IN (SELECT animationName FROM BehaviorEffect WHERE effectID = ? AND effectType = ?);");
	query.bind(1, effectId);
	query.bind(2, effectType_str.c_str());

	auto result = query.execQuery();

	if (result.eof() || result.fieldIsNull("animation_length")) {
		result.finalize();

		m_DurationCache[effectId] = 0;

		effect.time = 0; // Persistent effect

		return;
	}

	effect.time = static_cast<float>(result.getFloatField("animation_length"));

	result.finalize();

	m_DurationCache[effectId] = effect.time;
}

void RenderComponent::StopEffect(const std::string& name, const bool killImmediate) {
	GameMessages::SendStopFXEffect(m_Parent, killImmediate, name);

	RemoveEffect(name);
}

float RenderComponent::PlayAnimation(Entity* self, const std::u16string& animation, float priority, float scale) {
	if (!self) return 0.0f;
	return RenderComponent::PlayAnimation(self, GeneralUtils::UTF16ToWTF8(animation), priority, scale);
}

float RenderComponent::PlayAnimation(Entity* self, const std::string& animation, float priority, float scale) {
	if (!self) return 0.0f;
	return RenderComponent::DoAnimation(self, animation, true, priority, scale);
}

float RenderComponent::GetAnimationTime(Entity* self, const std::u16string& animation) {
	if (!self) return 0.0f;
	return RenderComponent::GetAnimationTime(self, GeneralUtils::UTF16ToWTF8(animation));
}

float RenderComponent::GetAnimationTime(Entity* self, const std::string& animation) {
	if (!self) return 0.0f;
	return RenderComponent::DoAnimation(self, animation, false);
}


float RenderComponent::DoAnimation(Entity* self, const std::string& animation, bool sendAnimation, float priority, float scale) {
	float returnlength = 0.0f;
	if (!self) return returnlength;
	auto* renderComponent = self->GetComponent<RenderComponent>();
	if (!renderComponent) return returnlength;

	auto* animationsTable = CDClientManager::GetTable<CDAnimationsTable>();
	for (auto& groupId : renderComponent->m_animationGroupIds) {
		auto animationGroup = animationsTable->GetAnimation(animation, renderComponent->GetLastAnimationName(), groupId);
		if (animationGroup) {
			renderComponent->SetLastAnimationName(animationGroup->animation_name);
			returnlength = animationGroup->animation_length;
		}
	}
	if (sendAnimation) GameMessages::SendPlayAnimation(self, GeneralUtils::ASCIIToUTF16(animation), priority, scale);
	if (returnlength == 0.0f) LOG("WARNING: Unable to find animation %s for lot %i in any group.", animation.c_str(), self->GetLOT());
	return returnlength;
}

bool RenderComponent::MsgGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo) {
	// These names have to match the client's for the two reports to be merged
	auto& renderInfo = reportInfo.info->PushDebug(m_IsSkinned ? "(Render) Skinned" : "(Render) Non-skinned");
	renderInfo.PushDebug<AMFIntValue>("Component ID") = GeneralUtils::ToUnderlying(m_IsSkinned ? eReplicaComponentType::SKINNED_RENDER : ComponentType);
	renderInfo.PushDebug<AMFIntValue>("RenderComponent DB Table Template ID") = GetComponentID();

	const auto& renderAsset = CDClientManager::GetTable<CDRenderComponentTable>()->GetByID(GetComponentID()).renderAsset;
	if (!renderAsset.empty()) renderInfo.PushDebug<AMFStringValue>("Render asset name") = renderAsset;

	// The client's FX component is what reads the effects this component serializes, so they go in its section
	auto& fxInfo = reportInfo.info->PushDebug("FX");
	fxInfo.PushDebug<AMFIntValue>("Component ID") = GeneralUtils::ToUnderlying(eReplicaComponentType::FX);
	if (!m_Effects.empty()) {
		auto& effects = fxInfo.PushDebug("Active Effects");
		for (const auto& effect : m_Effects) {
			auto& effectInfo = effects.PushDebug(effect.name.empty() ? "Effect Info" : "Effect Info: " + effect.name);
			effectInfo.PushDebug<AMFStringValue>("Name") = effect.name;
			effectInfo.PushDebug<AMFIntValue>("ID") = effect.effectID;
			effectInfo.PushDebug<AMFStringValue>("Effect Type") = GeneralUtils::UTF16ToWTF8(effect.type);
			effectInfo.PushDebug<AMFDoubleValue>("Priority") = effect.priority;
		}
	}

	// The server also animates objects the client does not consider skinned if they have animation groups
	if (!m_animationGroupIds.empty() || !m_LastAnimationName.empty()) {
		auto& skinnedInfo = renderInfo.PushDebug("Skinned Info");
		if (!m_LastAnimationName.empty()) skinnedInfo.PushDebug<AMFStringValue>("Last animation name") = m_LastAnimationName;

		if (!m_animationGroupIds.empty()) {
			auto& animationGroups = skinnedInfo.PushDebug("Animation Group IDs");
			for (const auto groupID : m_animationGroupIds) {
				animationGroups.PushDebug("Group " + std::to_string(groupID));
			}
		}
	}

	return true;
}
