#include "HoloComponentCatalog.h"

#include "HoloCoreModule.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include <cmath>

namespace HoloCatalogDetail
{
	static std::string S(const FString& F) { return HoloToStd(F); }

	static bool ReadOptional(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, TOptional<double>& Out)
	{
		double V = 0;
		if (O->TryGetNumberField(Key, V))
		{
			Out = V;
			return true;
		}
		return false;
	}

	static FString FormatNum(double V) { return FString::Printf(TEXT("%.6g"), V); }
}

FString FHoloParamDef::DescribeRange() const
{
	using namespace HoloCatalogDetail;
	FString Lo = TEXT("(-inf"), Hi = TEXT("+inf)");
	if (MinExclusive.IsSet()) { Lo = TEXT("(") + FormatNum(MinExclusive.GetValue()); }
	else if (Min.IsSet()) { Lo = TEXT("[") + FormatNum(Min.GetValue()); }
	if (MaxExclusive.IsSet()) { Hi = FormatNum(MaxExclusive.GetValue()) + TEXT(")"); }
	else if (Max.IsSet()) { Hi = FormatNum(Max.GetValue()) + TEXT("]"); }
	FString R = Lo + TEXT(", ") + Hi;
	if (!Unit.IsEmpty() && Unit != TEXT("relative") && Unit != TEXT("ratio")) { R += TEXT(" ") + Unit; }
	if (bNonZero) { R += TEXT(", non-zero"); }
	if (Type == EHoloParamType::Integer) { R += TEXT(", integer"); }
	return R;
}

const FHoloParamDef* FHoloComponentType::FindParam(const FString& ParamName) const
{
	return Parameters.FindByPredicate([&ParamName](const FHoloParamDef& D) { return D.Name == ParamName; });
}

const FHoloPortDef* FHoloComponentType::FindPort(const FString& PortName) const
{
	return Ports.FindByPredicate([&PortName](const FHoloPortDef& P) { return P.Name == PortName; });
}

