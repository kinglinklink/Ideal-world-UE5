// Turns a core part into a procedural mesh. No assets: triangles come from
// the core's unit shapes, and the colour is a dynamic instance of an engine
// material.

#pragma once

#include "CoreMinimal.h"
#include "IWBuildModel.h"

class UPhysicalMaterial;
class UProceduralMeshComponent;

namespace IWPartMesh
{
	/**
	 * Appends one part, or one machine piece, to a mesh.
	 * Half is empty for a whole part. When bBoxCollision is set, the convex
	 * is the oriented box of CollisionSize around PieceMiddle (a machine
	 * piece). Otherwise the part's real convex pieces are used.
	 * SpaceOrigin is subtracted in grid metres (a spawned body's centre of mass,
	 * or zero for a part on the pad).
	 */
	void Append(UProceduralMeshComponent* Mesh, int32& Section, TArray<TArray<FVector>>& Convexes,
		const IW::PartRecord& Record, const std::string& Half, const IW::Vec3& SpaceOrigin,
		bool bBoxCollision, const IW::Vec3& PieceMiddle, const IW::Vec3& CollisionSize,
		const IW::Color* ColorOverride);

	/** Pushes the convex list into the mesh and rebuilds its physics state. */
	void CommitCollision(UProceduralMeshComponent* Mesh, const TArray<TArray<FVector>>& Convexes);

	/** A build-mode part: static, solid, walkable, not simulating. */
	void MakeSolid(UProceduralMeshComponent* Mesh, const IW::PartRecord& Record);

	/** The placement ghost. No collision, no shadow. */
	void MakeGhost(UProceduralMeshComponent* Mesh, const IW::PartRecord& Record, const IW::Color& Tint);

	/**
	 * Friction the physics scene should use so that Multiply combine yields the
	 * geometric mean. World surfaces use coefficient 1, so a body passes sqrt(mu).
	 */
	UPhysicalMaterial* MakeFrictionMaterial(UObject* Outer, double Coefficient);
}
