#include "IWSession.h"

#include "IWSessionPrivate.h"
#include "IdealWorld.h"
#include "IWConv.h"
#include "IWMaterials.h"
#include "IWParts.h"
#include "IWSaveFormat.h"
#include "IWUnits.h"

#include "Components/LineBatchComponent.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include <algorithm>
#include <cmath>

double ScaleParamOf(const FSessionCore& Core, int Index, const IW::Box& Bounds);
IW::IVec3 PasteBaseOf(const FSessionCore& Core);

namespace
{
	const TCHAR* ToolName(int32 Tool)
	{
		switch (Tool)
		{
		case 2: return TEXT("Delete");
		case 3: return TEXT("Config");
		case 4: return TEXT("Transform");
		case 5: return TEXT("Paint");
		case 6: return TEXT("Scale");
		default: return TEXT("Place");
		}
	}

	void DrawEdge(ULineBatchComponent* Lines, const IW::Vec3& A, const IW::Vec3& B, const FLinearColor& Color)
	{
		if (Lines) { Lines->DrawLine(IWConv::ToUE(A), IWConv::ToUE(B), Color, SDPG_World, 2.5f, 0.0f); }
	}

	void DrawBox(ULineBatchComponent* Lines, const IW::Box& Bounds, const FLinearColor& Color)
	{
		const IW::Vec3 P = Bounds.Position;
		const IW::Vec3 S = Bounds.Size;
		const IW::Vec3 C000 = P;
		const IW::Vec3 C100 = P + IW::Vec3(S.X, 0, 0);
		const IW::Vec3 C010 = P + IW::Vec3(0, S.Y, 0);
		const IW::Vec3 C001 = P + IW::Vec3(0, 0, S.Z);
		const IW::Vec3 C110 = P + IW::Vec3(S.X, S.Y, 0);
		const IW::Vec3 C101 = P + IW::Vec3(S.X, 0, S.Z);
		const IW::Vec3 C011 = P + IW::Vec3(0, S.Y, S.Z);
		const IW::Vec3 C111 = P + S;
		DrawEdge(Lines, C000, C100, Color);
		DrawEdge(Lines, C100, C110, Color);
		DrawEdge(Lines, C110, C010, Color);
		DrawEdge(Lines, C010, C000, Color);
		DrawEdge(Lines, C001, C101, Color);
		DrawEdge(Lines, C101, C111, Color);
		DrawEdge(Lines, C111, C011, Color);
		DrawEdge(Lines, C011, C001, Color);
		DrawEdge(Lines, C000, C001, Color);
		DrawEdge(Lines, C100, C101, Color);
		DrawEdge(Lines, C010, C011, Color);
		DrawEdge(Lines, C110, C111, Color);
	}

	IW::IVec3 CeilVec(const IW::Vec3& V)
	{
		return IW::IVec3((int)std::ceil(V.X), (int)std::ceil(V.Y), (int)std::ceil(V.Z));
	}

	void GrowClip(FSessionCore& Core)
	{
		Core.ClipLow = IW::Vec3(1e9, 1e9, 1e9);
		Core.ClipHigh = IW::Vec3(-1e9, -1e9, -1e9);
		for (const IW::PartRecord& R : Core.Clipboard)
		{
			const IW::Vec3 Half = IW::Records::HalfExtentUnits(R);
			const IW::Vec3 Mid = R.Pos.ToVec();
			Core.ClipLow = Core.ClipLow.Min(Mid - Half);
			Core.ClipHigh = Core.ClipHigh.Max(Mid + Half);
		}
	}
}

void AIWSession::SetPointer(bool bDown, bool bShift, bool bAlt)
{
	if (!Core) { return; }
	Core->bPointer = bDown;
	Core->bShift = bShift;
	Core->bAlt = bAlt;
}

void AIWSession::ForceTool(int32 NewTool)
{
	Tool = FMath::Clamp(NewTool, 0, 6);
	if (Core)
	{
		Core->bScaling = false;
		Core->LinkInput.clear();
		Core->LinkSource = 0;
	}
	GhostKey.Reset();
	++EditSerial;
	Say(Tool == 0 ? TEXT("Tool put away.") : FString::Printf(TEXT("Tool: %s."), ToolName(Tool)));
}

void AIWSession::SetTool(int32 NewTool)
{
	if (NewTool == Tool) { ForceTool(0); return; }
	ForceTool(NewTool);
}

void AIWSession::PrimaryUse()
{
	if (bSpawned || !Core) { return; }
	if (Tool == 0 && !Core->bPasteArmed)
	{
		Say(TEXT("No tool is on. Press 1 to place."));
		return;
	}
	if (Core->bPasteArmed)
	{
		Paste(false);
		return;
	}
	if (Tool == 2)
	{
		DeleteHover();
		return;
	}
	if (Tool == 5)
	{
		if (Core->LastAim.HitUid == 0) { return; }
		if (Core->bAlt)
		{
			const IW::PartRecord Hit = Core->Model.Get(Core->LastAim.HitUid);
			SelectMaterialId(UTF8_TO_TCHAR(Hit.Material.c_str()));
			Core->Brush = Hit.PartColor;
			Say(TEXT("Picked up that part's material."));
			return;
		}
		const std::string Material = IW::Materials::All()[(size_t)MaterialIndex].Id;
		Core->Model.Paint(Core->LastAim.HitUid, Material, Core->Brush);
		Say(TEXT("Painted."));
		return;
	}
	if (Tool == 6)
	{
		if (BeginScale()) { return; }
	}
	if (Tool == 3 || Tool == 4 || Tool == 6)
	{
		if (Tool == 3 && !Core->LinkInput.empty())
		{
			PickLink();
			return;
		}
		const int Hit = Core->LastAim.HitUid;
		if (Hit == 0) { Core->Selection.clear(); }
		else if (Core->bShift && Tool != 3)
		{
			const auto Found = std::find(Core->Selection.begin(), Core->Selection.end(), Hit);
			if (Found == Core->Selection.end()) { Core->Selection.push_back(Hit); }
			else { Core->Selection.erase(Found); }
		}
		else { Core->Selection = {Hit}; }
		++EditSerial;
		Say(Core->Selection.empty() ? TEXT("Selection cleared.")
			: FString::Printf(TEXT("Selected %d part(s)."), (int)Core->Selection.size()));
		return;
	}
	PlaceAtCursor();
}

