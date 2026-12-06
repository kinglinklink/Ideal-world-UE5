#include "IWSurface.h"

#include "IdealWorld.h"

#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	UMaterialInterface* Load(const TCHAR* Path)
	{
		return LoadObject<UMaterialInterface>(nullptr, Path);
	}

	UMaterialInterface* Opaque()
	{
		static TWeakObjectPtr<UMaterialInterface> Cached;
		if (!Cached.IsValid())
		{
			Cached = Load(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			if (!Cached.IsValid())
			{
				UE_LOG(LogIdealWorld, Warning, TEXT("Engine BasicShapeMaterial is missing. Surfaces stay the default grey."));
			}
		}
		return Cached.Get();
	}

	UMaterialInterface* Translucent()
	{
		static TWeakObjectPtr<UMaterialInterface> Cached;
		if (Cached.IsValid()) { return Cached.Get(); }
		const TCHAR* Paths[] = {
			TEXT("/Engine/EngineMaterials/Widget3DPassThrough_Translucent.Widget3DPassThrough_Translucent"),
			TEXT("/Engine/EngineDebugMaterials/M_SimpleUnlitTranslucent.M_SimpleUnlitTranslucent"),
		};
		for (const TCHAR* Path : Paths)
		{
			if (UMaterialInterface* Found = Load(Path))
			{
				UE_LOG(LogIdealWorld, Display, TEXT("Water material: %s"), Path);
				Cached = Found;
				return Found;
			}
		}
		UE_LOG(LogIdealWorld, Display, TEXT("No engine translucent material. Water uses the opaque lit material."));
		Cached = Opaque();
		return Cached.Get();
	}
}

UMaterialInterface* IWSurface::Lit()
{
	return Opaque();
}

UMaterialInterface* IWSurface::Terrain()
{
	return Opaque();
}

UMaterialInterface* IWSurface::Water()
{
	return Translucent();
}

UMaterialInstanceDynamic* IWSurface::Make(UObject* Outer, const FLinearColor& Color, float Roughness, float Metallic, bool bClear)
{
	UMaterialInterface* Base = bClear ? Water() : Lit();
	if (!Base || !Outer) { return nullptr; }
	UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(Base, Outer);
	if (!Instance) { return nullptr; }
	Instance->SetVectorParameterValue(TEXT("Color"), Color);
	Instance->SetScalarParameterValue(TEXT("Roughness"), Roughness);
	Instance->SetScalarParameterValue(TEXT("Metallic"), Metallic);
	Instance->SetScalarParameterValue(TEXT("Opacity"), bClear ? 0.45f : 1.0f);
	Instance->SetScalarParameterValue(TEXT("Specular"), bClear ? 0.8f : 0.5f);
	return Instance;
}
