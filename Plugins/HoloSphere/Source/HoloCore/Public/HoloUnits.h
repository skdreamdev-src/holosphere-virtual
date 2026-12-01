#pragma once

#include "CoreMinimal.h"

/**
 * Unit conversion at the UI boundary (DATA_MODEL: SI internally, convert only at UI boundaries).
 * Units are identified by symbol: m, mm, um (or µm), nm, cm, km, rad, mrad, urad, deg, ratio, %, relative,
 * W, mW, uW, nW, px, s, ms, us.
 */
class HOLOCORE_API FHoloUnits
{
public:
	/** Scale factor to SI and the physical quantity name ("length", "angle", ...). False for unknown units. */
	static bool GetScale(const FString& Unit, double& OutToSI, FString* OutQuantity = nullptr);

	/** True if both units measure the same quantity. */
	static bool AreCompatible(const FString& A, const FString& B);

	/** Convert between compatible units. False (Out untouched) if incompatible, unknown or non-finite. */
	static bool Convert(double Value, const FString& From, const FString& To, double& Out);

	/** Format an SI value in a display unit with the given significant digits, e.g. "532 nm". */
	static FString Format(double SIValue, const FString& SIUnit, const FString& DisplayUnit, int32 SignificantDigits = 6);

	/**
	 * Parse user text such as "532", "532 nm", "0.532um" or "5.32e-7 m" into an SI value.
	 * A bare number is interpreted in DefaultDisplayUnit. Rejects non-finite values and incompatible units
	 * with an actionable message; never clamps.
	 */
	static bool Parse(const FString& Text, const FString& DefaultDisplayUnit, const FString& SIUnit, double& OutSI, FString& OutError);
};