void AIWSession::PrimaryRelease()
{
	if (!Core || !Core->bScaling) { return; }
	const bool bOk = Core->ScaleProblem.empty() && Core->ScaleDelta != 0;
	const std::map<int, IW::PartRecord> Updates = Core->ScalePreview;
	const std::string Problem = Core->ScaleProblem;
	Core->bScaling = false;
	Core->ScalePreview.clear();
	if (bOk)
	{
		const std::string Failed = Core->Model.UpdateParts(Updates);
		Say(Failed.empty() ? TEXT("Scaled.") : UTF8_TO_TCHAR(Failed.c_str()));
	}
	else if (!Problem.empty()) { Say(UTF8_TO_TCHAR(Problem.c_str())); }
	++EditSerial;
}

bool AIWSession::BeginScale()
{
	if (Core->Selection.empty()) { return false; }
	IW::Box Bounds;
	bool bFirst = true;
	for (int Uid : Core->Selection)
	{
		if (!Core->Model.HasPart(Uid)) { continue; }
		const IW::Box Part = IW::Records::BoundsOf(Core->Model.Get(Uid));
		Bounds = bFirst ? Part : Bounds.Merge(Part);
		bFirst = false;
	}
	if (bFirst) { return false; }
	const double Longest = std::max(Bounds.Size.X, std::max(Bounds.Size.Y, Bounds.Size.Z));
	const double Handle = std::max(0.06, std::min(0.8, Longest * 0.08));
	int Best = -1;
	double BestAlong = 1e9;
	for (int Index = 0; Index < 6; ++Index)
	{
		const int Axis = Index / 2;
		const int Out = (Index % 2 == 1) ? 1 : -1;
		IW::Vec3 Point = Bounds.Center();
		Point[Axis] = (Out > 0 ? Bounds.End()[Axis] : Bounds.Position[Axis]) + Out * Handle * 1.2;
		const double Along = (Point - Core->CamOrigin).Dot(Core->CamDir);
		if (Along <= 0.0) { continue; }
		const double Miss = (Core->CamOrigin + Core->CamDir * Along - Point).Length();
		if (Miss < Handle * 1.1 && Along < BestAlong)
		{
			Best = Index;
			BestAlong = Along;
		}
	}
	if (Best < 0) { return false; }
	Core->bScaling = true;
	Core->ScaleHandle = Best;
	Core->ScaleBounds = Bounds;
	Core->ScaleStart.clear();
	for (int Uid : Core->Selection)
	{
		if (Core->Model.HasPart(Uid)) { Core->ScaleStart[Uid] = Core->Model.Get(Uid); }
	}
	Core->ScaleStartParam = ScaleParamOf(*Core, Best, Bounds);
	Core->ScaleDelta = 0;
	Core->ScaleProblem.clear();
	Core->ScalePreview = Core->ScaleStart;
	Say(TEXT("Pull the handle. Shift snaps to a whole cell. Alt grows both sides."));
	return true;
}

double ScaleParamOf(const FSessionCore& Core, int Index, const IW::Box& Bounds)
{
	const int Axis = Index / 2;
	const int Out = (Index % 2 == 1) ? 1 : -1;
	const double Longest = std::max(Bounds.Size.X, std::max(Bounds.Size.Y, Bounds.Size.Z));
	const double Handle = std::max(0.06, std::min(0.8, Longest * 0.08));
	IW::Vec3 Point = Bounds.Center();
	Point[Axis] = (Out > 0 ? Bounds.End()[Axis] : Bounds.Position[Axis]) + Out * Handle * 1.2;
	IW::Vec3 Line(0, 0, 0);
	Line[Axis] = 1.0;
	const IW::Vec3 W = Point - Core.CamOrigin;
	const double B = Line.Dot(Core.CamDir);
	const double D = Line.Dot(W);
	const double E = Core.CamDir.Dot(W);
	const double Den = 1.0 - B * B;
	if (Den < 0.0001) { return 0.0; }
	return (B * E - D) / Den;
}

