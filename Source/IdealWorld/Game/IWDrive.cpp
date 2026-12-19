#include "IWDrive.h"

#include "IWConv.h"
#include "IWMachineActor.h"
#include "IWParts.h"
#include "ProceduralMeshComponent.h"
#include "IWSpawnPlan.h"
#include "IWUnits.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "PhysicsEngine/BodyInstance.h"

// The drive runs inside Chaos as a sim callback, so motors, servos, pistons,
// springs, clutches, brakes and gears push on every 240 Hz physics step, not
// once per rendered frame.
#include "Chaos/SimCallbackInput.h"
#include "Chaos/SimCallbackObject.h"
#include "PBDRigidsSolver.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "PhysicsProxy/SingleParticlePhysicsProxy.h"

#include <algorithm>

static TAutoConsoleVariable<int32> CVarIWDriveOnPhysicsStep(
	TEXT("iw.DriveOnPhysicsStep"),
	1,
	TEXT("1 (default): motors, servos, pistons, springs and gears push on every 240 Hz physics step.\n")
	TEXT("0: the old way, one push per rendered frame. Takes effect on the next spawn."),
	ECVF_Default);

namespace
{
	struct FPort
	{
		int32 Uid = 0;
		FName Output;
		bool bLinked = false;
	};

	FPort PortFrom(const IW::Links& Links, const char* Id)
	{
		FPort P;
		const auto Found = Links.find(Id);
		if (Found != Links.end())
		{
			P.bLinked = true;
			P.Uid = Found->second.Uid;
			P.Output = UTF8_TO_TCHAR(Found->second.Output.c_str());
		}
		return P;
	}

	/** Key state for one input block. Lives on the game thread only. */
	struct FInputState
	{
		FKey Key;
		FKey Second;
		bool bTwo = false;
		bool bToggle = false;
		bool bPulse = false;
		bool bWas = false;
		bool bLatched = false;
		float Pressed = 0.0f;
		float Value = 0.0f;
	};

	/** What an input block reads this step, as the drive sees it. */
	struct FIWInputValue
	{
		float Pressed = 0.0f;
		float Value = 0.0f;
	};

	/** A, B and Body fields below are indexes into the spawned machine list. */
	struct FTurner
	{
		int32 Uid = 0;
		FName Role;
		int32 A = INDEX_NONE;
		int32 B = INDEX_NONE;
		FVector Axis = FVector::UpVector;
		FVector Across = FVector::ForwardVector;
		float Angle = 0.0f;
		float Last = 0.0f;
		float Rate = 0.0f;
		float Setpoint = 0.0f;
		float Hold = 0.0f;
		float MaxTorque = 100.0f;
		float TopSpin = 62.8f;
		float Accel = 62.8f;
		float ServoSpeed = 1.57f;
		float ServoEase = 6.28f;
		float DefaultRad = 0.0f;
		float PositiveRad = 1.57f;
		float NegativeRad = -1.57f;
		float Friction = 0.0f;
		float MinRad = -1.57f;
		float MaxRad = 1.57f;
		bool bLimited = false;
		bool bSpinFree = false;
		bool bHoldAngle = false;
		bool bEngaged = true;
		FPort Speed, Counter, Clock, GoPos, GoNeg, AngleIn, Engage, Amount, Brake;
	};

	struct FSlider
	{
		int32 Uid = 0;
		FName Role;
		int32 A = INDEX_NONE;
		int32 B = INDEX_NONE;
		FVector Axis = FVector::UpVector;
		FVector AnchorA = FVector::ZeroVector;
		FVector AnchorB = FVector::ZeroVector;
		float Rate = 0.0f;
		float Setpoint = 0.0f;
		float Hold = 0.0f;
		float Start = 0.0f;
		float Longest = 1.0f;
		float Force = 1000.0f;
		float Speed = 0.5f;
		float Easing = 2.0f;
		float Built = 0.25f;
		float Rest = 0.25f;
		float Stiffness = 1000.0f;
		float Damping = 10.0f;
		bool bHold = true;
		FPort Extend, Length, On;
	};

	struct FGear
	{
		int32 Uid = 0;
		FName Type;
		int32 Body = INDEX_NONE;
		FVector Axis = FVector::UpVector;
		FVector Centre = FVector::ZeroVector;
		float Teeth = 12.0f;
		float Radius = 0.125f;
		IW::Vec3 CentreM;
		IW::Vec3 AxisM;
	};

	struct FMesh
	{
		int32 A = 0;
		int32 B = 0;
		float WeightA = 1.0f;
		float WeightB = 1.0f;
		float Sense = 1.0f;
	};

	FKey KeyFrom(const std::string& Name)
	{
		const FString Text = UTF8_TO_TCHAR(Name.c_str());
		const FString Clean = Text.TrimStartAndEnd();
		if (Clean.Len() == 1)
		{
			const TCHAR C = FChar::ToUpper(Clean[0]);
			if ((C >= TEXT('A') && C <= TEXT('Z')) || (C >= TEXT('0') && C <= TEXT('9')))
			{
				FString Letter;
				Letter.AppendChar(C);
				return FKey(FName(*Letter));
			}
		}
		if (Clean.Equals(TEXT("Space"), ESearchCase::IgnoreCase)) { return EKeys::SpaceBar; }
		if (Clean.Equals(TEXT("Shift"), ESearchCase::IgnoreCase)) { return EKeys::LeftShift; }
		if (Clean.Equals(TEXT("Up"), ESearchCase::IgnoreCase)) { return EKeys::Up; }
		if (Clean.Equals(TEXT("Down"), ESearchCase::IgnoreCase)) { return EKeys::Down; }
		if (Clean.Equals(TEXT("Left"), ESearchCase::IgnoreCase)) { return EKeys::Left; }
		if (Clean.Equals(TEXT("Right"), ESearchCase::IgnoreCase)) { return EKeys::Right; }
		return FKey(FName(*Clean));
	}

