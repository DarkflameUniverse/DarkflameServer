#include "GpControl.h"
#include "GpButtons.h"

#include "Entity.h"
#include "EntityInfo.h"
#include "EntityManager.h"
#include "GeneralUtils.h"
#include "ObjectIDManager.h"
#include "eObjectBits.h"

void GpControl::OnStartup(Entity* self) {
	self->SetVar<std::vector<LWOOBJID>>(SECTIONS, {});
	self->SetVar<int32_t>(PLACE_INDEX, 1);
	self->SetVar<int32_t>(LOAD_INDEX, 1);
	self->SetVar<float>(OFFSET, 0.0f);
}

void GpControl::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&GpControl::OnUse>();
	registrar.Register<&GpControl::OnNotifyObject>();
}

void GpControl::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	// The client script casts the setup speed at the control a second later
	if (event.user) {
		GpSpeed::End(*event.user);
		GpSpeed::AllowCast(*event.user, *self, GpSpeed::SETUP_SKILL);
		GpUse::End(*event.user, *self);
	}
	self->SetVar<int32_t>(PLACE_INDEX, 1);
	self->SetVar<int32_t>(LOAD_INDEX, 1);
	DeleteSpawns(self);
	LoadNextSpawn(self);

	for (auto* const other : Game::entityManager->GetEntitiesInGroup("GP_Control")) {
		const auto lot = other->GetLOT();
		const auto cancel = std::ranges::find(m_Config.cancels, lot, &std::pair<LOT, std::string>::first);
		if (cancel != m_Config.cancels.end()) other->NotifyObject(self, cancel->second);
	}
}

void GpControl::LoadNextSpawn(Entity* self) const {
	const auto loadIndex = self->GetVar<int32_t>(LOAD_INDEX);
	if (loadIndex < 1 || loadIndex > static_cast<int32_t>(m_Config.spawns.size())) return;
	const auto offset = self->GetVar<float>(OFFSET);

	EntityInfo info;
	info.lot = m_Config.spawns[loadIndex - 1];
	info.pos = m_Config.start;
	if (m_Config.alongX) info.pos.x += offset;
	else info.pos.z += offset;
	info.rot = QuatUtils::IDENTITY;
	if (m_Config.climber) {
		// The climber's pieces: no owner, the side one a ladder, the others walls. Still spawned objects: without the
		// spawned bit in its ID (set for objects with a spawner) the client does not show the object.
		info.settings.Insert<std::u16string>(u"climbable", info.lot == CLIMB_SIDE ? u"ladder" : u"wall");
		info.id = ObjectIDManager::GenerateObjectID();
		GeneralUtils::SetBit(info.id, eObjectBits::SPAWNED);
	} else {
		info.spawnerID = self->GetObjectID();
	}
	auto* const piece = Game::entityManager->CreateEntity(info);
	if (piece) Game::entityManager->ConstructEntity(piece);

	self->SetVar<float>(OFFSET, offset + m_Config.step);
	self->SetVar<int32_t>(LOAD_INDEX, loadIndex + 1);
}

void GpControl::DeleteSpawns(Entity* self) const {
	for (const auto id : self->GetVar<std::vector<LWOOBJID>>(SECTIONS)) Game::entityManager->DestroyEntity(id);
	self->SetVar<std::vector<LWOOBJID>>(SECTIONS, {});
	self->SetVar<float>(OFFSET, 0.0f);
	self->SetVar<int32_t>(PLACE_INDEX, 1);
	self->SetVar<int32_t>(LOAD_INDEX, 1);
}

void GpControl::OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event) {
	const auto name = GeneralUtils::UTF16ToWTF8(event.msg.name);
	auto* const sender = event.sender;

	if (name == m_Config.loadedName) {
		if (!sender) return;
		auto sections = self->GetVar<std::vector<LWOOBJID>>(SECTIONS);
		sections.push_back(sender->GetObjectID());
		self->SetVar(SECTIONS, sections);
		LoadNextSpawn(self);
	} else if (name == "Selected" || name == "Trashed") {
		const auto& sections = self->GetVar<std::vector<LWOOBJID>>(SECTIONS);
		const auto placeIndex = self->GetVar<int32_t>(PLACE_INDEX);
		if (placeIndex < 1 || static_cast<int32_t>(sections.size()) < placeIndex || !sender) return;
		auto position = sender->GetPosition();
		if (name == "Trashed") position.x -= 200.0f;
		auto* const section = Game::entityManager->GetEntity(sections[placeIndex - 1]);
		if (section) {
			section->SetPosition(position);
			Game::entityManager->SerializeEntity(section);
		}
		self->SetVar<int32_t>(PLACE_INDEX, placeIndex + 1);
	} else if (name == m_Config.cancelName) {
		const auto past = static_cast<int32_t>(m_Config.spawns.size()) + 1;
		self->SetVar<int32_t>(PLACE_INDEX, past);
		self->SetVar<int32_t>(LOAD_INDEX, past);
	} else if (name == "reset") {
		DeleteSpawns(self);
	}
}