void AIWSession::UpdateScale()
{
	if (!Core->bScaling) { return; }
	const int Index = Core->ScaleHandle;
	const int Axis = Index / 2;
	const int Out = (Index % 2 == 1) ? 1 : -1;
	const double Moved = (ScaleParamOf(*Core, Index, Core->ScaleBounds) - Core->ScaleStartParam) * Out;
	const int Step = Core->bShift ? IW::Units::UnitsPerCell : 2;
	const int Delta = (int)std::lround(Moved / IW::Units::Unit / Step) * Step;
	Core->ScaleDelta = Delta;
	const bool bBoth = Core->bAlt;
	const double LengthUnits = Core->ScaleBounds.Size[Axis] / IW::Units::Unit;
	const double Grow = (double)Delta * (bBoth ? 2.0 : 1.0);
	const double NewLength = std::max(LengthUnits + Grow, 1.0);
	const double Factor = NewLength / std::max(LengthUnits, 0.001);
	const double Fixed = bBoth ? (Core->ScaleBounds.Center()[Axis] / IW::Units::Unit)
		: ((Out > 0 ? Core->ScaleBounds.Position[Axis] : Core->ScaleBounds.End()[Axis]) / IW::Units::Unit);
	Core->ScalePreview.clear();
	Core->ScaleProblem.clear();
	for (const auto& Pair : Core->ScaleStart)
	{
		IW::PartRecord R = Pair.second;
		const IW::Basis& Rot = R.Rot;
		int Own = 0;
		for (int K = 0; K < 3; ++K)
		{
			if (std::fabs(Rot.Col[K][Axis]) > 0.5) { Own = K; }
		}
		const int Old = R.Size[Own];
		int NewSize = (int)std::lround((double)Old * Factor);
		if (Core->ScaleStart.size() == 1) { NewSize = Old + (int)Grow; }
		R.Size[Own] = IW::ClampInt(NewSize, 1, IW::GridSize::MaxSizeUnits);
		const IW::Vec3 HalfBefore = IW::Records::HalfExtentUnits(Pair.second);
		const IW::Vec3 HalfAfter = IW::Records::HalfExtentUnits(R);
		if (Core->ScaleStart.size() == 1 && !bBoth)
		{
			const double Face = (double)R.Pos[Axis] - (double)Out * HalfBefore[Axis];
			R.Pos[Axis] = (int)std::lround(Face + (double)Out * HalfAfter[Axis]);
		}
		else
		{
			R.Pos[Axis] = (int)std::lround(Fixed + ((double)Pair.second.Pos[Axis] - Fixed) * Factor);
		}
		Core->ScalePreview[Pair.first] = R;
		if (Core->ScaleProblem.empty())
		{
			std::vector<int> Ignore;
			for (const auto& Other : Core->ScaleStart) { Ignore.push_back(Other.first); }
			Core->ScaleProblem = Core->Model.CanPlace(R, Ignore);
		}
	}
}

void AIWSession::DrawEdit()
{
	if (!Core || !Marker || bSpawned) { return; }
	const FLinearColor Selected(0.95f, 0.85f, 0.2f);
	const FLinearColor Bad(0.95f, 0.35f, 0.25f);
	if (Core->bScaling)
	{
		for (const auto& Pair : Core->ScalePreview)
		{
			DrawBox(Marker, IW::Records::BoundsOf(Pair.second), Core->ScaleProblem.empty() ? Selected : Bad);
		}
		return;
	}
	for (int Uid : Core->Selection)
	{
		if (Core->Model.HasPart(Uid)) { DrawBox(Marker, IW::Records::BoundsOf(Core->Model.Get(Uid)), Selected); }
	}
	if (!Core->bPasteArmed || !bHaveAim) { return; }
	const IW::IVec3 Base = PasteBaseOf(*Core);
	for (const IW::PartRecord& Item : Core->Clipboard)
	{
		IW::PartRecord R = Item;
		R.Pos = Base + Item.Pos;
		DrawBox(Marker, IW::Records::BoundsOf(R), FLinearColor(0.4f, 0.85f, 1.0f));
	}
}

IW::IVec3 PasteBaseOf(const FSessionCore& Core)
{
	IW::IVec3 Base = IW::Records::CellCenterUnits(Core.LastAim.Cell);
	const int Axis = Core.LastAim.Axis;
	const double Surface = (double)Base[Axis] - Core.LastAim.FaceSign * IW::Units::HalfCellUnits;
	if (Core.LastAim.FaceSign > 0)
	{
		Base[Axis] = (int)std::ceil(Surface - Core.ClipLow[Axis] - 0.001);
	}
	else
	{
		Base[Axis] = (int)std::floor(Surface - Core.ClipHigh[Axis] + 0.001);
	}
	return Base;
}

void AIWSession::MoveSelectionAxis(int32 Axis, int32 Sign)
{
	if (bSpawned || !Core || Core->Selection.empty() || Tool != 4 || Axis < 0 || Axis > 2 || Sign == 0) { return; }
	IW::IVec3 Step;
	Step[Axis] = Sign * IW::Units::UnitsPerCell;
	std::map<int, IW::PartRecord> Updates;
	for (int Uid : Core->Selection)
	{
		if (!Core->Model.HasPart(Uid)) { continue; }
		IW::PartRecord R = Core->Model.Get(Uid);
		R.Pos = R.Pos + Step;
		Updates[Uid] = R;
	}
	const std::string Problem = Core->Model.UpdateParts(Updates);
	if (!Problem.empty()) { Say(UTF8_TO_TCHAR(Problem.c_str())); }
}

void AIWSession::SaveNamed(const FString& Name)
{
	if (bSpawned)
	{
		Say(TEXT("Go back to build before saving."));
		return;
	}
	const FString Clean = UTF8_TO_TCHAR(IW::SaveFormat::CleanName(TCHAR_TO_UTF8(*Name)).c_str());
	const FString Dir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Builds"));
	IFileManager::Get().MakeDirectory(*Dir, true);
	const FString Path = FPaths::Combine(Dir, Clean + TEXT(".json"));
	const std::string Body = IW::SaveFormat::SaveBuild(Core->Model, TCHAR_TO_UTF8(*Clean));
	TArray<uint8> Bytes;
	Bytes.Append(reinterpret_cast<const uint8*>(Body.data()), (int32)Body.size());
	if (!FFileHelper::SaveArrayToFile(Bytes, *Path))
	{
		Say(TEXT("Could not write that save."));
		return;
	}
	++EditSerial;
	Say(FString::Printf(TEXT("Saved %s."), *Clean));
}

void AIWSession::DeleteSaveFile(const FString& Path)
{
	if (IFileManager::Get().Delete(*Path))
	{
		++EditSerial;
		Say(TEXT("Deleted that save."));
	}
}

