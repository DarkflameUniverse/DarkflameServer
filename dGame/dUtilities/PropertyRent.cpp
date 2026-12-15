#include "PropertyRent.h"

#include <ctime>
#include <vector>

#include "CDClientDatabase.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "ChatPackets.h"
#include "Database.h"
#include "DashboardNotify.h"
#include "dConfig.h"
#include "eLootSourceType.h"
#include "ePropertyPrivacyOption.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "GeneralUtils.h"
#include "Logger.h"
#include "Mail.h"
#include "BrickByBrick.h"
#include "EffectsMessages.h"
#include "ObjectIDManager.h"
#include "IPropertyContents.h"
#include <map>

namespace {
	struct Templates {
		std::vector<HotPropertySlots::TemplateRow> rows;
		std::vector<HotPropertySlots::EntranceRow> entrances;
	};

	std::optional<Templates>& CachedTemplates() {
		static std::optional<Templates> templates;
		return templates;
	}

	const Templates& GetTemplates() {
		auto& cached = CachedTemplates();
		if (!cached) cached = [] {
			Templates t;
			auto rows = CDClientDatabase::ExecuteQuery("SELECT id, mapID, spawnName, minimumPrice, rentDuration, durationType, reputationPerMinute FROM PropertyTemplate;");
			for (; !rows.eof(); rows.nextRow()) {
				t.rows.push_back({ static_cast<uint32_t>(rows.getIntField("id")), static_cast<uint32_t>(rows.getIntField("mapID")), rows.getStringField("spawnName", ""),
					rows.getIntField("minimumPrice", 0), rows.getIntField("rentDuration", 0), rows.getIntField("durationType", 0), rows.getIntField("reputationPerMinute", 0) });
			}
			auto entrances = CDClientDatabase::ExecuteQuery("SELECT mapID, propertyName FROM PropertyEntranceComponent;");
			for (; !entrances.eof(); entrances.nextRow()) {
				t.entrances.push_back({ static_cast<uint32_t>(entrances.getIntField("mapID")), entrances.getStringField("propertyName", "") });
			}
			return t;
		}();
		return *cached;
	}

	int64_t Now() { return static_cast<int64_t>(std::time(nullptr)); }

	std::string Coins(int64_t coins) { return std::to_string(coins) + " coins"; }

	// Whole days, rounded, as the plaque shows the time left
	std::string Days(int64_t seconds) { return std::to_string((seconds + PropertyRentRules::DAY / 2) / PropertyRentRules::DAY) + " days"; }

	// The sender of the property mails
	const std::string PropertyManager = "%[MAIL_INTERNAL_PROPERTY_MANAGER]";

	// Takes a paid period's rent from the player and moves the property's next rent on, with the mail that says so
	void Pay(Entity* player, const Character& character, CharacterComponent& characterComponent, const LWOOBJID propertyId, const std::string& propertyName,
		const PropertyRentRules::Decision& decision) {
		const auto name = propertyName.empty() ? "your property" : propertyName;
		characterComponent.SetCoins(characterComponent.GetCoins() - decision.charge, eLootSourceType::PROPERTY);
		Database::Get()->SetPropertyRent(propertyId, decision.charge, decision.newDue);
		DashboardNotify::Changed("properties", propertyId);
		LOG("Charged %lld coins rent for property %llu of %llu:%s", decision.charge, propertyId, character.GetID(), character.GetName().c_str());
		Mail::SendMail(player, "Rent paid", "You paid " + Coins(decision.charge) + " rent for " + name + ". The next rent is due in " +
			Days(decision.newDue - Now()) + "; pay it with Pay Rent at the property's console.", LOT_NULL, 0);
	}

	// The warning step each property was last warned at, with the due date it was for (a new due date starts again)
	std::map<LWOOBJID, std::pair<int64_t, size_t>>& Warned() {
		static std::map<LWOOBJID, std::pair<int64_t, size_t>> warned;
		return warned;
	}

	std::map<uint32_t, std::string>& TemplateNames() {
		static std::map<uint32_t, std::string> names;
		return names;
	}

	// The owner's check, a few seconds after their character loads and then every minute
	void CheckLater(const LWOOBJID playerId, const float seconds) {
		auto* const player = Game::entityManager->GetEntity(playerId);
		if (!player) return;
		player->AddCallbackTimer(seconds, [playerId]() {
			auto* const owner = Game::entityManager->GetEntity(playerId);
			if (!owner) return;
			PropertyRent::CheckOwner(*owner);
			CheckLater(playerId, 60.0f);
		});
	}
}

namespace PropertyRent {
	void ClearTemplates() {
		CachedTemplates().reset();
		TemplateNames().clear();
		Warned().clear();
	}

