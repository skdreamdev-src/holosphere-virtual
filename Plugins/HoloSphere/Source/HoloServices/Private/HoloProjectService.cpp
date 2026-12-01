#include "HoloProjectService.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HoloComponentCatalog.h"
#include "HoloLayout.h"
#include "HoloTemplates.h"
#include "HoloUnits.h"
#include "Misc/Paths.h"

FHoloProjectService::FHoloProjectService()
{
	Project = FHoloProject::CreateNew(TEXT("Untitled Project"));
}

FString FHoloProjectService::GetDisplayTitle() const
{
	const FString File = FilePath.IsEmpty() ? FString(TEXT("not saved")) : FPaths::GetCleanFilename(FilePath);
	return FString::Printf(TEXT("%s%s  (%s)%s"), *Project.Name, bDirty ? TEXT(" *") : TEXT(""), *File, Project.bReadOnlyNewerSchema ? TEXT(" [read-only]") : TEXT(""));
}

FString FHoloProjectService::GetDefaultProjectsDir()
{
	return FPaths::Combine(FPlatformProcess::UserDir(), TEXT("HOLOSPHERE VIRTUAL"), TEXT("Projects"));
}

void FHoloProjectService::Changed(EHoloProjectChange Change, bool bMakeDirty)
{
	if (bMakeDirty)
	{
		bDirty = true;
	}
	++Revision;
	OnChanged.Broadcast(Change);
}

void FHoloProjectService::NewProject(const FString& Name)
{
	Project = FHoloProject::CreateNew(Name);
	FilePath.Reset();
	History.Clear();
	bDirty = false;
	Select(FGuid());
	Changed(EHoloProjectChange::Created, false);
}

bool FHoloProjectService::NewFromTemplate(const FString& TemplateId, holo::ValidationReport& Report)
{
	FHoloProject P;
	if (!FHoloTemplateLibrary::Get().CreateProject(TemplateId, FHoloComponentCatalog::Get(), P, Report))
	{
		LastReport = Report;
		return false;
	}
	FHoloLayoutOps::AutoConnectChain(P, FHoloComponentCatalog::Get(), Report);
	Project = MoveTemp(P);
	FilePath.Reset();
	History.Clear();
	bDirty = true;
	Select(FGuid());
	LastReport = Report;
	Changed(EHoloProjectChange::Created, true);
	return true;
}

FHoloLoadResult FHoloProjectService::Open(const FString& Path)
{
	FHoloProject Loaded;
	FHoloLoadResult R = FHoloProjectSerializer::LoadFromFile(Path, Loaded, FHoloComponentCatalog::Get());
	LastReport = R.Report;
	if (R.bSuccess)
	{
		Project = MoveTemp(Loaded);
		FilePath = Path;
		History.Clear();
		bDirty = R.bMigrated;
		Select(FGuid());
		Changed(EHoloProjectChange::Opened, false);
	}
	return R;
}

bool FHoloProjectService::Save(holo::ValidationReport& Report)
{
	if (FilePath.IsEmpty())
	{
		Report.Error("save.no_path", "This project has not been saved yet. Use Save As and choose a name.");
		LastReport = Report;
		return false;
	}
	return SaveAs(FilePath, Report);
}

bool FHoloProjectService::SaveAs(const FString& Path, holo::ValidationReport& Report)
{
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), /*Tree*/ true);
	FHoloProject ToSave = Project;
	ToSave.ModifiedUtc = FDateTime::UtcNow();
	// "Save As" is the documented way to convert a read-only (newer-schema) project into the current format.
	ToSave.bReadOnlyNewerSchema = false;
	const bool bOk = FHoloProjectSerializer::SaveToFile(ToSave, Path, FHoloComponentCatalog::Get(), Report);
	LastReport = Report;
	if (bOk)
	{
		Project.ModifiedUtc = ToSave.ModifiedUtc;
		Project.bReadOnlyNewerSchema = false;
		FilePath = Path;
		bDirty = false;
		Changed(EHoloProjectChange::Saved, false);
	}
	return bOk;
}

bool FHoloProjectService::Autosave(const FString& Dir, holo::ValidationReport& Report)
{
	if (!bDirty)
	{
		return true;
	}
	IFileManager::Get().MakeDirectory(*Dir, true);
	const FString Path = FPaths::Combine(Dir, Project.ProjectId.ToString(EGuidFormats::DigitsWithHyphensLower) + TEXT(".autosave.holo.json"));
	FHoloProject Copy = Project;
	Copy.bReadOnlyNewerSchema = false;
	return FHoloProjectSerializer::SaveToFile(Copy, Path, FHoloComponentCatalog::Get(), Report);
}