void AIWSession::Nudge(const FVector& CamForward, const FVector& CamRight, int32 Which)
{
	if (bSpawned || !Core || Core->Selection.empty() || Tool != 4) { return; }
	const IW::Vec3 Fwd = IWConv::FromUEDir(CamForward);
	const IW::Vec3 Right = IWConv::FromUEDir(CamRight);
	auto Ground = [](const IW::Vec3& D) {
		if (std::fabs(D.X) >= std::fabs(D.Z)) { return IW::IVec3(D.X >= 0.0 ? 1 : -1, 0, 0); }
		return IW::IVec3(0, 0, D.Z >= 0.0 ? 1 : -1);
	};
	IW::IVec3 Step;
	if (Which == 0) { Step = Ground(Fwd); }
	else if (Which == 1) { Step = Ground(Fwd * -1.0); }
	else if (Which == 2) { Step = Ground(Right); }
	else if (Which == 3) { Step = Ground(Right * -1.0); }
	else if (Which == 4) { Step = IW::IVec3(0, 1, 0); }
	else { Step = IW::IVec3(0, -1, 0); }
	Step = Step * IW::Units::UnitsPerCell;
	std::map<int, IW::PartRecord> Updates;
	for (int Uid : Core->Selection)
	{
		if (!Core->Model.HasPart(Uid)) { continue; }
		IW::PartRecord R = Core->Model.Get(Uid);
		R.Pos = R.Pos + Step;
		Updates[Uid] = R;
	}
	const std::string Problem = Core->Model.UpdateParts(Updates);
	if (!Problem.empty()) { Say(UTF8_TO_TCHAR(Problem.c_str())); }
}

void AIWSession::Turn(int32 Axis)
{
	if (bSpawned || !Core) { return; }
	const IW::Basis Quarter = IW::QuarterTurn(Axis);
	if (Tool == 4 && Core->bPasteArmed)
	{
		for (IW::PartRecord& R : Core->Clipboard)
		{
			R.Pos = IW::IVec3::FromRounded(Quarter * R.Pos.ToVec());
			R.Rot = (Quarter * R.Rot).Rounded();
		}
		GrowClip(*Core);
		Say(TEXT("Turned the copy."));
		return;
	}
	if (Tool == 4 && !Core->Selection.empty())
	{
		IW::IVec3 Pivot = Core->Model.Get(Core->Selection[0]).Pos;
		if (Core->Selection.size() > 1)
		{
			IW::Box Bounds;
			bool bFirst = true;
			for (int Uid : Core->Selection)
			{
				if (!Core->Model.HasPart(Uid)) { continue; }
				const IW::Box Part = IW::Records::BoundsOf(Core->Model.Get(Uid));
				Bounds = bFirst ? Part : Bounds.Merge(Part);
				bFirst = false;
			}
			Pivot = IW::Records::CellCenterUnits(IW::Records::PointToCell(Bounds.Center()));
		}
		std::map<int, IW::PartRecord> Updates;
		for (int Uid : Core->Selection)
		{
			if (!Core->Model.HasPart(Uid)) { continue; }
			IW::PartRecord R = Core->Model.Get(Uid);
			R.Pos = Pivot + IW::IVec3::FromRounded(Quarter * (R.Pos - Pivot).ToVec());
			R.Rot = (Quarter * R.Rot).Rounded();
			Updates[Uid] = R;
		}
		const std::string Problem = Core->Model.UpdateParts(Updates);
		Say(Problem.empty() ? TEXT("Turned the selection.") : UTF8_TO_TCHAR(Problem.c_str()));
		return;
	}
	if (Tool != 1) { return; }
	Core->PlaceRotation = (Quarter * Core->PlaceRotation).Rounded();
	GhostKey.Reset();
	const TCHAR* Name = Axis == 0 ? TEXT("X") : (Axis == 1 ? TEXT("Y") : TEXT("Z"));
	Say(FString::Printf(TEXT("Turned 90 degrees about %s."), Name));
}

void AIWSession::CopySelection()
{
	if (!Core || Core->Selection.empty())
	{
		Say(TEXT("Select something to copy first."));
		return;
	}
	const IW::PartRecord First = Core->Model.Get(Core->Selection[0]);
	Core->ClipAnchor = IW::Records::CellCenterUnits(IW::IVec3(
		First.Pos.X / IW::Units::UnitsPerCell, First.Pos.Y / IW::Units::UnitsPerCell, First.Pos.Z / IW::Units::UnitsPerCell));
	Core->Clipboard.clear();
	for (int Uid : Core->Selection)
	{
		if (!Core->Model.HasPart(Uid)) { continue; }
		IW::PartRecord R = Core->Model.Get(Uid);
		R.Pos = R.Pos - Core->ClipAnchor;
		R.CopiedFrom = Uid;
		Core->Clipboard.push_back(R);
	}
	GrowClip(*Core);
	Say(FString::Printf(TEXT("Copied %d part(s). Ctrl+V pastes where you point. Ctrl+Shift+V pastes in place."),
		(int)Core->Clipboard.size()));
}

void AIWSession::CutSelection()
{
	CopySelection();
	if (Core && !Core->Clipboard.empty()) { DeleteSelection(); }
}