	bool KeyDown(APlayerController* Player, const FKey& Key)
	{
		return Player && Key.IsValid() && Player->IsInputKeyDown(Key);
	}

	UPrimitiveComponent* BodyOf(const TArray<TObjectPtr<AActor>>& Machines, int32 Index)
	{
		if (Index < 0 || Index >= Machines.Num()) { return nullptr; }
		const AIWMachineActor* Actor = Cast<AIWMachineActor>(Machines[Index].Get());
		return Actor ? Actor->Body.Get() : nullptr;
	}

	float Ease(float& Setpoint, float& Rate, float Target, float Top, float Easing, float Dt)
	{
		const float Error = Target - Setpoint;
		float Approach = Top;
		if (Easing > 0.0f) { Approach = FMath::Min(Top, FMath::Sqrt(2.0f * Easing * FMath::Abs(Error))); }
		const float WantedRate = FMath::Sign(Error) * Approach;
		Rate = FMath::FInterpConstantTo(Rate, WantedRate, Dt, Easing > 0.0f ? Easing : 1e8f);
		if (FMath::Abs(Error) <= FMath::Abs(Rate) * Dt)
		{
			Setpoint = Target;
			Rate = 0.0f;
			return 0.0f;
		}
		Setpoint += Rate * Dt;
		return Rate;
	}

	// ---------------------------------------------------------------------
	// Bodies, as one drive step sees them.
	//
	// The same step code runs in two places: on the physics thread inside
	// Chaos (every 240 Hz step, the normal path) and on the game thread once
	// per frame (the fallback, iw.DriveOnPhysicsStep 0). IBodyIO is the only
	// thing that differs between the two.
	// ---------------------------------------------------------------------

	/** Units: cm, cm/s, rad/s, kg. The body origin is its centre of mass (IWBuildMachine puts it there). */
	struct FBodyNow
	{
		bool bValid = false;
		bool bMoving = false;
		FVector Pos = FVector::ZeroVector;
		FQuat Rot = FQuat::Identity;
		FVector Vel = FVector::ZeroVector;
		FVector Spin = FVector::ZeroVector;
		double InvMass = 0.0;
		/** 1 / (kg cm^2) about the body's own axes. */
		FVector InvInertia = FVector::ZeroVector;

		FVector VelocityAt(const FVector& Point) const
		{
			return Vel + FVector::CrossProduct(Spin, Point - Pos);
		}
	};

	class IBodyIO
	{
	public:
		virtual ~IBodyIO() = default;
		virtual FBodyNow Read(int32 Index) const = 0;
		/** Linear impulse through the centre of mass, kg cm/s. */
		virtual void Push(int32 Index, const FVector& Impulse) = 0;
		/** Angular impulse, kg cm^2/s. */
		virtual void Twist(int32 Index, const FVector& Impulse) = 0;
	};

	/** Game thread: the fallback path, through the components. */
	class FComponentIO final : public IBodyIO
	{
	public:
		explicit FComponentIO(const TArray<TWeakObjectPtr<UPrimitiveComponent>>& InBodies) : Bodies(InBodies) {}

		virtual FBodyNow Read(int32 Index) const override
		{
			FBodyNow Now;
			UPrimitiveComponent* Body = Get(Index);
			if (!Body) { return Now; }
			Now.bValid = true;
			Now.Pos = Body->GetComponentLocation();
			Now.Rot = Body->GetComponentQuat();
			Now.bMoving = Body->IsSimulatingPhysics();
			if (Now.bMoving)
			{
				Now.Vel = Body->GetPhysicsLinearVelocity();
				Now.Spin = Body->GetPhysicsAngularVelocityInRadians();
				Now.InvMass = 1.0 / FMath::Max(Body->GetMass(), 0.05f);
				const FVector I = Body->GetInertiaTensor();
				Now.InvInertia = FVector(I.X > 1e-6 ? 1.0 / I.X : 0.0, I.Y > 1e-6 ? 1.0 / I.Y : 0.0, I.Z > 1e-6 ? 1.0 / I.Z : 0.0);
			}
			return Now;
		}

		virtual void Push(int32 Index, const FVector& Impulse) override
		{
			UPrimitiveComponent* Body = Get(Index);
			if (!Body || !Body->IsSimulatingPhysics()) { return; }
			Body->AddImpulse(Impulse, NAME_None, false);
			Body->WakeAllRigidBodies();
		}

		virtual void Twist(int32 Index, const FVector& Impulse) override
		{
			UPrimitiveComponent* Body = Get(Index);
			if (!Body || !Body->IsSimulatingPhysics()) { return; }
			Body->AddAngularImpulseInRadians(Impulse, NAME_None, false);
			Body->WakeAllRigidBodies();
		}

	private:
		UPrimitiveComponent* Get(int32 Index) const
		{
			return Bodies.IsValidIndex(Index) ? Bodies[Index].Get() : nullptr;
		}

		const TArray<TWeakObjectPtr<UPrimitiveComponent>>& Bodies;
	};

