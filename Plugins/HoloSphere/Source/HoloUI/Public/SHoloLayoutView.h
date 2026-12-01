#pragma once

#include "CoreMinimal.h"
#include "HoloUIContext.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

/**
 * Top view of the optical bench (solver X to the right, +Y up, metres). Click to select, drag to move (snapped),
 * mouse wheel to zoom, right/middle drag to pan. Keyboard: arrows nudge, Shift x10, R / Shift+R rotate 90 degrees,
 * Delete removes, Tab cycles the selection, F fits the view, Esc clears the selection. Every edit goes through the
 * project service (validated, undoable) so the laboratory bench shows the same change.
 */
class HOLOUI_API SHoloLayoutView : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SHoloLayoutView) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, FHoloUIContextRef InContext);

	void FitToContent();

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(600.0f, 400.0f); }
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	FVector2f ToScreen(const FVector2D& M, const FVector2f& Size) const;
	FVector2D ToMetres(const FVector2f& S, const FVector2f& Size) const;
	FGuid HitTest(const FVector2f& Local, const FVector2f& Size) const;
	double SnapStep() const;
	void Nudge(const FVector3d& DeltaM);
	void Report(const holo::ValidationReport& R, const TCHAR* What) const;

	TSharedPtr<FHoloUIContext> Context;
	FVector2D CenterM = FVector2D(0.25, 0.0);
	double PixelsPerMetre = 1500.0;
	bool bFitted = false;

	bool bDragging = false;
	bool bPanning = false;
	FGuid DragId;
	FVector2D DragStartM;
	FVector3d DragOriginalPos;
	FVector3d DragPreviewPos;
	FVector2f LastMouse;
	FVector2D CursorM;
};