void AIWSession::Paste(bool bInPlace)
{
	if (!Core || Core->Clipboard.empty())
	{
		Say(TEXT("Nothing copied yet."));
		return;
	}
	if (!bInPlace && !bHaveAim)
	{
		Say(TEXT("Point at a surface to paste onto."));
		return;
	}
	const IW::IVec3 Base = bInPlace ? Core->ClipAnchor : PasteBaseOf(*Core);
	std::vector<IW::PartRecord> Ready;
	for (const IW::PartRecord& Item : Core->Clipboard)
	{
		IW::PartRecord R = Item;
		R.Pos = Base + Item.Pos;
		const std::string Problem = Core->Model.CanPlace(R);
		if (!Problem.empty())
		{
			Say(FString::Printf(TEXT("Cannot paste here. %s"), UTF8_TO_TCHAR(Problem.c_str())));
			return;
		}
		Ready.push_back(R);
	}
	Core->Model.BeginBatch();
	std::map<int, int> NewOf;
	std::vector<int> Pasted;
	for (IW::PartRecord& R : Ready)
	{
		const int Original = R.CopiedFrom;
		R.CopiedFrom = 0;
		const int Uid = Core->Model.AddPart(R);
		if (Uid != 0)
		{
			Pasted.push_back(Uid);
			NewOf[Original] = Uid;
		}
	}
	for (int Uid : Pasted)
	{
		IW::PartRecord R = Core->Model.Get(Uid);
		bool bChanged = false;
		for (auto It = R.Links.begin(); It != R.Links.end();)
		{
			const auto Found = NewOf.find(It->second.Uid);
			if (Found != NewOf.end()) { It->second.Uid = Found->second; ++It; bChanged = true; }
			else if (!Core->Model.HasPart(It->second.Uid)) { It = R.Links.erase(It); bChanged = true; }
			else { ++It; }
		}
		if (bChanged) { Core->Model.SetLinks(Uid, R.Links); }
	}
	for (const FGrabLink& Link : Core->GrabLinks)
	{
		const auto Found = NewOf.find(Link.Source);
		if (!Core->Model.HasPart(Link.Listener) || Found == NewOf.end()) { continue; }
		IW::PartRecord R = Core->Model.Get(Link.Listener);
		R.Links[Link.Input] = IW::Link{Found->second, Link.Output};
		Core->Model.SetLinks(Link.Listener, R.Links);
	}
	Core->GrabLinks.clear();
	Core->Model.EndBatch();
	Core->bPasteArmed = false;
	Core->bGrabbed = false;
	Core->Selection = Pasted;
	++EditSerial;
	Say(bInPlace ? TEXT("Pasted in place. Arrow keys and Page Up / Page Down step it.")
		: FString::Printf(TEXT("Pasted %d part(s)."), (int)Pasted.size()));
}

void AIWSession::SelectAll()
{
	if (!Core || Tool != 4) { return; }
	Core->Selection = Core->Model.AllUids();
	++EditSerial;
	Say(FString::Printf(TEXT("Selected all %d part(s)."), (int)Core->Selection.size()));
}

void AIWSession::DeleteSelection()
{
	if (!Core || Core->Selection.empty()) { return; }
	const std::vector<int> Doomed = Core->Selection;
	Core->Selection.clear();
	Core->Model.RemoveParts(Doomed);
	++EditSerial;
	Say(TEXT("Deleted the selection."));
}

void AIWSession::Grab()
{
	if (!Core) { return; }
	if (Core->bGrabbed)
	{
		CancelGrab();
		return;
	}
	if (Tool != 4 && Tool != 6)
	{
		Say(TEXT("Select parts with the Transform tool (4), then press G."));
		return;
	}
	if (Core->Selection.empty())
	{
		Say(TEXT("Select what to grab first."));
		return;
	}
	Core->GrabLinks.clear();
	for (int Other : Core->Model.AllUids())
	{
		if (std::find(Core->Selection.begin(), Core->Selection.end(), Other) != Core->Selection.end()) { continue; }
		const IW::PartRecord R = Core->Model.Get(Other);
		for (const auto& Link : R.Links)
		{
			if (std::find(Core->Selection.begin(), Core->Selection.end(), Link.second.Uid) != Core->Selection.end())
			{
				Core->GrabLinks.push_back({Other, Link.first, Link.second.Uid, Link.second.Output});
			}
		}
	}
	CopySelection();
	Core->bGrabbed = true;
	DeleteSelection();
	Core->bPasteArmed = true;
	Tool = 4;
	Say(TEXT("Carrying the selection. Click where it goes. Esc or G puts it back."));
}

bool AIWSession::ConsumeEscape()
{
	if (bSavesOpen) { ToggleSaves(); return true; }
	if (bModulesOpen) { ToggleModules(); return true; }
	if (Core && Core->bGrabbed) { CancelGrab(); return true; }
	if (Core && Core->bPasteArmed)
	{
		Core->bPasteArmed = false;
		Say(TEXT("Paste cancelled."));
		return true;
	}
	return false;
}

void AIWSession::CancelGrab()
{
	if (!Core || !Core->bGrabbed)
	{
		Core->bPasteArmed = false;
		Core->LinkInput.clear();
		bSavesOpen = false;
		bModulesOpen = false;
		++EditSerial;
		return;
	}
	Core->bGrabbed = false;
	Core->bPasteArmed = false;
	Core->GrabLinks.clear();
	Core->Model.Undo();
	++EditSerial;
	Say(TEXT("Put back."));
}

int32 AIWSession::SelectedUid() const
{
	if (!Core || Core->Selection.empty() || !Core->Model.HasPart(Core->Selection[0])) { return 0; }
	return Core->Selection[0];
}

int32 AIWSession::SelectedCount() const
{
	if (!Core) { return 0; }
	int32 Count = 0;
	for (int Uid : Core->Selection)
	{
		if (Core->Model.HasPart(Uid)) { ++Count; }
	}
	return Count;
}

FString AIWSession::SelectedTitle() const
{
	const int Uid = SelectedUid();
	if (Uid == 0) { return TEXT("Click a part"); }
	const IW::PartRecord R = Core->Model.Get(Uid);
	return FString::Printf(TEXT("%s   %.2f x %.2f x %.2f cells"),
		UTF8_TO_TCHAR(IW::Parts::Name(R.Type).c_str()),
		R.Size.X / (double)IW::Units::UnitsPerCell,
		R.Size.Y / (double)IW::Units::UnitsPerCell,
		R.Size.Z / (double)IW::Units::UnitsPerCell);
}