	/**
	 * Physics thread: the normal path. Reads and pushes go straight to the
	 * Chaos particles for this step. An impulse becomes a force held for one
	 * step (impulse / step length).
	 *
	 * Unreal 5.4 renamed the physics-thread getters X(), R(), V() and W() to
	 * GetX(), GetR(), GetV() and GetW(). If the 5.8 compile names one of the
	 * lines in Read(), this is the only place that touches them.
	 */
	class FHandleIO final : public IBodyIO
	{
	public:
		FHandleIO(const TArray<FPhysicsActorHandle>& InProxies, const TArray<bool>& InMoving, float InDt)
			: Proxies(InProxies), Moving(InMoving), Dt(InDt) {}

		virtual FBodyNow Read(int32 Index) const override
		{
			FBodyNow Now;
			Chaos::FRigidBodyHandle_Internal* Handle = Get(Index);
			if (!Handle) { return Now; }
			Now.bValid = true;
			Now.Pos = FVector(Handle->GetX());
			Now.Rot = FQuat(Handle->GetR());
			Now.bMoving = Moving.IsValidIndex(Index) && Moving[Index];
			if (Now.bMoving)
			{
				Now.Vel = FVector(Handle->GetV());
				Now.Spin = FVector(Handle->GetW());
				Now.InvMass = (double)Handle->InvM();
				Now.InvInertia = FVector(Handle->InvI());
			}
			return Now;
		}

		virtual void Push(int32 Index, const FVector& Impulse) override
		{
			if (!Moving.IsValidIndex(Index) || !Moving[Index] || Dt <= 0.0f) { return; }
			if (Chaos::FRigidBodyHandle_Internal* Handle = Get(Index))
			{
				Handle->AddForce(Impulse / Dt);
			}
		}

		virtual void Twist(int32 Index, const FVector& Impulse) override
		{
			if (!Moving.IsValidIndex(Index) || !Moving[Index] || Dt <= 0.0f) { return; }
			if (Chaos::FRigidBodyHandle_Internal* Handle = Get(Index))
			{
				Handle->AddTorque(Impulse / Dt);
			}
		}

	private:
		Chaos::FRigidBodyHandle_Internal* Get(int32 Index) const
		{
			if (!Proxies.IsValidIndex(Index) || !Proxies[Index]) { return nullptr; }
			return Proxies[Index]->GetPhysicsThreadAPI();
		}

		const TArray<FPhysicsActorHandle>& Proxies;
		const TArray<bool>& Moving;
		float Dt = 0.0f;
	};

	/** Inverse inertia about a world axis, 1 / (kg m^2). Zero for a body that does not move. */
	double InvSpin(const FBodyNow& Body, const FVector& Axis)
	{
		if (!Body.bMoving) { return 0.0; }
		const FVector Local = Body.Rot.UnrotateVector(Axis);
		const double PerCm2 = Body.InvInertia.X * Local.X * Local.X
			+ Body.InvInertia.Y * Local.Y * Local.Y
			+ Body.InvInertia.Z * Local.Z * Local.Z;
		return PerCm2 * 10000.0;
	}

	/** Drive the spin of B relative to A about Axis toward Wanted (rad/s), with at most MaxTorque (N m). */
	void MatchSpin(IBodyIO& IO, int32 IndexA, const FBodyNow& A, int32 IndexB, const FBodyNow& B,
		const FVector& Axis, float Current, float Wanted, float MaxTorque, float Dt)
	{
		const double Give = InvSpin(A, Axis) + InvSpin(B, Axis);
		if (Give <= 0.0 || Dt <= 0.0f) { return; }
		double Impulse = ((double)Wanted - (double)Current) / Give;
		const double Limit = (double)MaxTorque * (double)Dt;
		Impulse = FMath::Clamp(Impulse, -Limit, Limit);
		if (FMath::Abs(Impulse) < 1e-8) { return; }
		const FVector Kick = Axis * (Impulse * 10000.0);
		if (A.bMoving) { IO.Twist(IndexA, -Kick); }
		if (B.bMoving) { IO.Twist(IndexB, Kick); }
	}

	/** Drive the slide of B relative to A along Axis toward Wanted (m/s), with at most MaxForce (N). */
	void MatchSlide(IBodyIO& IO, int32 IndexA, const FBodyNow& A, int32 IndexB, const FBodyNow& B,
		const FVector& Axis, float Current, float Wanted, float MaxForce, float Dt)
	{
		const double Give = A.InvMass + B.InvMass;
		if (Give <= 0.0 || Dt <= 0.0f) { return; }
		double Impulse = ((double)Wanted - (double)Current) / Give;
		const double Limit = (double)MaxForce * (double)Dt;
		Impulse = FMath::Clamp(Impulse, -Limit, Limit);
		const FVector Kick = Axis * (Impulse * 100.0);
		if (A.bMoving) { IO.Push(IndexA, -Kick); }
		if (B.bMoving) { IO.Push(IndexB, Kick); }
	}

	/** An impulse (kg cm/s) at a world point (cm): a push plus the twist it makes about the centre of mass. */
	void PushAt(IBodyIO& IO, int32 Index, const FBodyNow& Body, const FVector& Impulse, const FVector& Point)
	{
		if (!Body.bMoving) { return; }
		IO.Push(Index, Impulse);
		IO.Twist(Index, FVector::CrossProduct(Point - Body.Pos, Impulse));
	}

	/** Everything the drive keeps between steps. Owned by exactly one thread at a time. */
	struct FDriveState
	{
		TArray<FTurner> Turners;
		TArray<FSlider> Sliders;
		TArray<FGear> Gears;
		TArray<FMesh> Meshes;
		TMap<int32, FIWInputValue> Inputs;
		TMap<int32, TMap<FName, float>> Out;
		int32 Occupied = 0;

