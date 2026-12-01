#include "HoloEditHistory.h"

bool FHoloEditHistory::Apply(FHoloProject& Project, const FString& Label, TFunctionRef<bool(FHoloProject&)> Mutation)
{
	FEntry Entry;
	Entry.Label = Label;
	Entry.Before = Capture(Project);
	if (!Mutation(Project))
	{
		Restore(Project, Entry.Before);
		return false;
	}
	Entry.After = Capture(Project);
	if (Entry.After == Entry.Before)
	{
		return true;
	}
	Project.ModifiedUtc = FDateTime::UtcNow();
	UndoStack.Add(MoveTemp(Entry));
	if (UndoStack.Num() > MaxDepth)
	{
		UndoStack.RemoveAt(0);
	}
	RedoStack.Reset();
	return true;
}

bool FHoloEditHistory::Undo(FHoloProject& Project)
{
	if (!CanUndo())
	{
		return false;
	}
	FEntry Entry = UndoStack.Pop();
	Restore(Project, Entry.Before);
	RedoStack.Add(MoveTemp(Entry));
	return true;
}

bool FHoloEditHistory::Redo(FHoloProject& Project)
{
	if (!CanRedo())
	{
		return false;
	}
	FEntry Entry = RedoStack.Pop();
	Restore(Project, Entry.After);
	UndoStack.Add(MoveTemp(Entry));
	return true;
}