bool FHoloComponentCatalog::LoadFromJsonString(const FString& Json, holo::ValidationReport& Report)
{
	using namespace HoloCatalogDetail;
	Types.Reset();
	IndexByTypeId.Reset();

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		Report.Error("catalog.parse", "The component catalogue is not valid JSON.");
		return false;
	}
	Root->TryGetStringField(TEXT("schema_version"), SchemaVersion);
	const TArray<TSharedPtr<FJsonValue>>* Components = nullptr;
	if (!Root->TryGetArrayField(TEXT("components"), Components))
	{
		Report.Error("catalog.components_missing", "The component catalogue has no 'components' array.");
		return false;
	}
	for (const TSharedPtr<FJsonValue>& V : *Components)
	{
		const TSharedPtr<FJsonObject> C = V.IsValid() ? V->AsObject() : nullptr;
		if (!C.IsValid())
		{
			Report.Error("catalog.component_invalid", "A catalogue entry is not an object.");
			continue;
		}
		FHoloComponentType T;
		C->TryGetStringField(TEXT("type_id"), T.TypeId);
		C->TryGetStringField(TEXT("name"), T.Name);
		C->TryGetStringField(TEXT("category"), T.Category);
		C->TryGetStringField(TEXT("description"), T.Description);
		C->TryGetStringField(TEXT("mesh"), T.Mesh);
		C->TryGetStringArrayField(TEXT("solvers"), T.Solvers);
		C->TryGetStringArrayField(TEXT("assumptions"), T.Assumptions);
		if (T.TypeId.IsEmpty() || IndexByTypeId.Contains(T.TypeId))
		{
			Report.Error("catalog.type_id", holo::Format("Catalogue entry has an empty or duplicate type_id '%s'.", S(T.TypeId).c_str()));
			continue;
		}
		const TArray<TSharedPtr<FJsonValue>>* Ports = nullptr;
		if (C->TryGetArrayField(TEXT("ports"), Ports))
		{
			for (const TSharedPtr<FJsonValue>& PV : *Ports)
			{
				const TSharedPtr<FJsonObject> PO = PV->AsObject();
				if (!PO.IsValid()) { continue; }
				FHoloPortDef P;
				PO->TryGetStringField(TEXT("name"), P.Name);
				FString Dir;
				PO->TryGetStringField(TEXT("direction"), Dir);
				P.bIsOutput = Dir == TEXT("out");
				T.Ports.Add(P);
			}
		}
		const TSharedPtr<FJsonObject>* Params = nullptr;
		if (C->TryGetObjectField(TEXT("parameters"), Params))
		{
			for (const auto& PP : (*Params)->Values)
			{
				const TSharedPtr<FJsonObject> PO = PP.Value->AsObject();
				if (!PO.IsValid()) { continue; }
				FHoloParamDef D;
				D.Name = FString(*PP.Key);
				FString Type;
				PO->TryGetStringField(TEXT("type"), Type);
				D.Type = Type == TEXT("integer") ? EHoloParamType::Integer : Type == TEXT("boolean") ? EHoloParamType::Boolean : Type == TEXT("string") ? EHoloParamType::String : EHoloParamType::Number;
				PO->TryGetStringField(TEXT("unit"), D.Unit);
				PO->TryGetStringField(TEXT("display_unit"), D.DisplayUnit);
				PO->TryGetStringField(TEXT("description"), D.Description);
				ReadOptional(PO, TEXT("min"), D.Min);
				ReadOptional(PO, TEXT("max"), D.Max);
				ReadOptional(PO, TEXT("min_exclusive"), D.MinExclusive);
				ReadOptional(PO, TEXT("max_exclusive"), D.MaxExclusive);
				PO->TryGetBoolField(TEXT("nonzero"), D.bNonZero);
				double Def = 0;
				bool bDef = false;
				FString DefS;
				if (D.Type == EHoloParamType::Boolean && PO->TryGetBoolField(TEXT("default"), bDef)) { D.Default = FHoloParamValue::MakeBool(bDef); }
				else if (D.Type == EHoloParamType::String && PO->TryGetStringField(TEXT("default"), DefS)) { D.Default = FHoloParamValue::MakeString(DefS); }
				else if (PO->TryGetNumberField(TEXT("default"), Def)) { D.Default = D.Type == EHoloParamType::Integer ? FHoloParamValue::MakeInteger(static_cast<int64>(Def)) : FHoloParamValue::MakeNumber(Def); }
				else { Report.Error("catalog.default_missing", holo::Format("%s.%s has no default value.", S(T.TypeId).c_str(), S(D.Name).c_str())); }
				T.Parameters.Add(D);
			}
		}
		const TArray<TSharedPtr<FJsonValue>>* Rules = nullptr;
		if (C->TryGetArrayField(TEXT("rules"), Rules))
		{
			for (const TSharedPtr<FJsonValue>& RV : *Rules)
			{
				const TSharedPtr<FJsonObject> RO = RV->AsObject();
				if (!RO.IsValid()) { continue; }
				FHoloParamRule R;
				RO->TryGetStringField(TEXT("rule"), R.Rule);
				RO->TryGetStringField(TEXT("a"), R.A);
				RO->TryGetStringField(TEXT("b"), R.B);
				RO->TryGetNumberField(TEXT("value"), R.Value);
				RO->TryGetStringField(TEXT("message"), R.Message);
				if (!T.FindParam(R.A) || !T.FindParam(R.B) || (R.Rule != TEXT("lt") && R.Rule != TEXT("sum_le") && R.Rule != TEXT("abs_gt")))
				{
					Report.Error("catalog.rule_invalid", holo::Format("%s has an invalid rule '%s' (%s, %s).", S(T.TypeId).c_str(), S(R.Rule).c_str(), S(R.A).c_str(), S(R.B).c_str()));
					continue;
				}
				T.Rules.Add(R);
			}
		}
		// Every default must satisfy its own definition: a catalogue that cannot produce a valid component is rejected.
		for (const FHoloParamDef& D : T.Parameters)
		{
			ValidateParam(D, D.Default, T.TypeId + TEXT(".") + D.Name + TEXT(" (default)"), Report);
		}
		IndexByTypeId.Add(T.TypeId, Types.Num());
		Types.Add(MoveTemp(T));
	}
	return !Report.HasErrors() && Types.Num() > 0;
}

