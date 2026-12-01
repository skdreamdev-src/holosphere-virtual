#pragma once

#include "CoreMinimal.h"
#include "HoloEditHistory.h"
#include "HoloProjectModel.h"
#include "HoloProjectSerializer.h"
#include "Science/HoloDiagnostics.h"

enum class EHoloProjectChange : uint8
{
	Created,
	Opened,
	Closed,
	Edited,
	UndoRedo,
	Saved,
	ExperimentsChanged
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnHoloProjectChanged, EHoloProjectChange);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnHoloSelectionChanged, const FGuid&);

/**
 * The single owner of the open project (UHoloProjectSubsystem::Get()->Service). Desktop panels and lab actors call
 * the same methods, so both modes always show the same data (PROJECT_RULES #3). Every design edit is validated
 * before commit and recorded for undo/redo; experiment records are append-only and never touched by undo.
 * Game-thread only.
 */
class HOLOSERVICES_API FHoloProjectService : public TSharedFromThis<FHoloProjectService>
{
public:
	FHoloProjectService();

	const FHoloProject& GetProject() const { return Project; }
	const FString& GetFilePath() const { return FilePath; }
	bool IsDirty() const { return bDirty; }
	uint64 GetRevision() const { return Revision; }
	FString GetDisplayTitle() const;

	// Lifecycle -----------------------------------------------------------------------------------------------
	void NewProject(const FString& Name);
	bool NewFromTemplate(const FString& TemplateId, holo::ValidationReport& Report);
	FHoloLoadResult Open(const FString& Path);
	bool Save(holo::ValidationReport& Report);
	bool SaveAs(const FString& Path, holo::ValidationReport& Report);
	/** Writes <Dir>/<project-id>.autosave.holo.json when dirty; never changes FilePath or the dirty flag. */
	bool Autosave(const FString& Dir, holo::ValidationReport& Report);
	void Close();

	/** Default folder for user projects: <Documents>/HOLOSPHERE VIRTUAL/Projects. */
	static FString GetDefaultProjectsDir();

	// Design edits (validated, undoable) -----------------------------------------------------------------------
	/** Generic validated edit. The mutation may add diagnostics; any error (from it or validation) rolls back. */
	bool Edit(const FString& Label, TFunctionRef<bool(FHoloProject&, holo::ValidationReport&)> Mutation, holo::ValidationReport& Report);

	FGuid AddComponent(const FString& TypeId, const FVector3d& PositionM, holo::ValidationReport& Report);
	bool RemoveComponent(const FGuid& Id, holo::ValidationReport& Report);
	bool SetParameter(const FGuid& Id, const FString& Name, const FHoloParamValue& Value, holo::ValidationReport& Report);
	/** Parses user text with units (e.g. "532 nm") using the catalogue's display unit, then SetParameter. */
	bool SetParameterFromText(const FGuid& Id, const FString& Name, const FString& Text, holo::ValidationReport& Report);
	bool SetTransform(const FGuid& Id, const FHoloTransform& Transform, holo::ValidationReport& Report);
	bool SetLabel(const FGuid& Id, const FString& Label, holo::ValidationReport& Report);
	bool SetEnabled(const FGuid& Id, bool bEnabled, holo::ValidationReport& Report);
	bool Connect(const FGuid& From, const FString& FromPort, const FGuid& To, const FString& ToPort, holo::ValidationReport& Report);
	bool AutoConnect(holo::ValidationReport& Report);
	bool Rename(const FString& Name, holo::ValidationReport& Report);

	bool Undo();
	bool Redo();
	bool CanUndo() const { return History.CanUndo(); }
	bool CanRedo() const { return History.CanRedo(); }
	FString GetUndoLabel() const { return History.GetUndoLabel(); }
	FString GetRedoLabel() const { return History.GetRedoLabel(); }

	// Experiment records (append-only) ----------------------------------------------------------------------
	void AddExperimentRecord(const FHoloExperimentRecord& Record);
	const FHoloExperimentRecord* FindExperiment(const FGuid& Id) const;

	// Canonical selection shared by desktop and lab ---------------------------------------------------------
	void Select(const FGuid& Id);
	const FGuid& GetSelection() const { return Selection; }

	FOnHoloProjectChanged OnChanged;
	FOnHoloSelectionChanged OnSelectionChanged;

	/** Last edit/save diagnostics, shown by the Diagnostics panel. */
	const holo::ValidationReport& GetLastReport() const { return LastReport; }

private:
	void Changed(EHoloProjectChange Change, bool bMakeDirty);

	FHoloProject Project;
	FString FilePath;
	bool bDirty = false;
	uint64 Revision = 0;
	FHoloEditHistory History;
	FGuid Selection;
	holo::ValidationReport LastReport;
};