GpControlConsole::GpControlConsole() : GpControl({
	.spawns = { 5942, 5942, 5943, 5943, 5944, 5945, 5942, 5942 },
	.start = { -177.0f, 184.0f, -482.0f },
	.alongX = true,
	.step = 5.0f,
	.loadedName = "totalloaded",
	.cancelName = "allcancel",
	// As the original: it sends blockercancel to the console's own LOT and never cancels the blockers control
	.cancels = { { 5899, "padcancel" }, { 5900, "bouncecancel" }, { 5901, "climbercancel" }, { 5925, "misccancel" }, { 5926, "trapcancel" }, { 5855, "blockercancel" } },
}) {}

void GpControlConsole::OnStartup(Entity* self) {
	GpControl::OnStartup(self);
	self->AddToGroup("GP_Control");
	self->AddToGroup("GP_ALL");
}

namespace {
	const std::pair<LOT, std::string> PAD{ 5899, "padcancel" };
	const std::pair<LOT, std::string> BOUNCE{ 5900, "bouncecancel" };
	const std::pair<LOT, std::string> CLIMBER{ 5901, "climbercancel" };
	const std::pair<LOT, std::string> MISC{ 5925, "misccancel" };
	const std::pair<LOT, std::string> TRAP{ 5926, "trapcancel" };
	const std::pair<LOT, std::string> BLOCKER{ 5927, "blockercancel" };
	const std::pair<LOT, std::string> ALL{ 5855, "allcancel" };
}

GpControl::Config GpControls::Platforms() {
	return { .spawns = std::vector<LOT>(11, 5851), .start = { -125.31f, 185.51f, -470.0f }, .step = 5.0f,
		.loadedName = "padloaded", .cancelName = "padcancel", .cancels = { BOUNCE, CLIMBER, MISC, TRAP, BLOCKER, ALL } };
}

GpControl::Config GpControls::Blockers() {
	return { .spawns = { 5913, 5913, 5913, 5913, 5913, 5928, 5928, 5928, 5928, 5928 }, .start = { -118.31f, 185.83f, -470.0f }, .step = 5.0f,
		.loadedName = "blockerloaded", .cancelName = "blockercancel", .cancels = { PAD, BOUNCE, CLIMBER, MISC, TRAP, ALL } };
}

GpControl::Config GpControls::Bouncer() {
	return { .spawns = { 5852, 5852, 5861, 5861, 5875, 5875 }, .start = { -111.31f, 185.23f, -470.0f }, .step = 10.0f,
		.loadedName = "bounceloaded", .cancelName = "bouncecancel", .cancels = { PAD, CLIMBER, MISC, TRAP, BLOCKER, ALL } };
}

GpControl::Config GpControls::Traps() {
	return { .spawns = { 5917, 5917, 5918, 5918 }, .start = { -104.31f, 185.53f, -470.0f }, .step = 15.0f,
		.loadedName = "traploaded", .cancelName = "trapcancel", .cancels = { PAD, BOUNCE, CLIMBER, MISC, BLOCKER, ALL } };
}

GpControl::Config GpControls::Misc() {
	return { .spawns = { 5884, 5884, 5884, 5895, 5896 }, .start = { -97.31f, 185.38f, -470.0f }, .step = 15.0f,
		.loadedName = "miscloaded", .cancelName = "misccancel", .cancels = { PAD, BOUNCE, CLIMBER, TRAP, BLOCKER, ALL } };
}

GpControl::Config GpControls::Climber() {
	std::vector<LOT> spawns(6, GpControl::CLIMB_SIDE);
	spawns.insert(spawns.end(), 6, GpControl::CLIMB_WALL);
	spawns.insert(spawns.end(), 4, GpControl::CLIMB_TOP);
	return { .spawns = spawns, .start = { -90.31f, 185.94f, -470.0f }, .step = 5.0f,
		.loadedName = "climberloaded", .cancelName = "climbercancel", .cancels = { PAD, BOUNCE, MISC, TRAP, BLOCKER, ALL }, .climber = true };
}
