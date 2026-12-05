// Ideal World - engine-free core.
//
// Where the Place tool puts a part (build_controller.gd's aim ray and
// _placement_record). The game layer supplies the ray in grid metres.

#pragma once

#include "IWBuildModel.h"

namespace IW
{
	struct AimResult
	{
		bool bHasTarget = false;
		int HitUid = 0;          // 0 when the ray hit the pad, not a part
		Vec3 Point;              // grid metres
		Vec3 Normal;             // points back toward the ray
		IVec3 Cell;
		int Axis = 1;            // 0 X, 1 Y, 2 Z
		int FaceSign = 1;        // +1 if the face normal's dominant component is positive
	};

	namespace Placement
	{
		/**
		 * Ray against the pad (Y = 0, inside the grid) and every part's real
		 * shape. Dir need not be unit. Reach is metres. Nothing is hit when the
		 * ray misses or the nearest hit is farther than Reach.
		 */
		AimResult Aim(const BuildModel& Model, const Vec3& Origin, const Vec3& Dir, double Reach);

		/**
		 * The part the Place tool would add: default size, brush material and
		 * colour, pushed up against the face under the cursor. The same rules
		 * as build_controller.gd.
		 */
		PartRecord MakeRecord(const std::string& Type, const Basis& Rot, const std::string& Material,
			const Color& Brush, const AimResult& Aim);
	}
}
