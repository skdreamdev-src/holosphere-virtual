#pragma once

#include "CoreMinimal.h"
#include "HoloProjectModel.h"

/**
 * Undo/redo for design edits (DESKTOP_UI_DESIGN: undo/redo must include meaningful edits and must not corrupt
 * simulation snapshots). Snapshot-based: each entry stores the design (name, components, connections) before and
 * after the edit. Experiment records are never captured or restored, so undo cannot alter recorded results.
 */
class HOLOCORE_API FHoloEditHistory
{
public:
	explicit FHoloEditHistory(int32 InMaxDepth = 256) : MaxDepth(FMath::Max(1, InMaxDepth)) {}

	/**
	 * Applies Mutation to Project. If Mutation returns false the project is restored and nothing is recorded.
	 * If nothing changed, nothing is recorded. Clears the redo stack on success.
	 */
	bool Apply(FHoloProject& Project, const FString& Label, TFunctionRef<bool(FHoloProject&)> Mutation);

	bool Undo(FHoloProject& Project);
	bool Redo(FHoloProject& Project);
	bool CanUndo() const { return UndoStack.Num() > 0; }
	bool CanRedo() const { return RedoStack.Num() > 0; }
	FString GetUndoLabel() const { return CanUndo() ? UndoStack.Last().Label : FString(); }
	FString GetRedoLabel() const { return CanRedo() ? RedoStack.Last().Label : FString(); }
	int32 NumUndo() const { return UndoStack.Num(); }
	int32 NumRedo() const { return RedoStack.Num(); }
	void Clear() { UndoStack.Reset(); RedoStack.Reset(); }

private:
	struct FDesign
	{
		FString Name;
		FString Description;
		TArray<FHoloComponent> Components;
		TArray<FHoloConnection> Connections;
		bool operator==(const FDesign& O) const { return Name == O.Name && Description == O.Description && Components == O.Components && Connections == O.Connections; }
	};
	struct FEntry
	{
		FString Label;
		FDesign Before;
		FDesign After;
	};
	static FDesign Capture(const FHoloProject& P) { return { P.Name, P.Description, P.Components, P.Connections }; }
	static void Restore(FHoloProject& P, const FDesign& D) { P.Name = D.Name; P.Description = D.Description; P.Components = D.Components; P.Connections = D.Connections; P.ModifiedUtc = FDateTime::UtcNow(); }

	int32 MaxDepth;
	TArray<FEntry> UndoStack;
	TArray<FEntry> RedoStack;
};
