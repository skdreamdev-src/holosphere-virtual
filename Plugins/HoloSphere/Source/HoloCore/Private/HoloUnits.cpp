#include "HoloUnits.h"

#include <cmath>
#include <cstdlib>
#include <string>

namespace HoloUnitsDetail
{
	struct FUnitEntry
	{
		const TCHAR* Symbol;
		const TCHAR* Quantity;
		double ToSI;
	};

	static const FUnitEntry Units[] = {
		{ TEXT("m"), TEXT("length"), 1.0 },
		{ TEXT("km"), TEXT("length"), 1e3 },
		{ TEXT("cm"), TEXT("length"), 1e-2 },
		{ TEXT("mm"), TEXT("length"), 1e-3 },
		{ TEXT("um"), TEXT("length"), 1e-6 },
		{ TEXT("µm"), TEXT("length"), 1e-6 },
		{ TEXT("μm"), TEXT("length"), 1e-6 },
		{ TEXT("nm"), TEXT("length"), 1e-9 },
		{ TEXT("rad"), TEXT("angle"), 1.0 },
		{ TEXT("mrad"), TEXT("angle"), 1e-3 },
		{ TEXT("urad"), TEXT("angle"), 1e-6 },
		{ TEXT("deg"), TEXT("angle"), 3.14159265358979323846 / 180.0 },
		{ TEXT("°"), TEXT("angle"), 3.14159265358979323846 / 180.0 },
		{ TEXT("ratio"), TEXT("ratio"), 1.0 },
		{ TEXT("%"), TEXT("ratio"), 1e-2 },
		{ TEXT("relative"), TEXT("relative"), 1.0 },
		{ TEXT("W"), TEXT("power"), 1.0 },
		{ TEXT("mW"), TEXT("power"), 1e-3 },
		{ TEXT("uW"), TEXT("power"), 1e-6 },
		{ TEXT("nW"), TEXT("power"), 1e-9 },
		{ TEXT("px"), TEXT("count"), 1.0 },
		{ TEXT("s"), TEXT("time"), 1.0 },
		{ TEXT("ms"), TEXT("time"), 1e-3 },
		{ TEXT("us"), TEXT("time"), 1e-6 },
	};

	static const FUnitEntry* Find(const FString& Symbol)
	{
		const FString S = Symbol.TrimStartAndEnd();
		for (const FUnitEntry& E : Units)
		{
			// Case-sensitive: "mW" and "MW" differ; "m" and "M" differ.
			if (S.Equals(E.Symbol, ESearchCase::CaseSensitive))
			{
				return &E;
			}
		}
		return nullptr;
	}
}

bool FHoloUnits::GetScale(const FString& Unit, double& OutToSI, FString* OutQuantity)
{
	const HoloUnitsDetail::FUnitEntry* E = HoloUnitsDetail::Find(Unit.IsEmpty() ? FString(TEXT("relative")) : Unit);
	if (!E)
	{
		return false;
	}
	OutToSI = E->ToSI;
	if (OutQuantity)
	{
		*OutQuantity = E->Quantity;
	}
	return true;
}

bool FHoloUnits::AreCompatible(const FString& A, const FString& B)
{
	double Sa = 0, Sb = 0;
	FString Qa, Qb;
	return GetScale(A, Sa, &Qa) && GetScale(B, Sb, &Qb) && Qa == Qb;
}

bool FHoloUnits::Convert(double Value, const FString& From, const FString& To, double& Out)
{
	double Sf = 0, St = 0;
	FString Qf, Qt;
	if (!std::isfinite(Value) || !GetScale(From, Sf, &Qf) || !GetScale(To, St, &Qt) || Qf != Qt)
	{
		return false;
	}
	const double R = Value * Sf / St;
	if (!std::isfinite(R))
	{
		return false;
	}
	Out = R;
	return true;
}

FString FHoloUnits::Format(double SIValue, const FString& SIUnit, const FString& DisplayUnit, int32 SignificantDigits)
{
	if (!std::isfinite(SIValue))
	{
		return TEXT("(not finite)");
	}
	const FString Unit = DisplayUnit.IsEmpty() ? SIUnit : DisplayUnit;
	double V = SIValue;
	if (!Unit.IsEmpty() && !Convert(SIValue, SIUnit.IsEmpty() ? FString(TEXT("relative")) : SIUnit, Unit, V))
	{
		V = SIValue;
	}
	const int32 Digits = FMath::Clamp(SignificantDigits, 1, 17);
	FString Num = FString::Printf(TEXT("%.*g"), Digits, V);
	if (Unit.IsEmpty() || Unit == TEXT("relative") || Unit == TEXT("ratio") || Unit == TEXT("px"))
	{
		return Num;
	}
	return Unit == TEXT("%") ? Num + Unit : Num + TEXT(" ") + Unit;
}

bool FHoloUnits::Parse(const FString& Text, const FString& DefaultDisplayUnit, const FString& SIUnit, double& OutSI, FString& OutError)
{
	const FString T = Text.TrimStartAndEnd();
	if (T.IsEmpty())
	{
		OutError = TEXT("Enter a number.");
		return false;
	}
	// Split numeric prefix from unit suffix.
	int32 Pos = 0;
	auto IsNumChar = [&T](int32 I, int32 Start) -> bool
	{
		const TCHAR C = T[I];
		if (FChar::IsDigit(C) || C == TEXT('.'))
		{
			return true;
		}
		if ((C == TEXT('+') || C == TEXT('-')) && (I == Start || T[I - 1] == TEXT('e') || T[I - 1] == TEXT('E')))
		{
			return true;
		}
		if ((C == TEXT('e') || C == TEXT('E')) && I > Start && I + 1 < T.Len())
		{
			const TCHAR N = T[I + 1];
			return FChar::IsDigit(N) || N == TEXT('+') || N == TEXT('-');
		}
		return false;
	};
	while (Pos < T.Len() && IsNumChar(Pos, 0))
	{
		++Pos;
	}
	const FString NumPart = T.Left(Pos);
	const FString UnitPart = T.Mid(Pos).TrimStartAndEnd();
	if (NumPart.IsEmpty())
	{
		OutError = FString::Printf(TEXT("'%s' is not a number."), *T);
		return false;
	}
	const std::string Narrow(TCHAR_TO_UTF8(*NumPart));
	char* End = nullptr;
	const double V = std::strtod(Narrow.c_str(), &End);
	if (End == Narrow.c_str() || (End && *End != 0))
	{
		OutError = FString::Printf(TEXT("'%s' is not a valid number."), *NumPart);
		return false;
	}
	if (!std::isfinite(V))
	{
		OutError = TEXT("The value must be finite.");
		return false;
	}
	const FString Unit = UnitPart.IsEmpty() ? DefaultDisplayUnit : UnitPart;
	const FString Target = SIUnit.IsEmpty() ? FString(TEXT("relative")) : SIUnit;
	if (Unit.IsEmpty() || Unit == Target)
	{
		OutSI = V;
		return true;
	}
	double SI = 0;
	if (!Convert(V, Unit, Target, SI))
	{
		double Dummy = 0;
		OutError = GetScale(Unit, Dummy)
			? FString::Printf(TEXT("Unit '%s' cannot be converted to '%s'."), *Unit, *Target)
			: FString::Printf(TEXT("Unknown unit '%s'."), *Unit);
		return false;
	}
	OutSI = SI;
	return true;
}
