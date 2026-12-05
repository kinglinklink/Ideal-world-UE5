#include "IWBuild.h"

#include "IdealWorld.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	FString GitShortSha()
	{
		const FString Git = FPaths::Combine(FPaths::ProjectDir(), TEXT(".git"));
		FString Head;
		if (!FFileHelper::LoadFileToString(Head, *FPaths::Combine(Git, TEXT("HEAD"))))
		{
			return FString();
		}
		Head.TrimStartAndEndInline();
		if (Head.StartsWith(TEXT("ref:")))
		{
			const FString Ref = Head.Mid(4).TrimStartAndEnd();
			FString Body;
			if (FFileHelper::LoadFileToString(Body, *FPaths::Combine(Git, Ref)))
			{
				Body.TrimStartAndEndInline();
				return Body.Left(7);
			}
			return FString();
		}
		return Head.Left(7);
	}
}

FString IWBuild::Label()
{
	const FString Sha = GitShortSha();
	if (Sha.IsEmpty())
	{
		return FString::Printf(TEXT("Ideal World UE5 - Build %s (%s)"), Stamp(), Date());
	}
	return FString::Printf(TEXT("Ideal World UE5 - Build %s (%s %s)"), Stamp(), Date(), *Sha);
}
