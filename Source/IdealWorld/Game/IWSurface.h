// Surfaces for parts, the pad, the island and the water. Parents are engine
// materials loaded at runtime. UE 5.8 does not expose MaterialEditorOnlyData.h
// to this module, so the material graph is not built in C++.

#pragma once

#include "CoreMinimal.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UObject;

namespace IWSurface
{
	/** Opaque lit parent. The Color parameter tints it. */
	UMaterialInterface* Lit();

	/** Same parent as Lit. Island sections each get their own colour. */
	UMaterialInterface* Terrain();

	/** Translucent when the engine has one, otherwise the opaque parent. */
	UMaterialInterface* Water();

	/**
	 * A dynamic instance. Clear parts ask for the water parent.
	 * Roughness, metallic, opacity and specular apply only when the parent
	 * actually has those parameters.
	 */
	UMaterialInstanceDynamic* Make(UObject* Outer, const FLinearColor& Color, float Roughness, float Metallic, bool bClear);
}
