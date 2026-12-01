#pragma once
#include "dpShapeBase.h"

// An upright cylinder, as the client's proximity cylinders (LWOProximityMonitorComponent's SetProximityRadius with
// the cylinder shape): its axis goes from heightOffset above the entity's position to heightOffset + height above it
// (height can be negative), and it reaches radius around that axis
class dpShapeCylinder : public dpShapeBase {
public:
	dpShapeCylinder(dpEntity* parentEntity, float radius, float height, float heightOffset);

	bool IsColliding(dpShapeBase* other) override;

	float GetRadius() const { return m_Radius; }
	float GetHeight() const { return m_Height; }
	float GetHeightOffset() const { return m_HeightOffset; }
	// The lowest and highest heights of the axis, relative to the entity's position
	float GetBottom() const;
	float GetTop() const;

private:
	float m_Radius;
	float m_Height;
	float m_HeightOffset;
};