void AIWSession::StepSize(int32 Axis, int32 Delta)
{
	const int Uid = SelectedUid();
	if (Uid == 0 || Axis < 0 || Axis > 2 || Delta == 0) { return; }
	IW::PartRecord R = Core->Model.Get(Uid);
	const IW::Vec3 OldLow = R.Pos.ToVec() - IW::Records::HalfExtentUnits(R);
	const double Cells = R.Size[Axis] / (double)IW::Units::UnitsPerCell + Delta;
	R.Size[Axis] = IW::ClampInt((int)std::lround(Cells * IW::Units::UnitsPerCell), 1, IW::GridSize::MaxSizeUnits);
	const IW::Vec3 NewHalf = IW::Records::HalfExtentUnits(R);
	R.Pos = CeilVec(OldLow + NewHalf - IW::Vec3(0.001, 0.001, 0.001));
	const std::string Problem = Core->Model.UpdateParts({{Uid, R}});
	if (!Problem.empty()) { Say(UTF8_TO_TCHAR(Problem.c_str())); }
	++EditSerial;
}

static const IW::PartRecord* ConfigRecord(const FSessionCore* Core)
{
	if (!Core || Core->Selection.empty() || !Core->Model.HasPart(Core->Selection[0])) { return nullptr; }
	return Core->Model.Find(Core->Selection[0]);
}

int32 AIWSession::SettingCount() const
{
	const IW::PartRecord* R = ConfigRecord(Core);
	return R ? (int32)IW::Settings::ForType(R->Type).size() : 0;
}

FString AIWSession::SettingLabel(int32 Index) const
{
	const IW::PartRecord* R = ConfigRecord(Core);
	if (!R) { return FString(); }
	const std::vector<IW::SettingDef>& List = IW::Settings::ForType(R->Type);
	if (Index < 0 || Index >= (int)List.size()) { return FString(); }
	const IW::SettingDef& S = List[(size_t)Index];
	const auto Found = R->Props.find(S.Id);
	const IW::PropValue V = Found == R->Props.end() ? S.Default : Found->second;
	FString Value;
	if (V.Kind == IW::SettingKind::Flag) { Value = V.Flag ? TEXT("yes") : TEXT("no"); }
	else if (V.Kind == IW::SettingKind::Number) { Value = FString::SanitizeFloat(V.Number); }
	else { Value = UTF8_TO_TCHAR(V.Text.c_str()); }
	return FString::Printf(TEXT("%s: %s"), UTF8_TO_TCHAR(S.Name.c_str()), *Value);
}

void AIWSession::CommitSetting(int32 Index, int32 Kind, double Number, bool bFlag, const FString& Text)
{
	const int Uid = SelectedUid();
	if (Uid == 0) { return; }
	IW::PartRecord R = Core->Model.Get(Uid);
	const std::vector<IW::SettingDef>& List = IW::Settings::ForType(R.Type);
	if (Index < 0 || Index >= (int)List.size()) { return; }
	const IW::SettingDef& S = List[(size_t)Index];
	IW::PropValue Value;
	if (Kind == 1) { Value = IW::PropValue::MakeFlag(bFlag); }
	else if (Kind == 2) { Value = IW::PropValue::MakeText(TCHAR_TO_UTF8(*Text)); }
	else { Value = IW::PropValue::MakeNumber(Number); }
	R.Props[S.Id] = IW::Settings::Clean(S, Value);
	const std::string Problem = Core->Model.UpdateParts({{Uid, R}});
	if (!Problem.empty()) { Say(UTF8_TO_TCHAR(Problem.c_str())); }
	++EditSerial;
}

void AIWSession::StepSetting(int32 Index, int32 Dir)
{
	const IW::PartRecord* R = ConfigRecord(Core);
	if (!R || Dir == 0) { return; }
	const std::vector<IW::SettingDef>& List = IW::Settings::ForType(R->Type);
	if (Index < 0 || Index >= (int)List.size()) { return; }
	const IW::SettingDef& S = List[(size_t)Index];
	const auto Found = R->Props.find(S.Id);
	IW::PropValue V = Found == R->Props.end() ? S.Default : Found->second;
	if (S.Kind == IW::SettingKind::Number)
	{
		V.Kind = IW::SettingKind::Number;
		V.Number = IW::Clamp(V.Number + S.Step * Dir, S.Min, S.Max);
	}
	else if (S.Kind == IW::SettingKind::Flag)
	{
		V.Kind = IW::SettingKind::Flag;
		V.Flag = !V.Flag;
	}
	else if (S.Kind == IW::SettingKind::Choice && !S.Options.empty())
	{
		int At = 0;
		for (int I = 0; I < (int)S.Options.size(); ++I)
		{
			if (S.Options[(size_t)I] == V.Text) { At = I; }
		}
		At = (At + (Dir > 0 ? 1 : (int)S.Options.size() - 1)) % (int)S.Options.size();
		V = IW::PropValue::MakeChoice(S.Options[(size_t)At]);
	}
	else { return; }
	const int Kind = S.Kind == IW::SettingKind::Flag ? 1 : (S.Kind == IW::SettingKind::Choice ? 2 : 0);
	CommitSetting(Index, Kind, V.Number, V.Flag, UTF8_TO_TCHAR(V.Text.c_str()));
}

void AIWSession::SetSettingText(int32 Index, const FString& Text)
{
	const IW::PartRecord* R = ConfigRecord(Core);
	if (!R) { return; }
	const std::vector<IW::SettingDef>& List = IW::Settings::ForType(R->Type);
	if (Index < 0 || Index >= (int)List.size()) { return; }
	if (List[(size_t)Index].Kind != IW::SettingKind::Text && List[(size_t)Index].Kind != IW::SettingKind::Choice) { return; }
	CommitSetting(Index, 2, 0.0, false, Text);
}

int32 AIWSession::InputCount() const
{
	const IW::PartRecord* R = ConfigRecord(Core);
	return R ? (int32)IW::Ports::InputsOf(R->Type).size() : 0;
}

