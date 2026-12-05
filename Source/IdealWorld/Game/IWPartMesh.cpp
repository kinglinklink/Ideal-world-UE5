#include "IWPartMesh.h"

#include "IdealWorld.h"
#include "IWConv.h"
#include "IWGeometry.h"
#include "IWMaterials.h"

#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "ProceduralMeshComponent.h"

namespace IWPartMesh
{
	static UMaterialInterface* BaseMaterial()
	{
		static TWeakObjectPtr<UMaterialInterface> Cached;
		if (!Cached.IsValid())
		{
			UMaterialInterface* Loaded = LoadObject<UMaterialInterface>(nullptr,
				TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			if (!Loaded)
			{
				UE_LOG(LogIdealWorld, Warning, TEXT("Engine BasicShapeMaterial is missing; parts will be the default grey."));
			}
			Cached = Loaded;
		}
		return Cached.Get();
	}

	static void ApplyColor(UProceduralMeshComponent* Mesh, int32 SectionIndex, const FLinearColor& Color)
	{
		UMaterialInterface* Base = BaseMaterial();
		if (!Base) { return; }
		UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(Base, Mesh);
		Instance->SetVectorParameterValue(TEXT("Color"), Color);
		Instance->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mesh->SetMaterial(SectionIndex, Instance);
	}

	static void AddTriangle(TArray<FVector>& Verts, TArray<int32>& Indices, TArray<FVector>& Normals,
		TArray<FVector2D>& UV, TArray<FLinearColor>& Colors, const FVector& A, const FVector& B, const FVector& C,
		const FLinearColor& Color)
	{
		// The Y/Z axis swap mirrors the mesh. Emitting A, C, B makes Unreal's
		// cross product point the same way the core's outward normal does.
		// If every part renders inside-out, emit A, B, C and flip this cross.
		const FVector Out = FVector::CrossProduct(C - A, B - A).GetSafeNormal();
		const int32 At = Verts.Num();
		Verts.Add(A);
		Verts.Add(C);
		Verts.Add(B);
		Normals.Add(Out);
		Normals.Add(Out);
		Normals.Add(Out);
		UV.Add(FVector2D(0, 0));
		UV.Add(FVector2D(1, 0));
		UV.Add(FVector2D(0, 1));
		Colors.Add(Color);
		Colors.Add(Color);
		Colors.Add(Color);
		Indices.Add(At);
		Indices.Add(At + 1);
		Indices.Add(At + 2);
		// The reversed triangle too. A wrong winding then still draws the part,
		// instead of culling every face and looking like the click did nothing.
		const int32 Back = Verts.Num();
		Verts.Add(A);
		Verts.Add(B);
		Verts.Add(C);
		Normals.Add(-Out);
		Normals.Add(-Out);
		Normals.Add(-Out);
		UV.Add(FVector2D(0, 0));
		UV.Add(FVector2D(0, 1));
		UV.Add(FVector2D(1, 0));
		Colors.Add(Color);
		Colors.Add(Color);
		Colors.Add(Color);
		Indices.Add(Back);
		Indices.Add(Back + 1);
		Indices.Add(Back + 2);
	}

	static FVector ToLocal(const IW::Vec3& GridMetres, const IW::Vec3& Origin)
	{
		return IWConv::ToUE(GridMetres - Origin);
	}

	void Append(UProceduralMeshComponent* Mesh, int32& Section, TArray<TArray<FVector>>& Convexes,
		const IW::PartRecord& Record, const std::string& Half, const IW::Vec3& SpaceOrigin,
		bool bBoxCollision, const IW::Vec3& PieceMiddle, const IW::Vec3& CollisionSize,
		const IW::Color* ColorOverride)
	{
		if (!Mesh) { return; }
		IW::MeshOptions Options;
		Options.Half = Half;
		const IW::MeshData& Shape = IW::Geometry::UnitMesh(Record.Type, Options);
		const IW::Vec3 SizeM = IW::Units::ToMetres(Record.Size);
		const IW::Vec3 Center = Record.Pos.ToVec() * IW::Units::Unit;
		const IW::Color BodyColor = ColorOverride ? *ColorOverride : Record.PartColor;
		const FLinearColor BodyLinear = IWConv::ToLinear(BodyColor);
		const FLinearColor DetailLinear = IWConv::ToLinear(ColorOverride ? *ColorOverride : Shape.DetailColor);

		TArray<FVector> BodyV, BodyN, DetailV, DetailN;
		TArray<int32> BodyI, DetailI;
		TArray<FVector2D> BodyUV, DetailUV;
		TArray<FLinearColor> BodyC, DetailC;
		TArray<FProcMeshTangent> NoTangents;

		for (const IW::Tri& Triangle : Shape.Tris)
		{
			const auto Place = [&](const IW::Vec3& Unit) {
				return ToLocal(Center + Record.Rot * Unit.Mul(SizeM), SpaceOrigin);
			};
			const FVector A = Place(Triangle.A);
			const FVector B = Place(Triangle.B);
			const FVector C = Place(Triangle.C);
			const bool bDetail = Shape.HasDetail && Triangle.Surface != 0;
			if (bDetail) { AddTriangle(DetailV, DetailI, DetailN, DetailUV, DetailC, A, B, C, DetailLinear); }
			else { AddTriangle(BodyV, BodyI, BodyN, BodyUV, BodyC, A, B, C, BodyLinear); }
		}

		auto Push = [&](TArray<FVector>& V, TArray<int32>& I, TArray<FVector>& N, TArray<FVector2D>& UV,
			TArray<FLinearColor>& C, const FLinearColor& Color) {
			if (V.Num() == 0) { return; }
			Mesh->CreateMeshSection_LinearColor(Section, V, I, N, UV, C, NoTangents, false);
			ApplyColor(Mesh, Section, Color);
			++Section;
		};
		Push(BodyV, BodyI, BodyN, BodyUV, BodyC, BodyLinear);
		Push(DetailV, DetailI, DetailN, DetailUV, DetailC, DetailLinear);

		if (bBoxCollision)
		{
			const IW::Vec3 Half = CollisionSize * 0.5;
			if (Half.X > 1e-5 && Half.Y > 1e-5 && Half.Z > 1e-5)
			{
				TArray<FVector> Points;
				for (int X = -1; X <= 1; X += 2)
				{
					for (int Y = -1; Y <= 1; Y += 2)
					{
						for (int Z = -1; Z <= 1; Z += 2)
						{
							const IW::Vec3 Local(Half.X * X, Half.Y * Y, Half.Z * Z);
							Points.Add(ToLocal(PieceMiddle + Record.Rot * Local, SpaceOrigin));
						}
					}
				}
				Convexes.Add(Points);
			}
			return;
		}

		for (const std::vector<IW::Vec3>& Hull : IW::Geometry::UnitConvexPieces(Record.Type))
		{
			TArray<FVector> Points;
			Points.Reserve((int32)Hull.size());
			for (const IW::Vec3& Unit : Hull)
			{
				Points.Add(ToLocal(Center + Record.Rot * Unit.Mul(SizeM), SpaceOrigin));
			}
			if (Points.Num() >= 4) { Convexes.Add(Points); }
		}
	}

	void CommitCollision(UProceduralMeshComponent* Mesh, const TArray<TArray<FVector>>& Convexes)
	{
		if (!Mesh) { return; }
		Mesh->bUseComplexAsSimpleCollision = false;
		Mesh->ClearCollisionConvexMeshes();
		for (const TArray<FVector>& Hull : Convexes)
		{
			if (Hull.Num() >= 4) { Mesh->AddCollisionConvexMesh(Hull); }
		}
		Mesh->RecreatePhysicsState();
	}

	static void Quiet(UProceduralMeshComponent* Mesh)
	{
		Mesh->bAffectDynamicIndirectLighting = false;
		Mesh->bAffectDistanceFieldLighting = false;
		Mesh->SetVisibleInRayTracing(false);
	}

	void MakeSolid(UProceduralMeshComponent* Mesh, const IW::PartRecord& Record)
	{
		if (!Mesh) { return; }
		Mesh->ClearAllMeshSections();
		int32 Section = 0;
		TArray<TArray<FVector>> Convexes;
		Append(Mesh, Section, Convexes, Record, std::string(), IW::Vec3(), false, IW::Vec3(), IW::Vec3(), nullptr);
		Quiet(Mesh);
		Mesh->SetCastShadow(true);
		Mesh->SetMobility(EComponentMobility::Static);
		Mesh->SetCollisionProfileName(TEXT("BlockAll"));
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		CommitCollision(Mesh, Convexes);
	}

	void MakeGhost(UProceduralMeshComponent* Mesh, const IW::PartRecord& Record, const IW::Color& Tint)
	{
		if (!Mesh) { return; }
		Mesh->ClearAllMeshSections();
		int32 Section = 0;
		TArray<TArray<FVector>> Convexes;
		Append(Mesh, Section, Convexes, Record, std::string(), IW::Vec3(), false, IW::Vec3(), IW::Vec3(), &Tint);
		Quiet(Mesh);
		Mesh->SetCastShadow(false);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetVisibility(true);
	}

	UPhysicalMaterial* MakeFrictionMaterial(UObject* Outer, double Coefficient)
	{
		UPhysicalMaterial* Material = NewObject<UPhysicalMaterial>(Outer);
		// Multiply combine: this times the world's 1.0 is sqrt(mu), the geometric mean.
		Material->Friction = FMath::Sqrt(FMath::Max(0.0, Coefficient));
		Material->Restitution = 0.0f;
		return Material;
	}
}
