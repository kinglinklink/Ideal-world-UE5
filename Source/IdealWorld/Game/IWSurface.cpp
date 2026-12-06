#include "IWSurface.h"

#include "IdealWorld.h"

#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#if WITH_EDITOR
#include "Materials/Material.h"
#include "Materials/MaterialEditorOnlyData.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#endif

namespace
{
	UMaterialInterface* Fallback()
	{
		return LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}

#if WITH_EDITOR
	UMaterial* Compile(const TCHAR* Name, bool bTranslucent, bool bVertexColor)
	{
		UMaterial* Mat = NewObject<UMaterial>(GetTransientPackage(), Name, RF_Transient);
		if (!Mat) { return nullptr; }
		Mat->MaterialDomain = MD_Surface;
		Mat->BlendMode = bTranslucent ? BLEND_Translucent : BLEND_Opaque;
		Mat->SetShadingModel(MSM_DefaultLit);
		Mat->TwoSided = false;
		Mat->bUsedWithStaticLighting = false;
		Mat->bUsedWithSkeletalMesh = true;
		Mat->bUsedWithInstancedStaticMeshes = true;
		Mat->bAutomaticallySetUsageInEditor = true;
		if (bTranslucent)
		{
			Mat->TranslucencyLightingMode = TLM_Surface;
		}

		UMaterialEditorOnlyData* Data = Mat->GetEditorOnlyData();
		if (!Data) { return nullptr; }
		auto Add = [Mat, Data](UMaterialExpression* Expr) {
			Expr->Material = Mat;
			Data->ExpressionCollection.Expressions.Add(Expr);
		};

		UMaterialExpression* Albedo = nullptr;
		UMaterialExpressionVectorParameter* Color = NewObject<UMaterialExpressionVectorParameter>(Mat);
		Color->ParameterName = TEXT("Color");
		Color->DefaultValue = FLinearColor::White;
		Add(Color);
		if (bVertexColor)
		{
			UMaterialExpressionVertexColor* Vert = NewObject<UMaterialExpressionVertexColor>(Mat);
			Add(Vert);
			UMaterialExpressionMultiply* Tint = NewObject<UMaterialExpressionMultiply>(Mat);
			Tint->A.Expression = Vert;
			Tint->B.Expression = Color;
			Add(Tint);
			Albedo = Tint;
		}
		else
		{
			Albedo = Color;
		}

		UMaterialExpressionScalarParameter* Rough = NewObject<UMaterialExpressionScalarParameter>(Mat);
		Rough->ParameterName = TEXT("Roughness");
		Rough->DefaultValue = 0.7f;
		Add(Rough);

		UMaterialExpressionScalarParameter* Metal = NewObject<UMaterialExpressionScalarParameter>(Mat);
		Metal->ParameterName = TEXT("Metallic");
		Metal->DefaultValue = 0.0f;
		Add(Metal);

		UMaterialExpressionScalarParameter* Opacity = NewObject<UMaterialExpressionScalarParameter>(Mat);
		Opacity->ParameterName = TEXT("Opacity");
		Opacity->DefaultValue = bTranslucent ? 0.55f : 1.0f;
		Add(Opacity);

		UMaterialExpressionScalarParameter* Spec = NewObject<UMaterialExpressionScalarParameter>(Mat);
		Spec->ParameterName = TEXT("Specular");
		Spec->DefaultValue = bTranslucent ? 0.8f : 0.5f;
		Add(Spec);

		Data->BaseColor.Expression = Albedo;
		Data->Roughness.Expression = Rough;
		Data->Metallic.Expression = Metal;
		Data->Specular.Expression = Spec;
		if (bTranslucent)
		{
			Data->Opacity.Expression = Opacity;
		}

		Mat->PreEditChange(nullptr);
		Mat->PostEditChange();
		return Mat;
	}
#endif

	UMaterialInterface* Parent(const TCHAR* Name, bool bTranslucent, bool bVertexColor)
	{
		static TMap<FName, TWeakObjectPtr<UMaterialInterface>> Cached;
		const FName Key(Name);
		if (TWeakObjectPtr<UMaterialInterface>* Found = Cached.Find(Key))
		{
			if (Found->IsValid()) { return Found->Get(); }
		}
		UMaterialInterface* Made = nullptr;
#if WITH_EDITOR
		Made = Compile(Name, bTranslucent, bVertexColor);
#endif
		if (!Made)
		{
			Made = Fallback();
			UE_LOG(LogIdealWorld, Warning, TEXT("Using BasicShapeMaterial for %s. Roughness and metallic will not show."), Name);
		}
		Cached.Add(Key, Made);
		return Made;
	}
}

UMaterialInterface* IWSurface::Lit()
{
	return Parent(TEXT("IWLit"), false, false);
}

UMaterialInterface* IWSurface::Terrain()
{
	return Parent(TEXT("IWTerrain"), false, true);
}

UMaterialInterface* IWSurface::Water()
{
	return Parent(TEXT("IWWater"), true, false);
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
	Instance->SetScalarParameterValue(TEXT("Opacity"), bClear ? 0.35f : 1.0f);
	Instance->SetScalarParameterValue(TEXT("Specular"), bClear ? 0.8f : 0.5f);
	return Instance;
}