FString AIWSession::InputLabel(int32 Index) const
{
	const IW::PartRecord* R = ConfigRecord(Core);
	if (!R) { return FString(); }
	const std::vector<IW::PortDef>& Inputs = IW::Ports::InputsOf(R->Type);
	if (Index < 0 || Index >= (int)Inputs.size()) { return FString(); }
	const IW::PortDef& Port = Inputs[(size_t)Index];
	const auto Found = R->Links.find(Port.Id);
	if (Found == R->Links.end() || !Core->Model.HasPart(Found->second.Uid))
	{
		return FString::Printf(TEXT("%s: not linked"), UTF8_TO_TCHAR(Port.Name.c_str()));
	}
	const IW::PartRecord Source = Core->Model.Get(Found->second.Uid);
	return FString::Printf(TEXT("%s ← %s %s"), UTF8_TO_TCHAR(Port.Name.c_str()),
		UTF8_TO_TCHAR(IW::Parts::Name(Source.Type).c_str()), UTF8_TO_TCHAR(Found->second.Output.c_str()));
}

void AIWSession::BeginLink(int32 Index)
{
	const IW::PartRecord* R = ConfigRecord(Core);
	if (!R) { return; }
	const std::vector<IW::PortDef>& Inputs = IW::Ports::InputsOf(R->Type);
	if (Index < 0 || Index >= (int)Inputs.size()) { return; }
	Core->LinkInput = Inputs[(size_t)Index].Id;
	Core->LinkSource = 0;
	++EditSerial;
	Say(TEXT("Click the part this signal should come from."));
}

void AIWSession::ClearLink(int32 Index)
{
	const int Uid = SelectedUid();
	if (Uid == 0) { return; }
	IW::PartRecord R = Core->Model.Get(Uid);
	const std::vector<IW::PortDef>& Inputs = IW::Ports::InputsOf(R.Type);
	if (Index < 0 || Index >= (int)Inputs.size()) { return; }
	R.Links.erase(Inputs[(size_t)Index].Id);
	Core->Model.SetLinks(Uid, R.Links);
	++EditSerial;
}

void AIWSession::PickLink()
{
	const int Uid = SelectedUid();
	if (Uid == 0 || Core->LinkInput.empty() || Core->LastAim.HitUid == 0)
	{
		Core->LinkInput.clear();
		Core->LinkSource = 0;
		return;
	}
	const IW::PartRecord Target = Core->Model.Get(Uid);
	const IW::PortDef* Input = IW::Ports::Find(IW::Ports::InputsOf(Target.Type), Core->LinkInput);
	const IW::PartRecord Source = Core->Model.Get(Core->LastAim.HitUid);
	if (!Input)
	{
		Core->LinkInput.clear();
		return;
	}
	const std::vector<IW::PortDef> Choices = IW::Ports::OutputsFor(*Input, Source.Type);
	if (Choices.empty())
	{
		Say(FString::Printf(TEXT("%s has no output that fits this input."), UTF8_TO_TCHAR(IW::Parts::Name(Source.Type).c_str())));
		return;
	}
	Core->LinkSource = Core->LastAim.HitUid;
	if (Choices.size() == 1)
	{
		ChooseLink(0);
		return;
	}
	++EditSerial;
	Say(TEXT("Pick which output to use in the Config panel."));
}

int32 AIWSession::LinkChoiceCount() const
{
	const IW::PartRecord* R = ConfigRecord(Core);
	if (!R || Core->LinkInput.empty() || Core->LinkSource == 0 || !Core->Model.HasPart(Core->LinkSource)) { return 0; }
	const IW::PortDef* Input = IW::Ports::Find(IW::Ports::InputsOf(R->Type), Core->LinkInput);
	if (!Input) { return 0; }
	return (int32)IW::Ports::OutputsFor(*Input, Core->Model.Get(Core->LinkSource).Type).size();
}

FString AIWSession::LinkChoiceLabel(int32 Index) const
{
	const IW::PartRecord* R = ConfigRecord(Core);
	if (!R || LinkChoiceCount() <= Index) { return FString(); }
	const IW::PortDef* Input = IW::Ports::Find(IW::Ports::InputsOf(R->Type), Core->LinkInput);
	const std::vector<IW::PortDef> Choices = IW::Ports::OutputsFor(*Input, Core->Model.Get(Core->LinkSource).Type);
	if (Index < 0 || Index >= (int)Choices.size()) { return FString(); }
	return UTF8_TO_TCHAR(Choices[(size_t)Index].Name.c_str());
}

void AIWSession::ChooseLink(int32 Index)
{
	const int Uid = SelectedUid();
	if (Uid == 0 || Core->LinkInput.empty() || Core->LinkSource == 0) { return; }
	IW::PartRecord R = Core->Model.Get(Uid);
	const IW::PortDef* Input = IW::Ports::Find(IW::Ports::InputsOf(R.Type), Core->LinkInput);
	if (!Input) { return; }
	const std::vector<IW::PortDef> Choices = IW::Ports::OutputsFor(*Input, Core->Model.Get(Core->LinkSource).Type);
	if (Index < 0 || Index >= (int)Choices.size()) { return; }
	R.Links[Core->LinkInput] = IW::Link{Core->LinkSource, Choices[(size_t)Index].Id};
	Core->Model.SetLinks(Uid, R.Links);
	Core->LinkInput.clear();
	Core->LinkSource = 0;
	++EditSerial;
	Say(TEXT("Linked."));
}

void AIWSession::CopyConfig()
{
	const int Uid = SelectedUid();
	if (Uid == 0 || Tool != 3)
	{
		Say(TEXT("Click a part with the Config tool, then Shift+C."));
		return;
	}
	Core->ConfigClip = Core->Model.Get(Uid);
	Core->bHaveConfigClip = true;
	Say(TEXT("Config copied. Shift+V pastes it onto the selected part."));
}

