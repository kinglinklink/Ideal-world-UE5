// Lit surfaces for parts, the pad and the island. Built in the editor from
// parameters (colour, roughness, metallic) so the project does not have to
// ship an engine mannequin or a material asset.

#pragma once

#include "CoreMinimal.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UObject;

namespace IWSurface
{
	/** Opaque lit parent. Base colour is the Color parameter. */
	UMaterialInterface* Lit();

	/** Opaque lit parent. Base colour is the mesh vertex colour. */
	UMaterialInterface* Terrain();

	/** Translucent lit parent for water and clear parts. */
	UMaterialInterface* Water();

	/**
	 * A dynamic instance. Clear parts use the water parent.
	 * Opacity is ignored on the opaque parents.
	 */
	UMaterialInstanceDynamic* Make(UObject* Outer, const FLinearColor& Color, float Roughness, float Metallic, bool bClear);
}