		float Read(const FPort& Port, float Unlinked) const
		{
			if (!Port.bLinked) { return Unlinked; }
			if (const FIWInputValue* Input = Inputs.Find(Port.Uid))
			{
				return Port.Output == TEXT("pressed") ? Input->Pressed : Input->Value;
			}
			if (Port.Output == TEXT("occupied")) { return Port.Uid == Occupied ? 1.0f : 0.0f; }
			if (const TMap<FName, float>* Values = Out.Find(Port.Uid))
			{
				if (const float* Value = Values->Find(Port.Output)) { return *Value; }
			}
			return 0.0f;
		}

		void Step(IBodyIO& IO, float Dt);
	};

	void FDriveState::Step(IBodyIO& IO, float Dt)
	{
		for (FTurner& T : Turners)
		{
			const FBodyNow A = IO.Read(T.A);
			const FBodyNow B = IO.Read(T.B);
			if (!A.bValid || !B.bValid) { continue; }
			const FVector Axis = A.Rot.RotateVector(T.Axis).GetSafeNormal();
			const FVector From = A.Rot.RotateVector(T.Across);
			const FVector To = B.Rot.RotateVector(T.Across);
			const float Wrapped = (float)FMath::Atan2(FVector::DotProduct(Axis, FVector::CrossProduct(From, To)), FVector::DotProduct(From, To));
			T.Angle += FMath::FindDeltaAngleRadians(T.Last, Wrapped);
			T.Last = Wrapped;
			const float Spin = (float)FVector::DotProduct(B.Spin - A.Spin, Axis);
			float Wanted = 0.0f;
			float Torque = 0.0f;
			bool bOn = false;
			if (T.Role == TEXT("motor"))
			{
				float Command = FMath::Clamp(Read(T.Speed, 0.0f), -1.0f, 1.0f);
				if (Read(T.Counter, 0.0f) != 0.0f) { Command += 1.0f; }
				if (Read(T.Clock, 0.0f) != 0.0f) { Command -= 1.0f; }
				Command = FMath::Clamp(Command, -1.0f, 1.0f);
				if (Command == 0.0f && T.bSpinFree) { T.Rate = Spin; }
				else
				{
					T.Rate = FMath::FInterpConstantTo(T.Rate, Command * T.TopSpin, Dt, T.Accel);
					Wanted = T.Rate;
					Torque = T.MaxTorque;
					bOn = true;
				}
				Out.FindOrAdd(T.Uid).Add(TEXT("shaft_speed"), Spin * 60.0f / (float)IW::kTau);
			}
			else if (T.Role == TEXT("servo"))
			{
				const bool bPos = Read(T.GoPos, 0.0f) != 0.0f;
				const bool bNeg = Read(T.GoNeg, 0.0f) != 0.0f;
				float Target = T.DefaultRad;
				bool bCommand = true;
				if (bPos && !bNeg) { Target = T.PositiveRad; }
				else if (bNeg && !bPos) { Target = T.NegativeRad; }
				else if (T.AngleIn.bLinked) { Target = FMath::DegreesToRadians(Read(T.AngleIn, 0.0f)); }
				else
				{
					bCommand = false;
					if (T.bHoldAngle) { Target = T.Hold; }
				}
				Ease(T.Setpoint, T.Rate, Target, T.ServoSpeed, T.ServoEase, Dt);
				if (bCommand) { T.Hold = T.Setpoint; }
				Wanted = T.Rate + 0.2f * (T.Setpoint - T.Angle) / Dt;
				Torque = T.MaxTorque;
				bOn = true;
				Out.FindOrAdd(T.Uid).Add(TEXT("angle"), FMath::RadiansToDegrees(T.Angle));
			}
			else if (T.Role == TEXT("clutch") || T.Role == TEXT("brake"))
			{
				float Share = 1.0f;
				bool bGrip = T.Role == TEXT("clutch") ? T.bEngaged : false;
				if (T.Role == TEXT("clutch") && T.Engage.bLinked) { bGrip = Read(T.Engage, 0.0f) != 0.0f; }
				if (T.Amount.bLinked)
				{
					Share = FMath::Clamp(Read(T.Amount, 0.0f), 0.0f, 1.0f);
					if (T.Role == TEXT("brake") || !T.Engage.bLinked) { bGrip = Share > 0.0f; }
				}
				if (T.Role == TEXT("brake") && Read(T.Brake, 0.0f) != 0.0f) { bGrip = true; }
				if (bGrip) { Wanted = 0.0f; Torque = T.MaxTorque * Share; bOn = true; }
			}
			else if (T.Friction > 0.0f)
			{
				Wanted = 0.0f;
				Torque = T.Friction;
				bOn = true;
			}
			if (T.bLimited)
			{
				if (T.Angle < T.MinRad) { Wanted = (T.MinRad - T.Angle) / Dt; Torque = FMath::Max(Torque, 500.0f); bOn = true; }
				else if (T.Angle > T.MaxRad) { Wanted = (T.MaxRad - T.Angle) / Dt; Torque = FMath::Max(Torque, 500.0f); bOn = true; }
			}
			if (bOn) { MatchSpin(IO, T.A, A, T.B, B, Axis, Spin, Wanted, Torque, Dt); }
		}

		for (FSlider& S : Sliders)
		{
			const FBodyNow A = IO.Read(S.A);
			const FBodyNow B = IO.Read(S.B);
			if (!A.bValid || !B.bValid) { continue; }
			const FVector Axis = A.Rot.RotateVector(S.Axis).GetSafeNormal();
			const FVector PointA = A.Pos + A.Rot.RotateVector(S.AnchorA);
			const FVector PointB = B.Pos + B.Rot.RotateVector(S.AnchorB);
			const float OutM = (float)FVector::DotProduct(PointB - PointA, Axis) / 100.0f;
			const float Moving = (float)FVector::DotProduct(B.VelocityAt(PointB) - A.VelocityAt(PointA), Axis) / 100.0f;
			if (S.Role == TEXT("spring"))
			{
				const double Loosen = A.InvMass + B.InvMass;
				if (Loosen > 0.0)
				{
					// Clamp so a stiff spring on a light body cannot overshoot in one step.
					// At 240 Hz the clamp is 16 times looser than at 60 Hz.
					const float Shared = (float)(1.0 / Loosen);
					const float Stiff = FMath::Min(S.Stiffness, 0.25f * Shared / (Dt * Dt));
					const float Damp = FMath::Min(S.Damping, 0.5f * Shared / Dt);
					const float Length = S.Built + OutM;
					const float Force = Stiff * (S.Rest - Length) - Damp * Moving;
					const FVector Kick = Axis * (Force * Dt * 100.0f);
					PushAt(IO, S.A, A, -Kick, PointA);
					PushAt(IO, S.B, B, Kick, PointB);
				}
				continue;
			}
			float Target = 0.0f;
			bool bCommand = false;
			if (S.Role == TEXT("piston"))
			{
				if (Read(S.Extend, 0.0f) != 0.0f)
				{
					Target = S.Longest - S.Start;
					bCommand = true;
				}
				else if (S.Length.bLinked)
				{
					Target = Read(S.Length, 0.0f) * (float)IW::Units::Cell - S.Start;
					bCommand = true;
				}
				else if (S.bHold) { Target = S.Hold; }
				Target = FMath::Clamp(Target, -S.Start, S.Longest - S.Start);
			}
			else if (Read(S.On, 0.0f) != 0.0f) { Target = S.Longest; }
			Ease(S.Setpoint, S.Rate, Target, S.Role == TEXT("piston") ? S.Speed : 2.0f, S.Role == TEXT("piston") ? S.Easing : 0.0f, Dt);
			if (bCommand) { S.Hold = S.Setpoint; }
			const float Wanted = S.Rate + 0.2f * (S.Setpoint - OutM) / Dt;
			MatchSlide(IO, S.A, A, S.B, B, Axis, Moving, Wanted, S.Force, Dt);
		}

		for (const FMesh& Mesh : Meshes)
		{
			const FGear* GearA = nullptr;
			const FGear* GearB = nullptr;
			for (const FGear& Gear : Gears)
			{
				if (Gear.Uid == Mesh.A) { GearA = &Gear; }
				if (Gear.Uid == Mesh.B) { GearB = &Gear; }
			}
			if (!GearA || !GearB) { continue; }
			const FBodyNow BodyA = IO.Read(GearA->Body);
			const FBodyNow BodyB = IO.Read(GearB->Body);
			if (!BodyA.bValid || !BodyB.bValid) { continue; }
			const FVector AxisA = BodyA.Rot.RotateVector(GearA->Axis).GetSafeNormal();
			const FVector AxisB = BodyB.Rot.RotateVector(GearB->Axis).GetSafeNormal();
			const float SpinA = (float)FVector::DotProduct(BodyA.Spin, AxisA);
			const float SpinB = (float)FVector::DotProduct(BodyB.Spin, AxisB);
			const float Slip = Mesh.WeightA * SpinA - Mesh.Sense * Mesh.WeightB * SpinB;
			const float Give = Mesh.WeightA * Mesh.WeightA * (float)InvSpin(BodyA, AxisA)
				+ Mesh.WeightB * Mesh.WeightB * (float)InvSpin(BodyB, AxisB);
			if (Give <= 1e-8f || FMath::Abs(Slip) < 0.0001f) { continue; }
			const float Push = Slip / Give;
			if (BodyA.bMoving) { IO.Twist(GearA->Body, AxisA * (-Push * Mesh.WeightA * 10000.0f)); }
			if (BodyB.bMoving) { IO.Twist(GearB->Body, AxisB * (Mesh.Sense * Push * Mesh.WeightB * 10000.0f)); }
		}
	}

