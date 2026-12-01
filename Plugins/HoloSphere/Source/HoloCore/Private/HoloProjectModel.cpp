#include "HoloProjectModel.h"

#include "HoloVersion.h"

#include <cmath>

namespace HoloProjectModelDetail
{
	// R = Rz(yaw) * Ry(pitch) * Rx(roll), right-handed, angles in degrees.
	static holo::Vec3 Rotate(const FVector3d& RotDeg, const holo::Vec3& V)
	{
		const double D2R = holo::kPi / 180.0;
		const double Cr = std::cos(RotDeg.X * D2R), Sr = std::sin(RotDeg.X * D2R);
		const double Cp = std::cos(RotDeg.Y * D2R), Sp = std::sin(RotDeg.Y * D2R);
		const double Cy = std::cos(RotDeg.Z * D2R), Sy = std::sin(RotDeg.Z * D2R);
		// Rx
		const holo::Vec3 A(V.X, Cr * V.Y - Sr * V.Z, Sr * V.Y + Cr * V.Z);
		// Ry
		const holo::Vec3 B(Cp * A.X + Sp * A.Z, A.Y, -Sp * A.X + Cp * A.Z);
		// Rz
		return holo::Vec3(Cy * B.X - Sy * B.Y, Sy * B.X + Cy * B.Y, B.Z);
	}
}

holo::Vec3 FHoloTransform::GetAxis() const
{
	return HoloProjectModelDetail::Rotate(RotationDeg, holo::Vec3(1, 0, 0));
}

holo::Vec3 FHoloTransform::GetUp() const
{
	return HoloProjectModelDetail::Rotate(RotationDeg, holo::Vec3(0, 0, 1));
}

bool FHoloTransform::IsFinite() const
{
	return std::isfinite(PositionM.X) && std::isfinite(PositionM.Y) && std::isfinite(PositionM.Z)
		&& std::isfinite(RotationDeg.X) && std::isfinite(RotationDeg.Y) && std::isfinite(RotationDeg.Z);
}

double FHoloComponent::GetNumber(const FString& Name, double Fallback) const
{
	const FHoloParamValue* P = Parameters.Find(Name);
	return (P && (P->Type == EHoloParamType::Number || P->Type == EHoloParamType::Integer)) ? P->Number : Fallback;
}

int64 FHoloComponent::GetInteger(const FString& Name, int64 Fallback) const
{
	const FHoloParamValue* P = Parameters.Find(Name);
	return (P && (P->Type == EHoloParamType::Number || P->Type == EHoloParamType::Integer)) ? static_cast<int64>(std::llround(P->Number)) : Fallback;
}

bool FHoloComponent::operator==(const FHoloComponent& O) const
{
	if (Id != O.Id || TypeId != O.TypeId || Label != O.Label || !(Transform == O.Transform) || bEnabled != O.bEnabled
		|| Parameters.Num() != O.Parameters.Num() || Metadata.Num() != O.Metadata.Num())
	{
		return false;
	}
	for (const TPair<FString, FHoloParamValue>& P : Parameters)
	{
		const FHoloParamValue* Other = O.Parameters.Find(P.Key);
		if (!Other || !(*Other == P.Value))
		{
			return false;
		}
	}
	for (const TPair<FString, FString>& M : Metadata)
	{
		const FString* Other = O.Metadata.Find(M.Key);
		if (!Other || *Other != M.Value)
		{
			return false;
		}
	}
	return true;
}

FHoloProject FHoloProject::CreateNew(const FString& InName)
{
	FHoloProject P;
	P.SchemaVersion = HoloVersion::ProjectSchema;
	P.ProjectId = FGuid::NewGuid();
	P.Name = InName.IsEmpty() ? FString(TEXT("Untitled Project")) : InName;
	P.Units = HoloVersion::UnitConvention;
	P.CoordinateConvention = HoloVersion::CoordinateConvention;
	P.CreatedUtc = FDateTime::UtcNow();
	P.ModifiedUtc = P.CreatedUtc;
	P.ApplicationVersion = HoloVersion::Application;
	return P;
}

FHoloComponent* FHoloProject::FindComponent(const FGuid& Id)
{
	return Components.FindByPredicate([&Id](const FHoloComponent& C) { return C.Id == Id; });
}

const FHoloComponent* FHoloProject::FindComponent(const FGuid& Id) const
{
	return Components.FindByPredicate([&Id](const FHoloComponent& C) { return C.Id == Id; });
}

int32 FHoloProject::IndexOfComponent(const FGuid& Id) const
{
	return Components.IndexOfByPredicate([&Id](const FHoloComponent& C) { return C.Id == Id; });
}

bool FHoloProject::RemoveComponent(const FGuid& Id)
{
	const int32 Index = IndexOfComponent(Id);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	Components.RemoveAt(Index);
	Connections.RemoveAll([&Id](const FHoloConnection& C) { return C.FromComponent == Id || C.ToComponent == Id; });
	return true;
}

TArray<const FHoloConnection*> FHoloProject::ConnectionsFrom(const FGuid& Id) const
{
	TArray<const FHoloConnection*> Out;
	for (const FHoloConnection& C : Connections)
	{
		if (C.FromComponent == Id)
		{
			Out.Add(&C);
		}
	}
	return Out;
}

TArray<const FHoloConnection*> FHoloProject::ConnectionsTo(const FGuid& Id) const
{
	TArray<const FHoloConnection*> Out;
	for (const FHoloConnection& C : Connections)
	{
		if (C.ToComponent == Id)
		{
			Out.Add(&C);
		}
	}
	return Out;
}

FString HoloToFString(const std::string& S)
{
	return FString(UTF8_TO_TCHAR(S.c_str()));
}

std::string HoloToStd(const FString& S)
{
	return std::string(TCHAR_TO_UTF8(*S));
}

TArray<FHoloDiagnosticRecord> HoloToDiagnosticRecords(const holo::ValidationReport& Report)
{
	TArray<FHoloDiagnosticRecord> Out;
	for (const holo::Diagnostic& D : Report.Items)
	{
		FHoloDiagnosticRecord R;
		R.Severity = HoloToFString(holo::ToString(D.Severity));
		R.Code = HoloToFString(D.Code);
		R.Message = HoloToFString(D.Message);
		Out.Add(MoveTemp(R));
	}
	return Out;
}

#include "HoloResults.h"

const TCHAR* LexToString(EHoloRunKind Kind)
{
	switch (Kind)
	{
	case EHoloRunKind::RayTrace: return TEXT("ray_trace");
	case EHoloRunKind::WavePropagation: return TEXT("wave_propagation");
	case EHoloRunKind::CghGeneration: return TEXT("cgh_generation");
	case EHoloRunKind::FocalStack: return TEXT("focal_stack");
	case EHoloRunKind::LightField: return TEXT("light_field");
	case EHoloRunKind::MultiPlaneCgh: return TEXT("multi_plane_cgh");
	}
	return TEXT("unknown");
}