void FHoloProjectService::Close()
{
	NewProject(TEXT("Untitled Project"));
	Changed(EHoloProjectChange::Closed, false);
}

bool FHoloProjectService::Edit(const FString& Label, TFunctionRef<bool(FHoloProject&, holo::ValidationReport&)> Mutation, holo::ValidationReport& Report)
{
	if (Project.bReadOnlyNewerSchema)
	{
		Report.Error("edit.read_only", "This project is read-only because it was written by a newer version. Use Save As to create an editable copy.");
		LastReport = Report;
		return false;
	}
	const bool bApplied = History.Apply(Project, Label, [&](FHoloProject& P)
	{
		holo::ValidationReport Local;
		if (!Mutation(P, Local) || Local.HasErrors())
		{
			Report.Append(Local);
			return false;
		}
		const holo::ValidationReport V = FHoloProjectSerializer::Validate(P, FHoloComponentCatalog::Get());
		Report.Append(Local);
		Report.Append(V);
		return !V.HasErrors();
	});
	LastReport = Report;
	if (bApplied)
	{
		if (Selection.IsValid() && !Project.FindComponent(Selection))
		{
			Select(FGuid());
		}
		Changed(EHoloProjectChange::Edited, true);
	}
	return bApplied;
}

FGuid FHoloProjectService::AddComponent(const FString& TypeId, const FVector3d& PositionM, holo::ValidationReport& Report)
{
	FGuid NewId;
	const FHoloComponentType* T = FHoloComponentCatalog::Get().Find(TypeId);
	Edit(FString::Printf(TEXT("Add %s"), T ? *T->Name : *TypeId), [&](FHoloProject& P, holo::ValidationReport& R)
	{
		NewId = FHoloLayoutOps::AddComponent(P, FHoloComponentCatalog::Get(), TypeId, PositionM);
		if (!NewId.IsValid())
		{
			R.Error("component.unknown_type", holo::Format("Unknown component type '%s'.", TCHAR_TO_UTF8(*TypeId)));
			return false;
		}
		return true;
	}, Report);
	if (NewId.IsValid() && Project.FindComponent(NewId))
	{
		Select(NewId);
		return NewId;
	}
	return FGuid();
}

bool FHoloProjectService::RemoveComponent(const FGuid& Id, holo::ValidationReport& Report)
{
	const FHoloComponent* C = Project.FindComponent(Id);
	const FString Label = C ? C->Label : FString();
	return Edit(FString::Printf(TEXT("Delete %s"), *Label), [&](FHoloProject& P, holo::ValidationReport& R)
	{
		if (!P.RemoveComponent(Id))
		{
			R.Error("component.not_found", "The component no longer exists.");
			return false;
		}
		return true;
	}, Report);
}

bool FHoloProjectService::SetParameter(const FGuid& Id, const FString& Name, const FHoloParamValue& Value, holo::ValidationReport& Report)
{
	return Edit(FString::Printf(TEXT("Set %s"), *Name), [&](FHoloProject& P, holo::ValidationReport& R)
	{
		FHoloComponent* C = P.FindComponent(Id);
		if (!C)
		{
			R.Error("component.not_found", "The component no longer exists.");
			return false;
		}
		const FHoloComponentType* T = FHoloComponentCatalog::Get().Find(C->TypeId);
		const FHoloParamDef* Def = T ? T->FindParam(Name) : nullptr;
		if (!Def)
		{
			R.Error("param.unknown", holo::Format("'%s' has no parameter '%s'.", TCHAR_TO_UTF8(*C->Label), TCHAR_TO_UTF8(*Name)));
			return false;
		}
		FHoloParamValue V = Value;
		if (Def->Type == EHoloParamType::Integer && V.Type == EHoloParamType::Number) { V.Type = EHoloParamType::Integer; }
		C->Parameters.Add(Name, V);
		return true;
	}, Report);
}