	bool ReturnsModels() {
		return !Game::config || Game::config->GetValue("property_rent_return_models") != "0";
	}

	const std::string& TemplateName(const uint32_t mapId) {
		auto& names = TemplateNames();
		const auto cached = names.find(mapId);
		if (cached != names.end()) return cached->second;
		std::string name;
		auto rows = CDClientDatabase::ExecuteQuery("SELECT DisplayDescription FROM ZoneTable WHERE zoneID = " + std::to_string(mapId) + ";");
		if (!rows.eof() && !rows.fieldIsNull(0)) name = rows.getStringField(0);
		return names.emplace(mapId, name).first->second;
	}

	void SendTooltip(const Entity& player, const std::string& key, const LwoNameValue& params) {
		GameMessages::DisplayTooltip tooltip;
		tooltip.target = player.GetObjectID();
		tooltip.isPropertyTooltip = true;
		tooltip.show = true;
		tooltip.translate = true;
		tooltip.time = 5000;
		tooltip.text = GeneralUtils::ASCIIToUTF16(key);
		tooltip.localizeParams = params;
		tooltip.Send(player.GetSystemAddress());
	}

	void CheckOwner(Entity& player) {
		auto* const character = player.GetCharacter();
		auto* const characterComponent = player.GetComponent<CharacterComponent>();
		if (!character || !characterComponent || !Enabled()) return;

		for (const auto& property : Database::Get()->GetPropertiesOfOwner(character->GetID())) {
			const auto rate = RateFor(property.zoneId);
			if (!rate || rate->price <= 0) continue;
			const auto now = Now();
			auto due = property.rentDue;
			if (due <= 0) {
				// Rented while rent was off: the lease starts now, due when the warnings start
				due = now + PropertyRentRules::WARNING_STEPS[0].before;
				Database::Get()->SetPropertyRent(property.id, 0, due);
				DashboardNotify::Changed("properties", property.id);
			}
			const auto& templateName = TemplateName(property.zoneId);

			if (const auto step = PropertyRentRules::WarningStepAt(rate, due, now)) {
				auto& warned = Warned();
				const auto last = warned.find(property.id);
				if (last != warned.end() && last->second.first == due && last->second.second >= *step) continue;
				warned[property.id] = { due, *step };
				// There is no auto-renew in the 1.10.64 client, so the lease always expires: "will expire in"
				LwoNameValue params;
				params.Insert<std::u16string>(u"PropertyName", GeneralUtils::UTF8ToUTF16(property.name));
				params.Insert<std::u16string>(u"TemplateName", GeneralUtils::UTF8ToUTF16(templateName));
				params.Insert<std::u16string>(u"TimeAmount", GeneralUtils::UTF8ToUTF16(std::string(PropertyRentRules::WARNING_STEPS[*step].time)));
				SendTooltip(player, "UGG_PM_EXPIRE_WARNING", params);
				continue;
			}

			// Expired, once for each due date
			if (!PropertyRentRules::IsExpired(rate, due, now) || property.rentExpiredAt == due) continue;
			Database::Get()->SetPropertyRentExpired(property.id, due);
			if (property.privacyOption != static_cast<int32_t>(PropertyPrivacyOption::Private)) {
				Database::Get()->SetPropertyPrivacy(property.id, static_cast<int32_t>(PropertyPrivacyOption::Private));
			}
			DashboardNotify::Changed("properties", property.id);
			LOG("The lease of property %llu of %llu:%s expired (due %lld)", property.id, character->GetID(), character->GetName().c_str(), due);

			Mail::SendMail(LWOOBJID_EMPTY, PropertyManager, &player, "%[UGG_PM_MAIL_PROPERTY_EXPIRED_SUBJECT]",
				"Your Property " + property.name + " in " + templateName + " has expired. Other players cannot visit your Property. "
				"Please go to this Property, interact with your Property Console and click \"Pay Rent\".", LOT_NULL, 0);
			LwoNameValue params;
			params.Insert<std::u16string>(u"propertyName", GeneralUtils::UTF8ToUTF16(property.name));
			params.Insert<std::u16string>(u"templateName", GeneralUtils::UTF8ToUTF16(templateName));
			SendTooltip(player, "UGG_PM_PROPERTY_JUST_EXPIRED", params);
			if (characterComponent->GetCoins() < rate->price) SendTooltip(player, "UGG_PM_RENEW_NOT_ENOUGH_COINS", {});
		}
	}

