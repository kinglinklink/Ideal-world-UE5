#include "IWHUD.h"

#include "IWBuild.h"
#include "IWGameMode.h"
#include "IWSession.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"

void AIWHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) { return; }

	const float CX = Canvas->SizeX * 0.5f;
	const float CY = Canvas->SizeY * 0.5f;
	const FLinearColor White(0.92f, 0.94f, 0.96f);
	const FLinearColor Dim(0.75f, 0.78f, 0.82f);
	DrawLine(CX - 8.0f, CY, CX - 2.0f, CY, White, 1.5f);
	DrawLine(CX + 2.0f, CY, CX + 8.0f, CY, White, 1.5f);
	DrawLine(CX, CY - 8.0f, CX, CY - 2.0f, White, 1.5f);
	DrawLine(CX, CY + 2.0f, CX, CY + 8.0f, White, 1.5f);

	const AIWGameMode* Mode = GetWorld() ? Cast<AIWGameMode>(GetWorld()->GetAuthGameMode()) : nullptr;
	const AIWSession* Session = Mode ? Mode->Session.Get() : nullptr;
	UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;
	UFont* Small = GEngine ? GEngine->GetSmallFont() : nullptr;
	if (!Font) { return; }

	DrawRect(FLinearColor(0.02f, 0.03f, 0.04f, 0.55f), 16.0f, 16.0f, 880.0f, Session && Session->bSpawned ? 168.0f : 210.0f);
	float Y = 24.0f;
	auto Line = [&](const FString& Text, const FLinearColor& Color, UFont* UseFont) {
		DrawText(Text, Color, 28.0f, Y, UseFont, 1.0f, false);
		Y += UseFont == Small ? 16.0f : 20.0f;
	};

	const FString Stamp = IWBuild::Label();
	float StampW = 0.0f;
	float StampH = 0.0f;
	GetTextSize(Stamp, StampW, StampH, Small ? Small : Font, 1.0f);
	DrawText(Stamp, White, Canvas->SizeX - StampW - 16.0f, 12.0f, Small ? Small : Font, 1.0f, false);
	Line(TEXT("Ideal World"), White, Font);
	if (!Session)
	{
		Line(TEXT("Waiting for the build session."), Dim, Small);
		return;
	}
	const TCHAR* Tool = TEXT("Place");
	switch (Session->Tool)
	{
	case 2: Tool = TEXT("Delete"); break;
	case 3: Tool = TEXT("Config"); break;
	case 4: Tool = TEXT("Transform"); break;
	case 5: Tool = TEXT("Paint"); break;
	case 6: Tool = TEXT("Scale"); break;
	default: break;
	}
	Line(Session->bSpawned ? TEXT("Spawned") : FString::Printf(TEXT("Tool: %s"), Tool), White, Font);
	if (!Session->bSpawned)
	{
		Line(Session->PartLabel, White, Small);
		Line(Session->MaterialLabel, Dim, Small);
		if (!Session->HoverLabel.IsEmpty())
		{
			Line(FString::Printf(TEXT("Pointing at: %s"), *Session->HoverLabel), Dim, Small);
		}
	}
	Line(FString::Printf(TEXT("%d parts    %.1f kg"), Session->PartCount, Session->MassKg), White, Small);
	if (!Session->Status.IsEmpty()) { Line(Session->Status, FLinearColor(0.95f, 0.88f, 0.55f), Small); }

	const float HelpTop = Canvas->SizeY - 92.0f;
	DrawRect(FLinearColor(0.02f, 0.03f, 0.04f, 0.55f), 16.0f, HelpTop, 1100.0f, 76.0f);
	const TCHAR* Help = Session->bSpawned
		? TEXT("WASD move    Shift run    Space jump    drag right mouse to look    wheel zoom    Enter back to build")
		: TEXT("1 Place  2 Delete  3 Config  4 Transform  5 Paint  6 Scale  7 sub-assemblies  F8 saves");
	DrawText(Help, Dim, 28.0f, HelpTop + 6.0f, Small, 1.0f, false);
	DrawText(TEXT("R T Y turn    arrows move a selection    G grab    Ctrl+C/X/V copy    Ctrl+Z undo    Enter spawn"),
		Dim, 28.0f, HelpTop + 26.0f, Small, 1.0f, false);
	DrawText(TEXT("Paint uses the material on the left. Config is the panel on the right. Green fits, red does not."),
		Dim, 28.0f, HelpTop + 46.0f, Small, 1.0f, false);
}