bool FHoloProjectService::SetParameterFromText(const FGuid& Id, const FString& Name, const FString& Text, holo::ValidationReport& Report)
{
	const FHoloComponent* C = Project.FindComponent(Id);
	const FHoloComponentType* T = C ? FHoloComponentCatalog::Get().Find(C->TypeId) : nullptr;
	const FHoloParamDef* Def = T ? T->FindParam(Name) : nullptr;
	if (!Def)
	{
		Report.Error("param.unknown", holo::Format("Unknown parameter '%s'.", TCHAR_TO_UTF8(*Name)));
		LastReport = Report;
		return false;
	}
	if (Def->Type == EHoloParamType::Boolean)
	{
		const FString L = Text.TrimStartAndEnd().ToLower();
		if (L != TEXT("true") && L != TEXT("false"))
		{
			Report.Error("param.parse", "Enter true or false.");
			LastReport = Report;
			return false;
		}
		return SetParameter(Id, Name, FHoloParamValue::MakeBool(L == TEXT("true")), Report);
	}
	if (Def->Type == EHoloParamType::String)
	{
		return SetParameter(Id, Name, FHoloParamValue::MakeString(Text), Report);
	}
	double SI = 0.0;
	FString Error;
	if (!FHoloUnits::Parse(Text, Def->DisplayUnit, Def->Unit, SI, Error))
	{
		Report.Error("param.parse", holo::Format("%s: %s", TCHAR_TO_UTF8(*Name), TCHAR_TO_UTF8(*Error)));
		LastReport = Report;
		return false;
	}
	return SetParameter(Id, Name, Def->Type == EHoloParamType::Integer ? FHoloParamValue{ EHoloParamType::Integer, SI, false, FString() } : FHoloParamValue::MakeNumber(SI), Report);
}

bool FHoloProjectService::SetTransform(const FGuid& Id, const FHoloTransform& Transform, holo::ValidationReport& Report)
{
	return Edit(TEXT("Move"), [&](FHoloProject& P, holo::ValidationReport& R)
	{
		FHoloComponent* C = P.FindComponent(Id);
		if (!C) { R.Error("component.not_found", "The component no longer exists."); return false; }
		C->Transform = Transform;
		return true;
	}, Report);
}

bool FHoloProjectService::SetLabel(const FGuid& Id, const FString& Label, holo::ValidationReport& Report)
{
	return Edit(TEXT("Rename component"), [&](FHoloProject& P, holo::ValidationReport& R)
	{
		FHoloComponent* C = P.FindComponent(Id);
		if (!C) { R.Error("component.not_found", "The component no longer exists."); return false; }
		C->Label = Label.TrimStartAndEnd();
		return true;
	}, Report);
}

bool FHoloProjectService::SetEnabled(const FGuid& Id, bool bEnabled, holo::ValidationReport& Report)
{
	return Edit(bEnabled ? TEXT("Enable") : TEXT("Disable"), [&](FHoloProject& P, holo::ValidationReport& R)
	{
		FHoloComponent* C = P.FindComponent(Id);
		if (!C) { R.Error("component.not_found", "The component no longer exists."); return false; }
		C->bEnabled = bEnabled;
		return true;
	}, Report);
}

bool FHoloProjectService::Connect(const FGuid& From, const FString& FromPort, const FGuid& To, const FString& ToPort, holo::ValidationReport& Report)
{
	return Edit(TEXT("Connect"), [&](FHoloProject& P, holo::ValidationReport& R)
	{
		return FHoloLayoutOps::Connect(P, FHoloComponentCatalog::Get(), From, FromPort, To, ToPort, R);
	}, Report);
}

bool FHoloProjectService::AutoConnect(holo::ValidationReport& Report)
{
	return Edit(TEXT("Auto-connect"), [&](FHoloProject& P, holo::ValidationReport& R)
	{
		return FHoloLayoutOps::AutoConnectChain(P, FHoloComponentCatalog::Get(), R);
	}, Report);
}

bool FHoloProjectService::Rename(const FString& Name, holo::ValidationReport& Report)
{
	return Edit(TEXT("Rename project"), [&](FHoloProject& P, holo::ValidationReport&)
	{
		P.Name = Name.TrimStartAndEnd();
		return true;
	}, Report);
}

bool FHoloProjectService::Undo()
{
	if (!History.Undo(Project))
	{
		return false;
	}
	if (Selection.IsValid() && !Project.FindComponent(Selection)) { Select(FGuid()); }
	Changed(EHoloProjectChange::UndoRedo, true);
	return true;
}

bool FHoloProjectService::Redo()
{
	if (!History.Redo(Project))
	{
		return false;
	}
	if (Selection.IsValid() && !Project.FindComponent(Selection)) { Select(FGuid()); }
	Changed(EHoloProjectChange::UndoRedo, true);
	return true;
}

void FHoloProjectService::AddExperimentRecord(const FHoloExperimentRecord& Record)
{
	Project.Experiments.Add(Record);
	Changed(EHoloProjectChange::ExperimentsChanged, true);
}

const FHoloExperimentRecord* FHoloProjectService::FindExperiment(const FGuid& Id) const
{
	return Project.Experiments.FindByPredicate([&Id](const FHoloExperimentRecord& E) { return E.Id == Id; });
}

void FHoloProjectService::Select(const FGuid& Id)
{
	if (Selection == Id)
	{
		return;
	}
	Selection = Id;
	OnSelectionChanged.Broadcast(Selection);
}
