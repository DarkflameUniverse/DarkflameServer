#include "dpShapeCylinder.h"
#include "dpCollisionChecks.h"

#include <algorithm>

dpShapeCylinder::dpShapeCylinder(dpEntity* parentEntity, const float radius, const float height, const float heightOffset) :
	dpShapeBase(parentEntity),
	m_Radius(radius),
	m_Height(height),
	m_HeightOffset(heightOffset) {
	m_ShapeType = dpShapeType::Cylinder;
}

float dpShapeCylinder::GetBottom() const {
	return std::min(m_HeightOffset, m_HeightOffset + m_Height);
}

float dpShapeCylinder::GetTop() const {
	return std::max(m_HeightOffset, m_HeightOffset + m_Height);
}

bool dpShapeCylinder::IsColliding(dpShapeBase* other) {
	if (!other || other->GetShapeType() != dpShapeType::Sphere) return false;
	return dpCollisionChecks::CheckSphereCylinder(other->GetParentEntity(), m_ParentEntity);
}