	// ---------------------------------------------------------------------
	// The Chaos side. The game thread sends the key states once per frame;
	// the physics thread runs FDriveState::Step on every substep.
	// ---------------------------------------------------------------------

	struct FIWDriveInput : public Chaos::FSimCallbackInput
	{
		TArray<int32> Uids;
		TArray<FIWInputValue> Values;
		int32 Occupied = 0;

		void Reset()
		{
			Uids.Reset();
			Values.Reset();
			Occupied = 0;
		}
	};

	class FIWDriveSim : public Chaos::TSimCallbackObject<FIWDriveInput, Chaos::FSimCallbackNoOutput, Chaos::ESimCallbackOptions::Presimulate>
	{
	public:
		/** Filled on the game thread before the first step; after that only the physics thread touches these. */
		FDriveState State;
		TArray<FPhysicsActorHandle> Proxies;
		TArray<bool> Moving;

	protected:
		virtual void OnPreSimulate_Internal() override
		{
			// A frame's keys may reach only the first substep of that frame.
			// Keep the last ones seen for the substeps after it.
			if (const FIWDriveInput* In = GetConsumerInput_Internal())
			{
				State.Occupied = In->Occupied;
				for (int32 Index = 0; Index < In->Uids.Num() && Index < In->Values.Num(); ++Index)
				{
					State.Inputs.Add(In->Uids[Index], In->Values[Index]);
				}
			}
			const float Dt = (float)GetDeltaTime_Internal();
			if (Dt <= 0.0f) { return; }
			FHandleIO IO(Proxies, Moving, Dt);
			State.Step(IO, Dt);
		}
	};
}

