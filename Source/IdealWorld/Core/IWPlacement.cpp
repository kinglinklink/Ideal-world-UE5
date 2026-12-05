#include "IWPlacement.h"

#include "IWGeometry.h"
#include "IWParts.h"

namespace IW
{
	namespace Placement
	{
		AimResult Aim(const BuildModel& Model, const Vec3& Origin, const Vec3& Dir, double Reach)
		{
			AimResult Result;
			const Vec3 Direction = Dir.Normalized();
			if (Direction.LengthSquared() < 0.5 || Reach <= 0.0) { return Result; }

			double Best = Reach;
			const double MinHit = 0.02;

			if (std::fabs(Direction.Y) > 1e-8)
			{
				const double T = -Origin.Y / Direction.Y;
				if (T > MinHit && T < Best)
				{
					const Vec3 Point = Origin + Direction * T;
					const Vec3 Pad = GridSize::SizeMetres();
					if (Point.X >= 0.0 && Point.Z >= 0.0 && Point.X <= Pad.X && Point.Z <= Pad.Z)
					{
						Best = T;
						Result.bHasTarget = true;
						Result.HitUid = 0;
						Result.Point = Point;
						Result.Normal = Vec3(0, 1, 0);
					}
				}
			}

			for (const auto& Pair : Model.All())
			{
				const PartRecord& Part = Pair.second;
				const Box Bounds = Records::BoundsOf(Part);
				const double BoxHit = Geometry::RayBox(Origin, Direction, Bounds.Grow(0.01));
				if (BoxHit < 0.0 || BoxHit > Best) { continue; }

				const Vec3 SizeM = Units::ToMetres(Part.Size);
				const Vec3 Center = Part.Pos.ToVec() * Units::Unit;
				// A named options object, so the returned cache reference is not
				// tied to the default-argument temporary (a dangling-reference
				// error under newer warning settings).
				const MeshOptions Options;
				const MeshData& Mesh = Geometry::UnitMesh(Part.Type, Options);
				for (const Tri& Triangle : Mesh.Tris)
				{
					const Vec3 A = Center + Part.Rot * Triangle.A.Mul(SizeM);
					const Vec3 B = Center + Part.Rot * Triangle.B.Mul(SizeM);
					const Vec3 C = Center + Part.Rot * Triangle.C.Mul(SizeM);
					const double Hit = Geometry::RayTriangle(Origin, Direction, A, B, C);
					if (Hit <= MinHit || Hit >= Best) { continue; }
					Best = Hit;
					Result.bHasTarget = true;
					Result.HitUid = Pair.first;
					Result.Point = Origin + Direction * Hit;
					Vec3 Normal = (B - A).Cross(C - A);
					if (Normal.Dot(Direction) > 0.0) { Normal = -Normal; }
					const double Length = Normal.Length();
					Result.Normal = Length > 1e-12 ? Normal / Length : Vec3(0, 1, 0);
				}
			}

			if (!Result.bHasTarget) { return Result; }
			const Vec3 Stepped = Result.Point + Result.Normal * (Units::Cell * 0.5);
			Result.Cell = Records::PointToCell(Stepped);
			const Vec3 AbsNormal = Result.Normal.Abs();
			Result.Axis = AbsNormal.MaxAxisIndex();
			Result.FaceSign = Result.Normal[Result.Axis] >= 0.0 ? 1 : -1;
			return Result;
		}

		PartRecord MakeRecord(const std::string& Type, const Basis& Rot, const std::string& Material,
			const Color& Brush, const AimResult& Aim)
		{
			const IVec3 Size = Records::DefaultSizeUnits(Type);
			IVec3 Center = Records::CellCenterUnits(Aim.Cell);
			PartRecord Draft = Records::Make(Type, Center, Rot, Size, Material, Parts::PlacementColor(Type, Brush));
			const Vec3 Half = Records::HalfExtentUnits(Draft);
			for (int Axis = 0; Axis < 3; ++Axis)
			{
				if (Axis == Aim.Axis)
				{
					if (Parts::SitsMidCell(Type)) { continue; }
					const int Gap = Units::HalfCellUnits - (int)std::lround(Half[Axis]);
					Center[Axis] -= Aim.FaceSign * Gap;
					continue;
				}
				const int Extent = (int)std::lround(Half[Axis] * 2.0);
				if (Extent % Units::UnitsPerCell != 0) { continue; }
				const int Low = Center[Axis] - (int)std::lround(Half[Axis]);
				const int Offset = PosModInt(Low, Units::UnitsPerCell);
				if (Offset != 0) { Center[Axis] += Units::UnitsPerCell - Offset; }
			}
			Draft.Pos = Center;
			return Draft;
		}
	}
}
