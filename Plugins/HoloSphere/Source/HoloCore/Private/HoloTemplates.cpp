#include "HoloTemplates.h"

#include "Dom/JsonObject.h"
#include "HoloCoreModule.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace HoloTemplatesDetail
{
	static TSharedPtr<FJsonObject> Parse(const FString& Json)
	{
		TSharedPtr<FJsonObject> O;
		const TSharedRef<TJsonReader<TCHAR>> R = TJsonReaderFactory<TCHAR>::Create(Json);
		return (FJsonSerializer::Deserialize(R, O) && O.IsValid()) ? O : nullptr;
	}

	static void ReadGrid(const TSharedPtr<FJsonObject>& O, int32& W, int32& H, double& Pitch)
	{
		const TSharedPtr<FJsonObject>* G = nullptr;
		if (O->TryGetObjectField(TEXT("grid"), G))
		{
			(*G)->TryGetNumberField(TEXT("width"), W);
			(*G)->TryGetNumberField(TEXT("height"), H);
			(*G)->TryGetNumberField(TEXT("sample_pitch_m"), Pitch);
		}
	}
}

bool FHoloTemplateLibrary::LoadTemplatesFromJson(const FString& Json, holo::ValidationReport& Report)
{
	using namespace HoloTemplatesDetail;
	Templates.Reset();
	const TSharedPtr<FJsonObject> Root = Parse(Json);
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (!Root.IsValid() || !Root->TryGetArrayField(TEXT("templates"), Arr))
	{
		Report.Error("templates.parse", "experiment_templates.json is not valid.");
		return false;
	}
	for (const TSharedPtr<FJsonValue>& V : *Arr)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		if (!O.IsValid()) { continue; }
		FHoloExperimentTemplate T;
		O->TryGetStringField(TEXT("id"), T.Id);
		O->TryGetStringField(TEXT("name"), T.Name);
		O->TryGetStringField(TEXT("goal"), T.Goal);
		O->TryGetStringField(TEXT("solver"), T.Solver);
		O->TryGetStringField(TEXT("validation"), T.Validation);
		O->TryGetStringField(TEXT("reference"), T.Reference);
		O->TryGetStringArrayField(TEXT("required_components"), T.RequiredComponents);
		O->TryGetStringArrayField(TEXT("measurements"), T.Measurements);
		ReadGrid(O, T.GridWidth, T.GridHeight, T.GridPitchM);
		const TArray<TSharedPtr<FJsonValue>>* Layout = nullptr;
		if (O->TryGetArrayField(TEXT("default_layout"), Layout))
		{
			for (const TSharedPtr<FJsonValue>& LV : *Layout)
			{
				const TSharedPtr<FJsonObject> LO = LV->AsObject();
				if (!LO.IsValid()) { continue; }
				FHoloTemplateComponent C;
				LO->TryGetStringField(TEXT("type_id"), C.TypeId);
				LO->TryGetStringField(TEXT("label"), C.Label);
				const TArray<TSharedPtr<FJsonValue>>* Pos = nullptr;
				if (LO->TryGetArrayField(TEXT("position_m"), Pos) && Pos->Num() == 3)
				{
					C.PositionM = FVector3d((*Pos)[0]->AsNumber(), (*Pos)[1]->AsNumber(), (*Pos)[2]->AsNumber());
				}
				const TSharedPtr<FJsonObject>* Params = nullptr;
				if (LO->TryGetObjectField(TEXT("parameters"), Params))
				{
					for (const auto& KV : (*Params)->Values)
					{
						if (KV.Value.IsValid() && KV.Value->Type == EJson::Number) { C.Parameters.Add(FString(*KV.Key), KV.Value->AsNumber()); }
					}
				}
				T.Layout.Add(C);
			}
		}
		const TSharedPtr<FJsonObject>* Sweep = nullptr;
		if (O->TryGetObjectField(TEXT("sweep"), Sweep))
		{
			(*Sweep)->TryGetStringField(TEXT("parameter"), T.SweepParameter);
			const TArray<TSharedPtr<FJsonValue>>* Vals = nullptr;
			if ((*Sweep)->TryGetArrayField(TEXT("values"), Vals))
			{
				for (const TSharedPtr<FJsonValue>& SV : *Vals) { T.SweepValues.Add(SV->AsNumber()); }
			}
		}
		if (T.Id.IsEmpty() || FindTemplate(T.Id))
		{
			Report.Error("templates.id", "A template has an empty or duplicate id.");
			continue;
		}
		Templates.Add(MoveTemp(T));
	}
	return !Report.HasErrors();
}