bool FHoloComponentCatalog::LoadFromFile(const FString& Path, holo::ValidationReport& Report)
{
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		Report.Error("catalog.file", holo::Format("Cannot read the component catalogue at '%s'.", TCHAR_TO_UTF8(*Path)));
		return false;
	}
	return LoadFromJsonString(Json, Report);
}

const FHoloComponentCatalog& FHoloComponentCatalog::Get()
{
	static const FHoloComponentCatalog Instance = []()
	{
		FHoloComponentCatalog C;
		holo::ValidationReport Report;
		const FString Path = FPaths::Combine(FHoloCoreModule::GetPluginDataDir(), TEXT("optical_component_catalog.json"));
		if (!C.LoadFromFile(Path, Report))
		{
			UE_LOG(LogHoloCore, Error, TEXT("Component catalogue failed to load from %s:\n%s"), *Path, UTF8_TO_TCHAR(Report.ToText().c_str()));
		}
		else
		{
			UE_LOG(LogHoloCore, Log, TEXT("Component catalogue %s loaded: %d types"), *C.SchemaVersion, C.Types.Num());
		}
		return C;
	}();
	return Instance;
}

const FHoloComponentType* FHoloComponentCatalog::Find(const FString& TypeId) const
{
	const int32* Index = IndexByTypeId.Find(TypeId);
	return Index ? &Types[*Index] : nullptr;
}

bool FHoloComponentCatalog::MakeDefaultComponent(const FString& TypeId, FHoloComponent& Out) const
{
	const FHoloComponentType* T = Find(TypeId);
	if (!T)
	{
		return false;
	}
	Out = FHoloComponent();
	Out.Id = FGuid::NewGuid();
	Out.TypeId = TypeId;
	Out.Label = T->Name;
	for (const FHoloParamDef& D : T->Parameters)
	{
		Out.Parameters.Add(D.Name, D.Default);
	}
	return true;
}

void FHoloComponentCatalog::ValidateParam(const FHoloParamDef& Def, const FHoloParamValue& Value, const FString& Context, holo::ValidationReport& Report)
{
	using namespace HoloCatalogDetail;
	const std::string Ctx = S(Context);
	const bool bNumeric = Def.Type == EHoloParamType::Number || Def.Type == EHoloParamType::Integer;
	const bool bValueNumeric = Value.Type == EHoloParamType::Number || Value.Type == EHoloParamType::Integer;
	if (bNumeric != bValueNumeric || (!bNumeric && Def.Type != Value.Type))
	{
		Report.Error("param.type", holo::Format("%s has the wrong type.", Ctx.c_str()));
		return;
	}
	if (!bNumeric)
	{
		return;
	}
	const double V = Value.Number;
	if (!std::isfinite(V))
	{
		Report.Error("param.non_finite", holo::Format("%s must be a finite number.", Ctx.c_str()));
		return;
	}
	if (Def.Type == EHoloParamType::Integer && V != std::floor(V))
	{
		Report.Error("param.not_integer", holo::Format("%s must be a whole number (got %.6g).", Ctx.c_str(), V));
	}
	const bool bLow = (Def.Min.IsSet() && V < Def.Min.GetValue()) || (Def.MinExclusive.IsSet() && V <= Def.MinExclusive.GetValue());
	const bool bHigh = (Def.Max.IsSet() && V > Def.Max.GetValue()) || (Def.MaxExclusive.IsSet() && V >= Def.MaxExclusive.GetValue());
	if (bLow || bHigh)
	{
		Report.Error("param.out_of_range", holo::Format("%s = %.6g %s is outside the allowed range %s.", Ctx.c_str(), V, S(Def.Unit).c_str(), S(Def.DescribeRange()).c_str()));
	}
	if (Def.bNonZero && V == 0.0)
	{
		Report.Error("param.zero", holo::Format("%s must not be zero.", Ctx.c_str()));
	}
}