struct FIWDrive
{
	/** Game thread only. */
	TMap<int32, FInputState> Keys;
	TArray<TWeakObjectPtr<UPrimitiveComponent>> Bodies;
	/** Bodies a joint or gear pushes. Kept awake so a push is never lost to sleep. */
	TArray<int32> Driven;
	TWeakObjectPtr<UWorld> World;

	/** The normal path: the state lives in the sim callback and is stepped by Chaos. */
	FIWDriveSim* Sim = nullptr;
	/** The fallback (iw.DriveOnPhysicsStep 0, or no Chaos solver): stepped here once per frame. */
	TUniquePtr<FDriveState> Local;
};

FIWDrive* IWDriveStart(const IW::SpawnPlan& Plan, const TArray<TObjectPtr<AActor>>& Machines)
{
	FIWDrive* Drive = new FIWDrive();
	TUniquePtr<FDriveState> State = MakeUnique<FDriveState>();

	TArray<FPhysicsActorHandle> Proxies;
	TArray<bool> Moving;
	for (int32 Index = 0; Index < Machines.Num(); ++Index)
	{
		UPrimitiveComponent* Body = BodyOf(Machines, Index);
		Drive->Bodies.Add(Body);
		FBodyInstance* Instance = Body ? Body->GetBodyInstance() : nullptr;
		Proxies.Add(Instance ? Instance->GetPhysicsActorHandle() : nullptr);
		Moving.Add(Body && Body->IsSimulatingPhysics());
		if (Body && !Drive->World.IsValid()) { Drive->World = Body->GetWorld(); }
	}

	for (const auto& Pair : Plan.Records)
	{
		const IW::PartRecord& R = Pair.second;
		if (R.Type == "input_block")
		{
			FInputState Key;
			Key.Key = KeyFrom(IW::Settings::Text(R.Props, "key", "W"));
			Key.Second = KeyFrom(IW::Settings::Text(R.Props, "second_key", "S"));
			const std::string Mode = IW::Settings::Text(R.Props, "mode", "Hold");
			const std::string Output = IW::Settings::Text(R.Props, "output", "Boolean");
			Key.bToggle = Mode == "Toggle";
			Key.bPulse = Mode == "Pulse";
			Key.bTwo = Output != "Boolean";
			Drive->Keys.Add(Pair.first, Key);
			State->Inputs.Add(Pair.first, FIWInputValue());
		}
	}
	for (const IW::JointPlan& Joint : Plan.Joints)
	{
		UPrimitiveComponent* A = BodyOf(Machines, Joint.BodyA);
		UPrimitiveComponent* B = BodyOf(Machines, Joint.BodyB);
		if (!A || !B) { continue; }
		const auto Record = Plan.Records.find(Joint.Uid);
		if (Record == Plan.Records.end()) { continue; }
		const IW::PartRecord& R = Record->second;
		const FVector Axis = IWConv::ToUEDir(Joint.Axis).GetSafeNormal();
		const FVector Across = IWConv::ToUEDir(Joint.Across).GetSafeNormal();
		if (Joint.Kind == "hinge")
		{
			FTurner T;
			T.Uid = Joint.Uid;
			T.Role = UTF8_TO_TCHAR(Joint.Role.c_str());
			T.A = Joint.BodyA;
			T.B = Joint.BodyB;
			T.Axis = A->GetComponentQuat().UnrotateVector(Axis);
			T.Across = A->GetComponentQuat().UnrotateVector(Across);
			T.MaxTorque = (float)IW::Settings::Num(R.Props, "max_torque", T.Role == TEXT("clutch") || T.Role == TEXT("brake") ? 200.0 : 100.0);
			const double Rpm = IW::Settings::Num(R.Props, "max_speed", 600.0);
			const double Acc = IW::Settings::Num(R.Props, "acceleration", 600.0);
			T.TopSpin = (float)(Rpm * IW::kTau / 60.0);
			T.Accel = (float)(Acc * IW::kTau / 60.0);
			T.ServoSpeed = (float)IW::DegToRad(IW::Settings::Num(R.Props, "speed", 90.0));
			T.ServoEase = (float)IW::DegToRad(IW::Settings::Num(R.Props, "easing", 360.0));
			T.DefaultRad = (float)IW::DegToRad(IW::Settings::Num(R.Props, "default_angle", 0.0));
			T.PositiveRad = (float)IW::DegToRad(IW::Settings::Num(R.Props, "positive_angle", 90.0));
			T.NegativeRad = (float)IW::DegToRad(IW::Settings::Num(R.Props, "negative_angle", -90.0));
			T.Friction = (float)IW::Settings::Num(R.Props, "friction", 0.0);
			T.bLimited = IW::Settings::Flag(R.Props, "limited", false);
			T.MinRad = (float)IW::DegToRad(IW::Settings::Num(R.Props, "min_angle", -90.0));
			T.MaxRad = (float)IW::DegToRad(IW::Settings::Num(R.Props, "max_angle", 90.0));
			T.bSpinFree = IW::Settings::Text(R.Props, "when_idle", "Hold still") == "Spin freely";
			T.bHoldAngle = IW::Settings::Text(R.Props, "when_idle", "Return to default angle") == "Hold position";
			T.bEngaged = IW::Settings::Flag(R.Props, "engaged", true);
			T.Speed = PortFrom(R.Links, "speed");
			T.Counter = PortFrom(R.Links, "counterclockwise");
			T.Clock = PortFrom(R.Links, "clockwise");
			T.GoPos = PortFrom(R.Links, "go_positive");
			T.GoNeg = PortFrom(R.Links, "go_negative");
			T.AngleIn = PortFrom(R.Links, "angle");
			T.Engage = PortFrom(R.Links, "engage");
			T.Amount = PortFrom(R.Links, "amount");
			T.Brake = PortFrom(R.Links, "brake");
			State->Turners.Add(T);
			Drive->Driven.AddUnique(Joint.BodyA);
			Drive->Driven.AddUnique(Joint.BodyB);
		}
		else if (Joint.Kind == "slide" && (Joint.Role == "piston" || Joint.Role == "spring" || Joint.Role == "solenoid"))
		{
			FSlider S;
			S.Uid = Joint.Uid;
			S.Role = UTF8_TO_TCHAR(Joint.Role.c_str());
			S.A = Joint.BodyA;
			S.B = Joint.BodyB;
			S.Axis = A->GetComponentQuat().UnrotateVector(Axis);
			const IW::Vec3 CentreA = Plan.Bodies[(size_t)Joint.BodyA].Centre;
			const IW::Vec3 CentreB = Plan.Bodies[(size_t)Joint.BodyB].Centre;
			S.AnchorA = IWConv::ToUE(Joint.Pivot - CentreA);
			S.AnchorB = IWConv::ToUE(Joint.Pivot - CentreB);
			S.Longest = (float)(IW::Settings::Num(R.Props, Joint.Role == "solenoid" ? "stroke" : "max_length", 1.0) * IW::Units::Cell);
			S.Start = (float)FMath::Clamp(IW::Settings::Num(R.Props, "current_length", 0.0) * IW::Units::Cell, 0.0, (double)S.Longest);
			S.Force = (float)IW::Settings::Num(R.Props, Joint.Role == "solenoid" ? "force" : "max_force", Joint.Role == "solenoid" ? 500.0 : 1000.0);
			S.Speed = (float)IW::Settings::Num(R.Props, "speed", 0.5);
			S.Easing = (float)IW::Settings::Num(R.Props, "easing", 2.0);
			S.Built = (float)IW::Units::ToMetres(R.Size).Y;
			S.Rest = (float)(IW::Settings::Num(R.Props, "rest_length", 1.0) * IW::Units::Cell);
			S.Stiffness = (float)IW::Settings::Num(R.Props, "stiffness", 1000.0);
			S.Damping = (float)IW::Settings::Num(R.Props, "damping", 10.0);
			S.bHold = IW::Settings::Text(R.Props, "when_idle", "Hold position") == "Hold position";
			S.Extend = PortFrom(R.Links, "extend");
			S.Length = PortFrom(R.Links, "length");
			S.On = PortFrom(R.Links, "on");
			State->Sliders.Add(S);
			Drive->Driven.AddUnique(Joint.BodyA);
			Drive->Driven.AddUnique(Joint.BodyB);
		}
	}

	for (const auto& Pair : Plan.Records)
	{
		const IW::PartRecord& R = Pair.second;
		if (R.Type != "gear" && R.Type != "bevel_gear" && R.Type != "pulley") { continue; }
		const int Piece = Pair.first * IW::PiecesPerPart;
		const auto BodyIndex = Plan.BodyOfPiece.find(Piece);
		if (BodyIndex == Plan.BodyOfPiece.end()) { continue; }
		UPrimitiveComponent* Body = BodyOf(Machines, BodyIndex->second);
		if (!Body) { continue; }
		FGear G;
		G.Uid = Pair.first;
		G.Type = UTF8_TO_TCHAR(R.Type.c_str());
		G.Body = BodyIndex->second;
		G.AxisM = R.Rot.Col[1];
		G.CentreM = IW::Units::ToMetres(R.Pos);
		G.Axis = Body->GetComponentQuat().UnrotateVector(IWConv::ToUEDir(G.AxisM).GetSafeNormal());
		G.Centre = Body->GetComponentQuat().UnrotateVector(IWConv::ToUE(G.CentreM) - Body->GetComponentLocation());
		const IW::Vec3 Size = IW::Units::ToMetres(R.Size);
		G.Radius = (float)(0.5 * std::max(Size.X, Size.Z));
		G.Teeth = (float)FMath::Clamp(IW::Settings::Num(R.Props, "teeth", 12.0), 4.0, 400.0);
		State->Gears.Add(G);
	}
	for (int32 First = 0; First < State->Gears.Num(); ++First)
	{
		for (int32 Second = First + 1; Second < State->Gears.Num(); ++Second)
		{
			const FGear& A = State->Gears[First];
			const FGear& B = State->Gears[Second];
			if (A.Body == B.Body) { continue; }
			const IW::Vec3 Between = B.CentreM - A.CentreM;
			const double Lined = A.AxisM.Dot(B.AxisM);
			bool bMeshed = false;
			if (A.Type == TEXT("gear") && B.Type == TEXT("gear") && std::fabs(Lined) > 0.99)
			{
				const double Gap = Between.Length() - (A.Radius + B.Radius);
				if (std::fabs(Gap) <= 0.12 * (A.Radius + B.Radius) + 0.01)
				{
					const IW::Vec3 Point = A.CentreM + Between * (A.Radius / (A.Radius + B.Radius));
					const IW::Vec3 SweepA = A.AxisM.Cross(Point - A.CentreM);
					if (SweepA.Length() < 0.0001) { continue; }
					const double SweepB = B.AxisM.Cross(Point - B.CentreM).Dot(SweepA.Normalized());
					if (std::fabs(SweepB) < 0.0001) { continue; }
					State->Meshes.Add({A.Uid, B.Uid, A.Teeth, B.Teeth, (float)IW::Sign(SweepB)});
					bMeshed = true;
				}
			}
			else if (A.Type == TEXT("bevel_gear") && B.Type == TEXT("bevel_gear") && std::fabs(Lined) < 0.01
				&& Between.Length() <= (A.Radius + B.Radius) * 1.05 + 0.01)
			{
				const IW::Vec3 Point = (A.CentreM + B.CentreM) * 0.5;
				const IW::Vec3 SweepA = A.AxisM.Cross(Point - A.CentreM);
				if (SweepA.Length() < 0.0001) { continue; }
				const double SweepB = B.AxisM.Cross(Point - B.CentreM).Dot(SweepA.Normalized());
				if (std::fabs(SweepB) < 0.0001) { continue; }
				State->Meshes.Add({A.Uid, B.Uid, A.Teeth, B.Teeth, (float)IW::Sign(SweepB)});
				bMeshed = true;
			}
			if (bMeshed)
			{
				Drive->Driven.AddUnique(A.Body);
				Drive->Driven.AddUnique(B.Body);
			}
		}
	}

	// Hand the state to Chaos so it steps at 240 Hz. If there is no solver,
	// or the console variable says so, keep it here and step once per frame.
	UWorld* World = Drive->World.Get();
	FPhysScene* Scene = World ? World->GetPhysicsScene() : nullptr;
	auto* Solver = Scene ? Scene->GetSolver() : nullptr;
	if (Solver && CVarIWDriveOnPhysicsStep.GetValueOnGameThread() != 0)
	{
		Drive->Sim = Solver->CreateAndRegisterSimCallbackObject_External<FIWDriveSim>();
	}
	if (Drive->Sim)
	{
		// Spawning runs before this frame's physics step, so the callback has
		// not run yet and this hand-over does not race it.
		Drive->Sim->State = MoveTemp(*State);
		Drive->Sim->Proxies = MoveTemp(Proxies);
		Drive->Sim->Moving = MoveTemp(Moving);
	}
	else
	{
		Drive->Local = MoveTemp(State);
	}
	return Drive;
}

