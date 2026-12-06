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
	Line(Session->bSpawned ? TEXT("Spawned") : (Session->Tool == 2 ? TEXT("Tool: Delete") : TEXT("Tool: Place")), White, Font);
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
		: TEXT("Left-click the pad to place    right-click deletes (drag it to look)    middle mouse looks");
	DrawText(Help, Dim, 28.0f, HelpTop + 6.0f, Small, 1.0f, false);
	DrawText(TEXT("Bottom bar: part    left list: material    R T Y turn    Ctrl+Z undo    Enter spawn    wheel zoom"),
		Dim, 28.0f, HelpTop + 26.0f, Small, 1.0f, false);
	DrawText(TEXT("Green ghost fits. Red ghost does not. Lines on the pad are 1 m; parts snap to 0.25 m."),
		Dim, 28.0f, HelpTop + 46.0f, Small, 1.0f, false);
}
