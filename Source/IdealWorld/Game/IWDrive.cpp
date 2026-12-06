#include "IWDrive.h"

#include "IWConv.h"
#include "IWMachineActor.h"
#include "IWParts.h"
#include "ProceduralMeshComponent.h"
#include "IWSpawnPlan.h"
#include "IWUnits.h"

#include "GameFramework/PlayerController.h"

#include <algorithm>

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

	struct FTurner
	{
		int32 Uid = 0;
		FName Role;
		TWeakObjectPtr<UPrimitiveComponent> A;
		TWeakObjectPtr<UPrimitiveComponent> B;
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
		TWeakObjectPtr<UPrimitiveComponent> A;
		TWeakObjectPtr<UPrimitiveComponent> B;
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
		TWeakObjectPtr<UPrimitiveComponent> Body;
		TWeakObjectPtr<UPrimitiveComponent> Carrier;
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

	void Wake(UPrimitiveComponent* Body)
	{
		if (Body && Body->IsSimulatingPhysics()) { Body->WakeAllRigidBodies(); }
	}

	double InvSpin(UPrimitiveComponent* Body, const FVector& Axis)
	{
		if (!Body || !Body->IsSimulatingPhysics()) { return 0.0; }
		const FVector Local = Body->GetComponentQuat().UnrotateVector(Axis);
		const FVector Tensor = Body->GetInertiaTensor();
		const double Cm2 = Tensor.X * Local.X * Local.X + Tensor.Y * Local.Y * Local.Y + Tensor.Z * Local.Z * Local.Z;
		const double Si = Cm2 / 10000.0;
		return Si > 1e-8 ? 1.0 / Si : 0.0;
	}

	void MatchSpin(UPrimitiveComponent* A, UPrimitiveComponent* B, const FVector& Axis, float Current, float Wanted, float MaxTorque, float Dt)
	{
		const double Give = InvSpin(A, Axis) + InvSpin(B, Axis);
		if (Give <= 0.0 || Dt <= 0.0f) { return; }
		double Impulse = ((double)Wanted - (double)Current) / Give;
		const double Limit = (double)MaxTorque * (double)Dt;
		Impulse = FMath::Clamp(Impulse, -Limit, Limit);
		if (FMath::Abs(Impulse) < 1e-8) { return; }
		const FVector Kick = Axis * (float)(Impulse * 10000.0);
		if (A && A->IsSimulatingPhysics()) { A->AddAngularImpulseInRadians(-Kick, NAME_None, false); Wake(A); }
		if (B && B->IsSimulatingPhysics()) { B->AddAngularImpulseInRadians(Kick, NAME_None, false); Wake(B); }
	}

	void MatchSlide(UPrimitiveComponent* A, UPrimitiveComponent* B, const FVector& Axis, float Current, float Wanted, float MaxForce, float Dt)
	{
		double Give = 0.0;
		if (A && A->IsSimulatingPhysics()) { Give += 1.0 / FMath::Max(A->GetMass(), 0.05f); }
		if (B && B->IsSimulatingPhysics()) { Give += 1.0 / FMath::Max(B->GetMass(), 0.05f); }
		if (Give <= 0.0 || Dt <= 0.0f) { return; }
		double Impulse = ((double)Wanted - (double)Current) / Give;
		const double Limit = (double)MaxForce * (double)Dt;
		Impulse = FMath::Clamp(Impulse, -Limit, Limit);
		const FVector Kick = Axis * (float)(Impulse * 100.0);
		if (A && A->IsSimulatingPhysics()) { A->AddImpulse(-Kick, NAME_None, false); Wake(A); }
		if (B && B->IsSimulatingPhysics()) { B->AddImpulse(Kick, NAME_None, false); Wake(B); }
	}

	float Ease(float& Setpoint, float& Rate, float Target, float Top, float Easing, float Dt)
	{
		const float Error = Target - Setpoint;
		float Approach = Top;
		if (Easing > 0.0f) { Approach = FMath::Min(Top, FMath::Sqrt(2.0f * Easing * FMath::Abs(Error))); }
		const float WantedRate = (Easing > 0.0f ? FMath::Sign(Error) : FMath::Sign(Error)) * Approach;
		Rate = FMath::FInterpConstantTo(Rate, Easing > 0.0f ? FMath::Sign(Error) * Approach : WantedRate, Dt, Easing > 0.0f ? Easing : 1e8f);
		if (FMath::Abs(Error) <= FMath::Abs(Rate) * Dt)
		{
			Setpoint = Target;
			Rate = 0.0f;
			return 0.0f;
		}
		Setpoint += Rate * Dt;
		return Rate;
	}
}

