// Shared by the session's cpp files. Not a reflected header.

#pragma once

#include "IWBuildModel.h"
#include "IWPlacement.h"

#include <map>
#include <string>
#include <vector>

struct FGrabLink
{
	int Listener = 0;
	std::string Input;
	int Source = 0;
	std::string Output;
};

struct FSessionCore
{
	IW::BuildModel Model;
	IW::Basis PlaceRotation;
	IW::Color Brush;
	IW::AimResult LastAim;
	IW::Vec3 CamOrigin;
	IW::Vec3 CamDir = IW::Vec3(0, 0, -1);

	std::vector<int> Selection;
	std::vector<IW::PartRecord> Clipboard;
	IW::Vec3 ClipLow;
	IW::Vec3 ClipHigh;
	IW::IVec3 ClipAnchor;
	bool bPasteArmed = false;
	bool bGrabbed = false;
	std::vector<FGrabLink> GrabLinks;

	bool bScaling = false;
	int ScaleHandle = -1;
	IW::Box ScaleBounds;
	std::map<int, IW::PartRecord> ScaleStart;
	double ScaleStartParam = 0.0;
	int ScaleDelta = 0;
	std::string ScaleProblem;
	std::map<int, IW::PartRecord> ScalePreview;

	std::string LinkInput;
	int LinkSource = 0;
	IW::PartRecord ConfigClip;
	bool bHaveConfigClip = false;

	bool bShift = false;
	bool bAlt = false;
	bool bPointer = false;
};