void FHoloComponentCatalog::ValidateComponent(FHoloComponent& Component, bool bFillMissing, holo::ValidationReport& Report) const
{
	using namespace HoloCatalogDetail;
	const std::string Label = S(Component.Label.IsEmpty() ? Component.TypeId : Component.Label);
	const FHoloComponentType* T = Find(Component.TypeId);
	if (!T)
	{
		Report.Error("component.unknown_type", holo::Format("Component '%s' has unknown type '%s'. Known types are listed in the component library.", Label.c_str(), S(Component.TypeId).c_str()));
		return;
	}
	if (!Component.Id.IsValid())
	{
		Report.Error("component.id", holo::Format("Component '%s' has no valid ID.", Label.c_str()));
	}
	if (Component.Label.Len() > 128)
	{
		Report.Error("component.label_length", holo::Format("Component label '%s...' is longer than 128 characters.", S(Component.Label.Left(32)).c_str()));
	}
	if (!Component.Transform.IsFinite())
	{
		Report.Error("component.transform_non_finite", holo::Format("Component '%s' has a non-finite position or rotation.", Label.c_str()));
	}
	else if (Component.Transform.PositionM.GetAbsMax() > 1000.0)
	{
		Report.Error("component.transform_range", holo::Format("Component '%s' is more than 1 km from the origin.", Label.c_str()));
	}
	for (const FHoloParamDef& D : T->Parameters)
	{
		const FHoloParamValue* V = Component.Parameters.Find(D.Name);
		if (!V)
		{
			if (bFillMissing)
			{
				Component.Parameters.Add(D.Name, D.Default);
				Report.Info("component.param_defaulted", holo::Format("%s.%s was missing and set to its default.", Label.c_str(), S(D.Name).c_str()));
			}
			else
			{
				Report.Error("component.param_missing", holo::Format("%s is missing parameter %s.", Label.c_str(), S(D.Name).c_str()));
			}
			continue;
		}
		ValidateParam(D, *V, Component.Label.IsEmpty() ? (Component.TypeId + TEXT(".") + D.Name) : (Component.Label + TEXT(".") + D.Name), Report);
	}
	for (const TPair<FString, FHoloParamValue>& P : Component.Parameters)
	{
		if (!T->FindParam(P.Key))
		{
			Report.Warn("component.param_unknown", holo::Format("%s has an unknown parameter '%s'; it is preserved but ignored by solvers.", Label.c_str(), S(P.Key).c_str()));
		}
	}
	for (const FHoloParamRule& R : T->Rules)
	{
		const double A = Component.GetNumber(R.A, std::nan(""));
		const double B = Component.GetNumber(R.B, std::nan(""));
		if (!std::isfinite(A) || !std::isfinite(B))
		{
			continue;
		}
		bool bOk = true;
		if (R.Rule == TEXT("lt")) { bOk = A < B; }
		else if (R.Rule == TEXT("sum_le")) { bOk = A + B <= R.Value + 1e-12; }
		else if (R.Rule == TEXT("abs_gt")) { bOk = std::fabs(A) > std::fabs(B); }
		if (!bOk)
		{
			Report.Error("component.rule", holo::Format("%s: %s", Label.c_str(), S(R.Message).c_str()));
		}
	}
}

void FHoloComponentCatalog::ValidateComponent(const FHoloComponent& Component, holo::ValidationReport& Report) const
{
	FHoloComponent Copy = Component;
	ValidateComponent(Copy, false, Report);
}