void IWDriveTick(FIWDrive* Drive, float DeltaSeconds, int32 OccupiedSeat, APlayerController* Player)
{
	if (!Drive) { return; }
	const bool bSeated = OccupiedSeat != 0;
	for (auto& Pair : Drive->Keys)
	{
		FInputState& Key = Pair.Value;
		const bool bDown = bSeated && KeyDown(Player, Key.Key);
		const bool bSecond = bSeated && KeyDown(Player, Key.Second);
		bool bPressed = bDown;
		if (Key.bToggle)
		{
			if (bDown && !Key.bWas) { Key.bLatched = !Key.bLatched; }
			bPressed = Key.bLatched;
		}
		else if (Key.bPulse) { bPressed = bDown && !Key.bWas; }
		Key.bWas = bDown;
		Key.Pressed = bPressed ? 1.0f : 0.0f;
		Key.Value = Key.bTwo ? (bDown ? 1.0f : 0.0f) - (bSecond ? 1.0f : 0.0f) : Key.Pressed;
	}

	// A sleeping body ignores forces, so keep every pushed body awake.
	for (const int32 Index : Drive->Driven)
	{
		if (!Drive->Bodies.IsValidIndex(Index)) { continue; }
		UPrimitiveComponent* Body = Drive->Bodies[Index].Get();
		if (Body && Body->IsSimulatingPhysics() && !Body->IsAnyRigidBodyAwake()) { Body->WakeAllRigidBodies(); }
	}

	if (Drive->Sim)
	{
		if (FIWDriveInput* In = Drive->Sim->GetProducerInputData_External())
		{
			In->Occupied = OccupiedSeat;
			for (const auto& Pair : Drive->Keys)
			{
				FIWInputValue Value;
				Value.Pressed = Pair.Value.Pressed;
				Value.Value = Pair.Value.Value;
				In->Uids.Add(Pair.Key);
				In->Values.Add(Value);
			}
		}
		return;
	}

	if (FDriveState* State = Drive->Local.Get())
	{
		State->Occupied = OccupiedSeat;
		for (const auto& Pair : Drive->Keys)
		{
			FIWInputValue& Value = State->Inputs.FindOrAdd(Pair.Key);
			Value.Pressed = Pair.Value.Pressed;
			Value.Value = Pair.Value.Value;
		}
		FComponentIO IO(Drive->Bodies);
		State->Step(IO, FMath::Clamp(DeltaSeconds, 0.0001f, 0.05f));
	}
}

void IWDriveStop(FIWDrive*& Drive)
{
	if (!Drive) { return; }
	if (Drive->Sim)
	{
		UWorld* World = Drive->World.Get();
		FPhysScene* Scene = World ? World->GetPhysicsScene() : nullptr;
		auto* Solver = Scene ? Scene->GetSolver() : nullptr;
		if (Solver)
		{
			// Chaos frees the callback on the physics thread, before it would
			// run again, so the bodies can be destroyed right after this.
			Solver->UnregisterAndFreeSimCallbackObject_External(Drive->Sim);
		}
		Drive->Sim = nullptr;
	}
	delete Drive;
	Drive = nullptr;
}
