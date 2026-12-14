#include "dpShapeBase.h"
#include "dpShapeBox.h"
#include "dpShapeSphere.h"
#include "dpCollisionChecks.h"
#include "dpEntity.h"

#include "NiPoint3.h"
#include "NiQuaternion.h"

#include <algorithm>
#include <cmath>
#include <iostream>

dpShapeBox::dpShapeBox(dpEntity* parentEntity, float width, float height, float depth) :
	dpShapeBase(parentEntity),
	m_Width(width / 2),
	m_Height(height / 2),
	m_Depth(depth / 2),
	m_Scale(1.0f) {
	m_ShapeType = dpShapeType::Box;

	InitVertices();
}

dpShapeBox::~dpShapeBox() {
}

bool dpShapeBox::IsColliding(dpShapeBase* other) {
	if (!other) return false;

	switch (other->GetShapeType()) {
	case dpShapeType::Sphere:
		return dpCollisionChecks::CheckSphereBox(m_ParentEntity, other->GetParentEntity());

	case dpShapeType::Box:
		return dpCollisionChecks::CheckBoxes(m_ParentEntity, other->GetParentEntity());

	default:
		LOG("No collision detection for: %i-to-%i collision!", static_cast<int32_t>(m_ShapeType), static_cast<int32_t>(other->GetShapeType()));
	}

	return false;
}

const float dpShapeBox::GetMaxWidth() {
	return m_ParentEntity->GetPosition().x + m_Width;
}

const float dpShapeBox::GetTop() {
	return m_ParentEntity->GetPosition().y + (m_Height * 2);
}

const float dpShapeBox::GetMaxDepth() {
	return m_ParentEntity->GetPosition().z + m_Depth;
}

const float dpShapeBox::GetMinWidth() {
	return m_ParentEntity->GetPosition().x - m_Width;
}

const float dpShapeBox::GetBottom() {
	return m_ParentEntity->GetPosition().y; //- m_Height;
}

const float dpShapeBox::GetMinDepth() {
	return m_ParentEntity->GetPosition().z - m_Depth;
}

void dpShapeBox::SetScale(float scale) {
	if (isScaled) return;
	isScaled = true;

	m_Width *= scale;
	m_Height *= scale;
	m_Depth *= scale;

	InitVertices();
}

void dpShapeBox::SetRotation(const NiQuaternion& rotation) {
	m_Orientation = rotation;
	InitVertices();
}

bool dpShapeBox::IsVertInBox(const NiPoint3& vert) {
	return SquaredDistanceTo(vert) <= 0.0f;
}

float dpShapeBox::SquaredDistanceTo(const NiPoint3& point) const {
	// Into the box's frame: its origin is the middle of its bottom face
	const auto local = (point - m_Origin).RotateByQuaternion(glm::conjugate(m_Orientation));

	const float dX = local.x - std::clamp(local.x, -m_Width, m_Width);
	const float dY = local.y - std::clamp(local.y, 0.0f, m_Height * 2.0f);
	const float dZ = local.z - std::clamp(local.z, -m_Depth, m_Depth);
	return dX * dX + dY * dY + dZ * dZ;
}

std::optional<float> dpShapeBox::SegmentEntry(const NiPoint3& a, const NiPoint3& b) const {
	// Into the box's frame (origin the middle of its bottom face), then clip the segment against each pair of faces
	const auto inverse = glm::conjugate(m_Orientation);
	const auto localA = (a - m_Origin).RotateByQuaternion(inverse);
	const auto localB = (b - m_Origin).RotateByQuaternion(inverse);

	const float start[3]{ localA.x, localA.y, localA.z };
	const float delta[3]{ localB.x - localA.x, localB.y - localA.y, localB.z - localA.z };
	const float min[3]{ -m_Width, 0.0f, -m_Depth };
	const float max[3]{ m_Width, m_Height * 2.0f, m_Depth };

	bool startsInside = true;
	float enter = 0.0f;
	float exit = 1.0f;
	for (int axis = 0; axis < 3; axis++) {
		if (start[axis] < min[axis] || start[axis] > max[axis]) startsInside = false;
		if (std::abs(delta[axis]) < 1e-6f) {
			if (start[axis] < min[axis] || start[axis] > max[axis]) return std::nullopt;
			continue;
		}
		float tNear = (min[axis] - start[axis]) / delta[axis];
		float tFar = (max[axis] - start[axis]) / delta[axis];
		if (tNear > tFar) std::swap(tNear, tFar);
		enter = std::max(enter, tNear);
		exit = std::min(exit, tFar);
		if (enter > exit) return std::nullopt;
	}
	if (startsInside) return std::nullopt;
	return enter;
}

void dpShapeBox::InitVertices() {
	// The corners around the middle of the bottom face, turned by the orientation, at the origin
	const auto corner = [this](const float x, const float y, const float z) {
		return NiPoint3(x, y, z).RotateByQuaternion(m_Orientation) + m_Origin;
	};
	const float top = m_Height * 2.0f;
	m_TopMinLeft = corner(-m_Width, top, -m_Depth);
	m_TopMaxLeft = corner(-m_Width, top, m_Depth);
	m_TopMinRight = corner(m_Width, top, -m_Depth);
	m_TopMaxRight = corner(m_Width, top, m_Depth);

	m_BottomMinLeft = corner(-m_Width, 0.0f, -m_Depth);
	m_BottomMaxLeft = corner(-m_Width, 0.0f, m_Depth);
	m_BottomMinRight = corner(m_Width, 0.0f, -m_Depth);
	m_BottomMaxRight = corner(m_Width, 0.0f, m_Depth);

	InsertVertices();

	m_MinX = m_MinY = m_MinZ = 9999.0f;
	m_MaxX = m_MaxY = m_MaxZ = -9999.0f;
	for (const auto& vert : m_Vertices) {
		m_MinX = std::min(m_MinX, vert.x);
		m_MinY = std::min(m_MinY, vert.y);
		m_MinZ = std::min(m_MinZ, vert.z);
		m_MaxX = std::max(m_MaxX, vert.x);
		m_MaxY = std::max(m_MaxY, vert.y);
		m_MaxZ = std::max(m_MaxZ, vert.z);
	}
}

void dpShapeBox::SetPosition(const NiPoint3& position) {
	m_Origin = position;
	InitVertices();
}

void dpShapeBox::InsertVertices() {
	//Insert into our vector:
	m_Vertices.clear();
	m_Vertices.push_back(m_TopMinLeft);
	m_Vertices.push_back(m_TopMaxLeft);
	m_Vertices.push_back(m_TopMinRight);
	m_Vertices.push_back(m_TopMaxRight);

	m_Vertices.push_back(m_BottomMinLeft);
	m_Vertices.push_back(m_BottomMaxLeft);
	m_Vertices.push_back(m_BottomMinRight);
	m_Vertices.push_back(m_BottomMaxRight);
}
