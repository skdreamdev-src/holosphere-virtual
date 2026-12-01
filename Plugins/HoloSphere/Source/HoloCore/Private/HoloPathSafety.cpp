#include "HoloPathSafety.h"

#include "Misc/Paths.h"

namespace HoloPathSafetyDetail
{
	static bool Fail(FString* OutReason, const TCHAR* Reason)
	{
		if (OutReason)
		{
			*OutReason = Reason;
		}
		return false;
	}

	static bool IsReservedDeviceName(const FString& Segment)
	{
		FString Base = Segment;
		int32 Dot = INDEX_NONE;
		if (Base.FindChar(TEXT('.'), Dot))
		{
			Base = Base.Left(Dot);
		}
		Base = Base.TrimEnd().ToUpper();
		static const TCHAR* Reserved[] = { TEXT("CON"), TEXT("PRN"), TEXT("AUX"), TEXT("NUL"), TEXT("CLOCK$"),
			TEXT("COM1"), TEXT("COM2"), TEXT("COM3"), TEXT("COM4"), TEXT("COM5"), TEXT("COM6"), TEXT("COM7"), TEXT("COM8"), TEXT("COM9"),
			TEXT("LPT1"), TEXT("LPT2"), TEXT("LPT3"), TEXT("LPT4"), TEXT("LPT5"), TEXT("LPT6"), TEXT("LPT7"), TEXT("LPT8"), TEXT("LPT9") };
		for (const TCHAR* R : Reserved)
		{
			if (Base == R)
			{
				return true;
			}
		}
		return false;
	}
}

bool FHoloPathSafety::IsSafeRelativePath(const FString& RelativePath, FString* OutReason)
{
	using namespace HoloPathSafetyDetail;
	if (RelativePath.IsEmpty())
	{
		return Fail(OutReason, TEXT("The path is empty."));
	}
	if (RelativePath.Len() > 240)
	{
		return Fail(OutReason, TEXT("The path is longer than 240 characters."));
	}
	for (const TCHAR C : RelativePath)
	{
		if (C < 32 || C == TEXT(':') || C == TEXT('*') || C == TEXT('?') || C == TEXT('"') || C == TEXT('<') || C == TEXT('>') || C == TEXT('|'))
		{
			return Fail(OutReason, TEXT("The path contains a forbidden character (control, ':', '*', '?', '\"', '<', '>' or '|')."));
		}
	}
	if (RelativePath[0] == TEXT('/') || RelativePath[0] == TEXT('\\') || RelativePath[0] == TEXT('~'))
	{
		return Fail(OutReason, TEXT("The path must be relative."));
	}
	FString Normalised = RelativePath.Replace(TEXT("\\"), TEXT("/"));
	TArray<FString> Segments;
	Normalised.ParseIntoArray(Segments, TEXT("/"), /*CullEmpty*/ false);
	for (const FString& Seg : Segments)
	{
		if (Seg.IsEmpty())
		{
			return Fail(OutReason, TEXT("The path contains an empty segment."));
		}
		if (Seg == TEXT("..") || Seg == TEXT("."))
		{
			return Fail(OutReason, TEXT("The path must not contain '.' or '..' segments."));
		}
		if (Seg.EndsWith(TEXT(".")) || Seg.EndsWith(TEXT(" ")))
		{
			return Fail(OutReason, TEXT("Path segments must not end with '.' or a space."));
		}
		if (IsReservedDeviceName(Seg))
		{
			return Fail(OutReason, TEXT("The path uses a reserved device name."));
		}
	}
	return true;
}

bool FHoloPathSafety::ResolveInside(const FString& BaseDir, const FString& RelativePath, FString& OutAbsolutePath, FString* OutReason)
{
	using namespace HoloPathSafetyDetail;
	if (!IsSafeRelativePath(RelativePath, OutReason))
	{
		return false;
	}
	FString Base = FPaths::ConvertRelativePathToFull(BaseDir);
	FPaths::NormalizeDirectoryName(Base);
	FString Full = FPaths::ConvertRelativePathToFull(Base, RelativePath);
	FPaths::NormalizeFilename(Full);
	FPaths::CollapseRelativeDirectories(Full);
	if (!Full.StartsWith(Base + TEXT("/"), ESearchCase::IgnoreCase))
	{
		return Fail(OutReason, TEXT("The resolved path is outside the project directory."));
	}
	OutAbsolutePath = Full;
	return true;
}

bool FHoloPathSafety::IsAcceptableProjectFilePath(const FString& AbsolutePath, FString* OutReason)
{
	using namespace HoloPathSafetyDetail;
	if (AbsolutePath.IsEmpty())
	{
		return Fail(OutReason, TEXT("No file path was given."));
	}
	if (AbsolutePath.StartsWith(TEXT("\\\\?\\")) || AbsolutePath.StartsWith(TEXT("\\\\.\\")) || AbsolutePath.StartsWith(TEXT("//./")) || AbsolutePath.StartsWith(TEXT("//?/")))
	{
		return Fail(OutReason, TEXT("Device-namespace paths are not accepted."));
	}
	for (const TCHAR C : AbsolutePath)
	{
		if (C < 32 || C == TEXT('*') || C == TEXT('?') || C == TEXT('"') || C == TEXT('<') || C == TEXT('>') || C == TEXT('|'))
		{
			return Fail(OutReason, TEXT("The path contains a forbidden character."));
		}
	}
	if (!AbsolutePath.EndsWith(TEXT(".holo.json"), ESearchCase::IgnoreCase))
	{
		return Fail(OutReason, TEXT("Project files must use the .holo.json extension."));
	}
	if (FPaths::IsRelative(AbsolutePath))
	{
		return Fail(OutReason, TEXT("Project file paths must be absolute."));
	}
	const FString Clean = FPaths::GetCleanFilename(AbsolutePath);
	if (IsReservedDeviceName(Clean))
	{
		return Fail(OutReason, TEXT("The file name is a reserved device name."));
	}
	return true;
}
