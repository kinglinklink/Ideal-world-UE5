#include "IWHUD.h"

#include "IWBuild.h"
#include "IWGameMode.h"
#include "IWPawn.h"
#include "IWSession.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"

void AIWHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) { return; }

	const float CX = Canvas->SizeX * 0.5f;
	const float CY = Canvas->SizeY * 0.5f;
	const FLinearColor Ink(0.94f, 0.95f, 0.97f, 0.95f);
	const FLinearColor Muted(0.70f, 0.74f, 0.78f, 0.9f);
	const FLinearColor Yellow(0.95f, 0.82f, 0.35f, 1.0f);
	DrawLine(CX - 7.0f, CY, CX - 2.0f, CY, Ink, 1.25f);
	DrawLine(CX + 2.0f, CY, CX + 7.0f, CY, Ink, 1.25f);
	DrawLine(CX, CY - 7.0f, CX, CY - 2.0f, Ink, 1.25f);
	DrawLine(CX, CY + 2.0f, CX, CY + 7.0f, Ink, 1.25f);

	UFont* Small = GEngine ? GEngine->GetSmallFont() : nullptr;
	UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;
	if (!Small) { Small = Font; }
	if (!Small) { return; }

	const AIWGameMode* Mode = GetWorld() ? Cast<AIWGameMode>(GetWorld()->GetAuthGameMode()) : nullptr;
	const AIWSession* Session = Mode ? Mode->Session.Get() : nullptr;
	const AIWPawn* Pawn = Cast<AIWPawn>(GetOwningPawn());
	const float Speed = Pawn ? Pawn->SpeedMs() : 0.0f;
	const float Gee = Pawn ? Pawn->FeltG : 1.0f;
	const float Altitude = Pawn ? 901.0f + Pawn->GetActorLocation().Z * 0.01f : 901.0f;
	const float Dt = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.016f;
	const float Fps = Dt > 0.0001f ? 1.0f / Dt : 0.0f;

	float Y = 18.0f;
	auto Line = [&](const FString& Text, const FLinearColor& Color) {
		DrawText(Text, Color, 22.0f, Y, Small, 1.0f, false);
		Y += 16.0f;
	};
	if (Session && Session->bSpawned)
	{
		Line(TEXT("WASD walks until you sit.  E sit.  Space stand.  Wheel zoom.  Right mouse look."), Muted);
		Line(TEXT("Keys on the build work only while you are seated."), Muted);
		if (Session->OccupiedSeat != 0)
		{
			Line(TEXT("Space to stand up"), Yellow);
		}
	}
	else
	{
		Line(TEXT("WASD walk    Shift run    Space jump    E sit once spawned    Wheel zoom    Right mouse look"), Muted);
		Line(TEXT("1 Place   2 Delete   3 Config   4 Transform   5 Paint   6 Scale    again puts the tool away"), Muted);
		Line(TEXT("7 sub-assemblies    G grab    R T Y turn    Enter spawn    Esc pause    F1 guide    F3 performance"), Muted);
	}
	if (Session && !Session->Status.IsEmpty())
	{
		Y += 4.0f;
		Line(Session->Status, Yellow);
	}

	const FString Rows[] = {
		Session ? FString::Printf(TEXT("Parts  %d"), Session->PartCount) : TEXT("Parts  0"),
		FString::Printf(TEXT("Speed  %.1f m/s"), Speed),
		FString::Printf(TEXT("g  %.2f"), Gee),
		FString::Printf(TEXT("Altitude  %.0f m"), Altitude),
		FDateTime::Now().ToString(TEXT("Time  %H:%M")),
		FString::Printf(TEXT("FPS  %.0f"), Fps),
		IWBuild::Label(),
	};
	float Bottom = Canvas->SizeY - 18.0f - 16.0f * UE_ARRAY_COUNT(Rows);
	for (const FString& Row : Rows)
	{
		float W = 0.0f;
		float H = 0.0f;
		GetTextSize(Row, W, H, Small, 1.0f);
		DrawText(Row, Row.StartsWith(TEXT("Ideal")) ? Muted : Ink, Canvas->SizeX - W - 22.0f, Bottom, Small, 1.0f, false);
		Bottom += 16.0f;
	}
}