	void MailModelBack(const IPropertyContents::Model& model, const LWOOBJID ownerId) {
		const auto receiver = model.placedBy != LWOOBJID_EMPTY ? model.placedBy : ownerId;
		const auto info = Database::Get()->GetCharacterInfo(receiver);
		if (!info) {
			LOG("Model %llu has no placer or owner to go back to", model.id);
			return;
		}
		MailInfo mail;
		mail.senderUsername = PropertyManager;
		mail.recipient = info->name;
		mail.receiverId = receiver;
		mail.subject = "%[UGG_PM_MAIL_PROPERTY_EXPIRED_SUBJECT]";
		mail.body = "%[MAIL_INTERNAL_PROPERTY_EXPIRED_RETURNING_MODEL]";
		mail.itemCount = 1;
		// As picking it up gives it: a brick built model as its model item, with its blueprint and behaviors
		mail.itemLOT = model.lot;
		if (model.lot == BrickByBrick::MODEL_OBJECT_LOT) {
			std::string behaviors;
			for (const auto behavior : model.behaviors) behaviors += (behaviors.empty() ? "" : ",") + std::to_string(std::max<LWOOBJID>(behavior, 0));
			mail.itemLOT = BrickByBrick::MODEL_ITEM_LOT;
			mail.itemSubkey = model.id;
			mail.itemConfig = BrickByBrick::ModelItemConfig(model.ugcId, model.id, behaviors).ToLines();
		}
		mail.itemID = ObjectIDManager::GetPersistentID();
		Database::Get()->InsertNewMail(mail);
		DashboardNotify::Changed("mail", receiver);
		Mail::NotifyNewMail(receiver);
		LOG("Mailed model %llu (LOT %i) back to %llu: the lease expired", model.id, mail.itemLOT, receiver);
	}

	bool Enabled() {
		return Game::config && Game::config->GetValue("property_rent_enabled") == "1";
	}

	const HotPropertySlots::TemplateRow* WorldTemplate(uint32_t mapId) {
		const auto& templates = GetTemplates();
		return HotPropertySlots::WorldTemplate(templates.rows, templates.entrances, mapId);
	}

	std::optional<PropertyRentRules::Rate> RateFor(uint32_t mapId) {
		const auto* row = WorldTemplate(mapId);
		const auto fromTemplate = row ? PropertyRentRules::TemplateRate(row->minimumPrice, row->rentDuration, row->durationType) : std::nullopt;
		for (const auto& rate : Database::Get()->GetPropertyRentRates()) {
			if (rate.mapId == mapId) return PropertyRentRules::Resolve(fromTemplate, rate.price, rate.periodDays);
		}
		return fromTemplate;
	}

	void OnOwnerLoaded(Entity* player) {
		if (!player || !Enabled()) return;
		const auto playerId = player->GetObjectID();
		CheckLater(playerId, 5.0f);
	}

	PropertyRentRules::Decision DecideClaim(const uint32_t mapId, const int64_t coins) {
		if (!Enabled()) return { PropertyRentRules::eOutcome::NOT_DUE, 0, 0, false };
		// Never charged yet: the first period is due now
		return PropertyRentRules::Decide(RateFor(mapId), 0, Now(), coins, 0);
	}

	void ApplyClaim(Entity& player, const LWOOBJID propertyId, const uint32_t mapId, const std::string& propertyName, const PropertyRentRules::Decision& decision) {
		if (decision.outcome != PropertyRentRules::eOutcome::PAID) return;
		const auto* const character = player.GetCharacter();
		auto* const characterComponent = player.GetComponent<CharacterComponent>();
		if (!character || !characterComponent) return;
		Pay(&player, *character, *characterComponent, propertyId, propertyName, decision);
	}

	PropertyRentRules::Renewal Renew(Entity& player, const LWOOBJID propertyId, const uint32_t mapId) {
		auto* const characterComponent = player.GetComponent<CharacterComponent>();
		const auto due = Database::Get()->GetPropertyRentDue(propertyId);
		if (!characterComponent) return { false, 0, due };
		// Rent off: every property is free
		const auto rate = Enabled() ? RateFor(mapId) : std::nullopt;
		const auto renewal = PropertyRentRules::Renew(rate, due, Now(), characterComponent->GetCoins());
		if (!renewal.paid || renewal.charge == 0) return renewal;
		characterComponent->SetCoins(characterComponent->GetCoins() - renewal.charge, eLootSourceType::PROPERTY);
		Database::Get()->SetPropertyRent(propertyId, renewal.charge, renewal.newDue);
		DashboardNotify::Changed("properties", propertyId);
		LOG("Renewed property %llu of %llu for %lld coins, due %lld", propertyId, player.GetObjectID(), renewal.charge, renewal.newDue);
		return renewal;
	}

	bool IsExpired(LWOOBJID propertyId, uint32_t mapId) {
		if (!Enabled() || propertyId == LWOOBJID_EMPTY) return false;
		return PropertyRentRules::IsExpired(RateFor(mapId), Database::Get()->GetPropertyRentDue(propertyId), Now());
	}
}