struct FIWDrive
{
	TMap<int32, FInputState> Inputs;
	TArray<FTurner> Turners;
	TArray<FSlider> Sliders;
	TArray<FGear> Gears;
	TArray<FMesh> Meshes;
	TMap<int32, float> SeatOccupied;
	TMap<int32, TMap<FName, float>> Out;
	int32 Occupied = 0;

	float Read(const FPort& Port, float Unlinked) const
	{
		if (!Port.bLinked) { return Unlinked; }
		if (const FInputState* Input = Inputs.Find(Port.Uid))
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
};

FIWDrive* IWDriveStart(const IW::SpawnPlan& Plan, const TArray<TObjectPtr<AActor>>& Machines)
{
	FIWDrive* Drive = new FIWDrive();
	for (const auto& Pair : Plan.Records)
	{
		const IW::PartRecord& R = Pair.second;
		if (R.Type == "input_block")
		{
			FInputState State;
			State.Key = KeyFrom(IW::Settings::Text(R.Props, "key", "W"));
			State.Second = KeyFrom(IW::Settings::Text(R.Props, "second_key", "S"));
			const std::string Mode = IW::Settings::Text(R.Props, "mode", "Hold");
			const std::string Output = IW::Settings::Text(R.Props, "output", "Boolean");
			State.bToggle = Mode == "Toggle";
			State.bPulse = Mode == "Pulse";
			State.bTwo = Output != "Boolean";
			Drive->Inputs.Add(Pair.first, State);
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
			T.A = A;
			T.B = B;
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
			Drive->Turners.Add(T);
		}
		else if (Joint.Kind == "slide" && (Joint.Role == "piston" || Joint.Role == "spring" || Joint.Role == "solenoid"))
		{
			FSlider S;
			S.Uid = Joint.Uid;
			S.Role = UTF8_TO_TCHAR(Joint.Role.c_str());
			S.A = A;
			S.B = B;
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
			Drive->Sliders.Add(S);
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
		G.Body = Body;
		G.AxisM = R.Rot.Col[1];
		G.CentreM = IW::Units::ToMetres(R.Pos);
		G.Axis = Body->GetComponentQuat().UnrotateVector(IWConv::ToUEDir(G.AxisM).GetSafeNormal());
		G.Centre = Body->GetComponentQuat().UnrotateVector(IWConv::ToUE(G.CentreM) - Body->GetComponentLocation());
		const IW::Vec3 Size = IW::Units::ToMetres(R.Size);
		G.Radius = (float)(0.5 * std::max(Size.X, Size.Z));
		G.Teeth = (float)FMath::Clamp(IW::Settings::Num(R.Props, "teeth", 12.0), 4.0, 400.0);
		Drive->Gears.Add(G);
	}
	for (int32 First = 0; First < Drive->Gears.Num(); ++First)
	{
		for (int32 Second = First + 1; Second < Drive->Gears.Num(); ++Second)
		{
			const FGear& A = Drive->Gears[First];
			const FGear& B = Drive->Gears[Second];
			if (A.Body == B.Body) { continue; }
			const IW::Vec3 Between = B.CentreM - A.CentreM;
			const double Lined = A.AxisM.Dot(B.AxisM);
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
					Drive->Meshes.Add({A.Uid, B.Uid, A.Teeth, B.Teeth, (float)IW::Sign(SweepB)});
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
				Drive->Meshes.Add({A.Uid, B.Uid, A.Teeth, B.Teeth, (float)IW::Sign(SweepB)});
			}
		}
	}
	return Drive;
}

void IWDriveTick(FIWDrive* Drive, float DeltaSeconds, int32 OccupiedSeat, APlayerController* Player)
{
	if (!Drive) { return; }
	const float Dt = FMath::Clamp(DeltaSeconds, 0.0001f, 0.05f);
	Drive->Occupied = OccupiedSeat;
	const bool bSeated = OccupiedSeat != 0;
	for (auto& Pair : Drive->Inputs)
	{
		FInputState& State = Pair.Value;
		const bool bDown = bSeated && KeyDown(Player, State.Key);
		const bool bSecond = bSeated && KeyDown(Player, State.Second);
		bool bPressed = bDown;
		if (State.bToggle)
		{
			if (bDown && !State.bWas) { State.bLatched = !State.bLatched; }
			bPressed = State.bLatched;
		}
		else if (State.bPulse) { bPressed = bDown && !State.bWas; }
		State.bWas = bDown;
		State.Pressed = bPressed ? 1.0f : 0.0f;
		State.Value = State.bTwo ? (bDown ? 1.0f : 0.0f) - (bSecond ? 1.0f : 0.0f) : State.Pressed;
	}

	for (FTurner& T : Drive->Turners)
	{
		UPrimitiveComponent* A = T.A.Get();
		UPrimitiveComponent* B = T.B.Get();
		if (!A || !B) { continue; }
		const FVector Axis = A->GetComponentQuat().RotateVector(T.Axis).GetSafeNormal();
		const FVector From = A->GetComponentQuat().RotateVector(T.Across);
		const FVector To = B->GetComponentQuat().RotateVector(T.Across);
		const float Wrapped = FMath::Atan2(FVector::DotProduct(Axis, FVector::CrossProduct(From, To)), FVector::DotProduct(From, To));
		T.Angle += FMath::FindDeltaAngleRadians(T.Last, Wrapped);
		T.Last = Wrapped;
		const float Spin = FVector::DotProduct(B->GetPhysicsAngularVelocityInRadians() - A->GetPhysicsAngularVelocityInRadians(), Axis);
		float Wanted = 0.0f;
		float Torque = 0.0f;
		bool bOn = false;
		if (T.Role == TEXT("motor"))
		{
			float Command = FMath::Clamp(Drive->Read(T.Speed, 0.0f), -1.0f, 1.0f);
			if (Drive->Read(T.Counter, 0.0f) != 0.0f) { Command += 1.0f; }
			if (Drive->Read(T.Clock, 0.0f) != 0.0f) { Command -= 1.0f; }
			Command = FMath::Clamp(Command, -1.0f, 1.0f);
			if (Command == 0.0f && T.bSpinFree) { T.Rate = Spin; }
			else
			{
				T.Rate = FMath::FInterpConstantTo(T.Rate, Command * T.TopSpin, Dt, T.Accel);
				Wanted = T.Rate;
				Torque = T.MaxTorque;
				bOn = true;
			}
			Drive->Out.FindOrAdd(T.Uid).Add(TEXT("shaft_speed"), Spin * 60.0f / (float)IW::kTau);
		}
		else if (T.Role == TEXT("servo"))
		{
			const bool bPos = Drive->Read(T.GoPos, 0.0f) != 0.0f;
			const bool bNeg = Drive->Read(T.GoNeg, 0.0f) != 0.0f;
			float Target = T.DefaultRad;
			bool bCommand = true;
			if (bPos && !bNeg) { Target = T.PositiveRad; }
			else if (bNeg && !bPos) { Target = T.NegativeRad; }
			else if (T.AngleIn.bLinked) { Target = FMath::DegreesToRadians(Drive->Read(T.AngleIn, 0.0f)); }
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
			Drive->Out.FindOrAdd(T.Uid).Add(TEXT("angle"), FMath::RadiansToDegrees(T.Angle));
		}
		else if (T.Role == TEXT("clutch") || T.Role == TEXT("brake"))
		{
			float Share = 1.0f;
			bool bGrip = T.Role == TEXT("clutch") ? T.bEngaged : false;
			if (T.Role == TEXT("clutch") && T.Engage.bLinked) { bGrip = Drive->Read(T.Engage, 0.0f) != 0.0f; }
			if (T.Amount.bLinked)
			{
				Share = FMath::Clamp(Drive->Read(T.Amount, 0.0f), 0.0f, 1.0f);
				if (T.Role == TEXT("brake") || !T.Engage.bLinked) { bGrip = Share > 0.0f; }
			}
			if (T.Role == TEXT("brake") && Drive->Read(T.Brake, 0.0f) != 0.0f) { bGrip = true; }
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
		if (bOn) { MatchSpin(A, B, Axis, Spin, Wanted, Torque, Dt); }
	}

	for (FSlider& S : Drive->Sliders)
	{
		UPrimitiveComponent* A = S.A.Get();
		UPrimitiveComponent* B = S.B.Get();
		if (!A || !B) { continue; }
		const FVector Axis = A->GetComponentQuat().RotateVector(S.Axis).GetSafeNormal();
		const FVector PointA = A->GetComponentLocation() + A->GetComponentQuat().RotateVector(S.AnchorA);
		const FVector PointB = B->GetComponentLocation() + B->GetComponentQuat().RotateVector(S.AnchorB);
		const float OutM = FVector::DotProduct(PointB - PointA, Axis) / 100.0f;
		const FVector VelA = A->GetPhysicsLinearVelocityAtPoint(PointA);
		const FVector VelB = B->GetPhysicsLinearVelocityAtPoint(PointB);
		const float Moving = FVector::DotProduct(VelB - VelA, Axis) / 100.0f;
		if (S.Role == TEXT("spring"))
		{
			float Stiff = S.Stiffness;
			float Damp = S.Damping;
			double Loosen = 0.0;
			if (A->IsSimulatingPhysics()) { Loosen += 1.0 / A->GetMass(); }
			if (B->IsSimulatingPhysics()) { Loosen += 1.0 / B->GetMass(); }
			if (Loosen > 0.0)
			{
				const float Shared = (float)(1.0 / Loosen);
				Stiff = FMath::Min(Stiff, 0.25f * Shared / (Dt * Dt));
				Damp = FMath::Min(Damp, 0.5f * Shared / Dt);
				const float Length = S.Built + OutM;
				const float Force = Stiff * (S.Rest - Length) - Damp * Moving;
				const FVector Kick = Axis * Force * 100.0f;
				if (A->IsSimulatingPhysics()) { A->AddForceAtLocation(-Kick, PointA, NAME_None); }
				if (B->IsSimulatingPhysics()) { B->AddForceAtLocation(Kick, PointB, NAME_None); }
			}
			continue;
		}
		float Target = 0.0f;
		bool bCommand = false;
		if (S.Role == TEXT("piston"))
		{
			if (Drive->Read(S.Extend, 0.0f) != 0.0f)
			{
				Target = S.Longest - S.Start;
				bCommand = true;
			}
			else if (S.Length.bLinked)
			{
				Target = Drive->Read(S.Length, 0.0f) * (float)IW::Units::Cell - S.Start;
				bCommand = true;
			}
			else if (S.bHold) { Target = S.Hold; }
			Target = FMath::Clamp(Target, -S.Start, S.Longest - S.Start);
		}
		else if (Drive->Read(S.On, 0.0f) != 0.0f) { Target = S.Longest; }
		Ease(S.Setpoint, S.Rate, Target, S.Role == TEXT("piston") ? S.Speed : 2.0f, S.Role == TEXT("piston") ? S.Easing : 0.0f, Dt);
		if (bCommand) { S.Hold = S.Setpoint; }
		const float Wanted = S.Rate + 0.2f * (S.Setpoint - OutM) / Dt;
		MatchSlide(A, B, Axis, Moving, Wanted, S.Force, Dt);
	}

	for (const FMesh& Mesh : Drive->Meshes)
	{
		const FGear* A = nullptr;
		const FGear* B = nullptr;
		for (const FGear& Gear : Drive->Gears)
		{
			if (Gear.Uid == Mesh.A) { A = &Gear; }
			if (Gear.Uid == Mesh.B) { B = &Gear; }
		}
		if (!A || !B || !A->Body.IsValid() || !B->Body.IsValid()) { continue; }
		UPrimitiveComponent* BodyA = A->Body.Get();
		UPrimitiveComponent* BodyB = B->Body.Get();
		const FVector AxisA = BodyA->GetComponentQuat().RotateVector(A->Axis).GetSafeNormal();
		const FVector AxisB = BodyB->GetComponentQuat().RotateVector(B->Axis).GetSafeNormal();
		const float SpinA = FVector::DotProduct(BodyA->GetPhysicsAngularVelocityInRadians(), AxisA);
		const float SpinB = FVector::DotProduct(BodyB->GetPhysicsAngularVelocityInRadians(), AxisB);
		const float Slip = Mesh.WeightA * SpinA - Mesh.Sense * Mesh.WeightB * SpinB;
		const float Give = Mesh.WeightA * Mesh.WeightA * (float)InvSpin(BodyA, AxisA) + Mesh.WeightB * Mesh.WeightB * (float)InvSpin(BodyB, AxisB);
		if (Give <= 1e-8f || FMath::Abs(Slip) < 0.0001f) { continue; }
		const float Push = Slip / Give;
		if (BodyA->IsSimulatingPhysics())
		{
			BodyA->AddAngularImpulseInRadians(AxisA * (-Push * Mesh.WeightA * 10000.0f), NAME_None, false);
			Wake(BodyA);
		}
		if (BodyB->IsSimulatingPhysics())
		{
			BodyB->AddAngularImpulseInRadians(AxisB * (Mesh.Sense * Push * Mesh.WeightB * 10000.0f), NAME_None, false);
			Wake(BodyB);
		}
	}
}

void IWDriveStop(FIWDrive*& Drive)
{
	delete Drive;
	Drive = nullptr;
}