bool FHoloTemplateLibrary::LoadPresetsFromJson(const FString& Json, holo::ValidationReport& Report)
{
	using namespace HoloTemplatesDetail;
	Presets.Reset();
	const TSharedPtr<FJsonObject> Root = Parse(Json);
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (!Root.IsValid() || !Root->TryGetArrayField(TEXT("presets"), Arr))
	{
		Report.Error("presets.parse", "simulation_presets.json is not valid.");
		return false;
	}
	for (const TSharedPtr<FJsonValue>& V : *Arr)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		if (!O.IsValid()) { continue; }
		FHoloSimulationPreset P;
		O->TryGetStringField(TEXT("id"), P.Id);
		O->TryGetStringField(TEXT("name"), P.Name);
		O->TryGetStringField(TEXT("solver"), P.Solver);
		O->TryGetNumberField(TEXT("wavelength_m"), P.WavelengthM);
		O->TryGetNumberField(TEXT("propagation_distance_m"), P.DistanceM);
		O->TryGetNumberField(TEXT("padding_factor"), P.PaddingFactor);
		O->TryGetStringField(TEXT("precision"), P.Precision);
		O->TryGetStringField(TEXT("notes"), P.Notes);
		ReadGrid(O, P.GridWidth, P.GridHeight, P.GridPitchM);
		Presets.Add(MoveTemp(P));
	}
	return !Report.HasErrors();
}

const FHoloTemplateLibrary& FHoloTemplateLibrary::Get()
{
	static const FHoloTemplateLibrary Instance = []()
	{
		FHoloTemplateLibrary L;
		holo::ValidationReport R;
		FString Json;
		const FString Dir = FHoloCoreModule::GetPluginDataDir();
		if (FFileHelper::LoadFileToString(Json, *FPaths::Combine(Dir, TEXT("experiment_templates.json")))) { L.LoadTemplatesFromJson(Json, R); }
		else { R.Error("templates.file", "experiment_templates.json not found."); }
		if (FFileHelper::LoadFileToString(Json, *FPaths::Combine(Dir, TEXT("simulation_presets.json")))) { L.LoadPresetsFromJson(Json, R); }
		else { R.Error("presets.file", "simulation_presets.json not found."); }
		if (R.HasErrors()) { UE_LOG(LogHoloCore, Error, TEXT("Template library:\n%s"), UTF8_TO_TCHAR(R.ToText().c_str())); }
		return L;
	}();
	return Instance;
}

const FHoloExperimentTemplate* FHoloTemplateLibrary::FindTemplate(const FString& Id) const
{
	return Templates.FindByPredicate([&Id](const FHoloExperimentTemplate& T) { return T.Id == Id; });
}

const FHoloSimulationPreset* FHoloTemplateLibrary::FindPreset(const FString& Id) const
{
	return Presets.FindByPredicate([&Id](const FHoloSimulationPreset& P) { return P.Id == Id; });
}

bool FHoloTemplateLibrary::CreateProject(const FString& TemplateId, const FHoloComponentCatalog& Catalog, FHoloProject& Out, holo::ValidationReport& Report) const
{
	const FHoloExperimentTemplate* T = FindTemplate(TemplateId);
	if (!T)
	{
		Report.Error("templates.unknown", holo::Format("Unknown experiment template '%s'.", TCHAR_TO_UTF8(*TemplateId)));
		return false;
	}
	for (const FString& Req : T->RequiredComponents)
	{
		if (!Catalog.Find(Req))
		{
			Report.Error("templates.missing_type", holo::Format("Template %s requires unknown component type '%s'.", TCHAR_TO_UTF8(*T->Id), TCHAR_TO_UTF8(*Req)));
		}
	}
	if (Report.HasErrors()) { return false; }
	FHoloProject P = FHoloProject::CreateNew(T->Name);
	P.Description = T->Goal;
	for (const FHoloTemplateComponent& TC : T->Layout)
	{
		FHoloComponent C;
		if (!Catalog.MakeDefaultComponent(TC.TypeId, C))
		{
			Report.Error("templates.missing_type", holo::Format("Template layout uses unknown type '%s'.", TCHAR_TO_UTF8(*TC.TypeId)));
			continue;
		}
		C.Label = TC.Label.IsEmpty() ? C.Label : TC.Label;
		C.Transform.PositionM = TC.PositionM;
		for (const TPair<FString, double>& KV : TC.Parameters)
		{
			const FHoloParamDef* Def = Catalog.Find(TC.TypeId)->FindParam(KV.Key);
			C.Parameters.Add(KV.Key, (Def && Def->Type == EHoloParamType::Integer) ? FHoloParamValue::MakeInteger(static_cast<int64>(KV.Value)) : FHoloParamValue::MakeNumber(KV.Value));
		}
		Catalog.ValidateComponent(C, Report);
		C.Metadata.Add(TEXT("template"), T->Id);
		P.Components.Add(C);
	}
	if (Report.HasErrors()) { return false; }
	Out = MoveTemp(P);
	return true;
}