void AIWSession::PasteConfig()
{
	const int Uid = SelectedUid();
	if (!Core->bHaveConfigClip || Uid == 0 || Tool != 3)
	{
		Say(TEXT("Copy a config with Shift+C first, then select a part and Shift+V."));
		return;
	}
	IW::PartRecord R = Core->Model.Get(Uid);
	const IW::Vec3 OldLow = R.Pos.ToVec() - IW::Records::HalfExtentUnits(R);
	R.Size = Core->ConfigClip.Size;
	const IW::Vec3 NewHalf = IW::Records::HalfExtentUnits(R);
	R.Pos = CeilVec(OldLow + NewHalf - IW::Vec3(0.001, 0.001, 0.001));
	for (const IW::SettingDef& S : IW::Settings::ForType(R.Type))
	{
		const auto Found = Core->ConfigClip.Props.find(S.Id);
		if (Found != Core->ConfigClip.Props.end()) { R.Props[S.Id] = IW::Settings::Clean(S, Found->second); }
	}
	const std::string Problem = Core->Model.UpdateParts({{Uid, R}});
	Say(Problem.empty() ? TEXT("Config pasted.") : UTF8_TO_TCHAR(Problem.c_str()));
	++EditSerial;
}

void AIWSession::ToggleSaves()
{
	bSavesOpen = !bSavesOpen;
	if (bSavesOpen) { bModulesOpen = false; }
	++EditSerial;
	Say(bSavesOpen ? TEXT("Save list. Click a file to open it.") : TEXT("Save list closed."));
}

void AIWSession::ToggleModules()
{
	bModulesOpen = !bModulesOpen;
	if (bModulesOpen) { bSavesOpen = false; }
	Tool = 4;
	++EditSerial;
	Say(bModulesOpen ? TEXT("Sub-assemblies. Save the selection, or click one to place it.") : TEXT("Sub-assemblies closed."));
}

void AIWSession::FillSaves(TArray<FString>& Out) const
{
	auto Add = [&Out](const FString& Dir) {
		TArray<FString> Names;
		IFileManager::Get().FindFiles(Names, *FPaths::Combine(Dir, TEXT("*.json")), true, false);
		for (const FString& Name : Names) { Out.Add(FPaths::Combine(Dir, Name)); }
	};
	Add(FPaths::Combine(FPaths::ProjectDir(), TEXT("saves")));
	Add(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Builds")));
}

void AIWSession::FillModules(TArray<FString>& Out) const
{
	auto Add = [&Out](const FString& Dir) {
		TArray<FString> Names;
		IFileManager::Get().FindFiles(Names, *FPaths::Combine(Dir, TEXT("*.json")), true, false);
		for (const FString& Name : Names) { Out.Add(FPaths::Combine(Dir, Name)); }
	};
	Add(FPaths::Combine(FPaths::ProjectDir(), TEXT("saves/modules")));
	Add(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Modules")));
}

void AIWSession::LoadFile(const FString& Path)
{
	if (bSpawned)
	{
		Say(TEXT("Go back to build before loading."));
		return;
	}
	FString Loaded;
	if (!ReadTextFile(Path, Loaded))
	{
		Say(FString::Printf(TEXT("Could not read %s"), *Path));
		return;
	}
	const std::string Text(TCHAR_TO_UTF8(*Loaded));
	const IW::SaveFormat::LoadResult Result = IW::SaveFormat::LoadBuild(Core->Model, Text, TCHAR_TO_UTF8(*FPaths::GetBaseFilename(Path)));
	if (!Result.Error.empty())
	{
		Say(UTF8_TO_TCHAR(Result.Error.c_str()));
		return;
	}
	Core->Selection.clear();
	GhostKey.Reset();
	bSavesOpen = false;
	FrameBuild();
	Say(FString::Printf(TEXT("Loaded %s: %d parts, %d skipped."), *FPaths::GetBaseFilename(Path), Result.Loaded, Result.Skipped));
}

void AIWSession::SaveModuleNamed(const FString& Name)
{
	if (!Core || Core->Selection.empty())
	{
		Say(TEXT("Select the parts with the Transform tool first."));
		return;
	}
	CopySelection();
	const FString Clean = UTF8_TO_TCHAR(IW::SaveFormat::CleanName(TCHAR_TO_UTF8(*Name)).c_str());
	const FString Dir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Modules"));
	IFileManager::Get().MakeDirectory(*Dir, true);
	const FString Path = FPaths::Combine(Dir, Clean + TEXT(".json"));
	const std::string Body = IW::SaveFormat::SaveModule(Core->Clipboard, TCHAR_TO_UTF8(*Clean));
	TArray<uint8> Bytes;
	Bytes.Append(reinterpret_cast<const uint8*>(Body.data()), (int32)Body.size());
	if (!FFileHelper::SaveArrayToFile(Bytes, *Path))
	{
		Say(TEXT("Could not write the sub-assembly."));
		return;
	}
	++EditSerial;
	Say(FString::Printf(TEXT("Saved sub-assembly %s."), *Clean));
}

void AIWSession::ArmModule(const FString& Path)
{
	FString Loaded;
	if (!ReadTextFile(Path, Loaded))
	{
		Say(TEXT("Could not read that sub-assembly."));
		return;
	}
	const std::string Text(TCHAR_TO_UTF8(*Loaded));
	Core->Clipboard = IW::SaveFormat::LoadModule(Text);
	if (Core->Clipboard.empty())
	{
		Say(TEXT("That file has no parts."));
		return;
	}
	GrowClip(*Core);
	Core->ClipAnchor = IW::Records::CellCenterUnits(IW::IVec3(10, 1, 10));
	Core->bPasteArmed = true;
	Core->bGrabbed = false;
	Tool = 4;
	bModulesOpen = false;
	++EditSerial;
	Say(FString::Printf(TEXT("%s: click where it should go."), *FPaths::GetBaseFilename(Path)));
}
