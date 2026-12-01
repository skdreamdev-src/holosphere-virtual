#include "SHoloLayoutView.h"

#include "HoloComponentCatalog.h"
#include "HoloLayout.h"
#include "HoloPaint.h"
#include "HoloUIStyle.h"
#include "InputCoreTypes.h"

#include <cmath>

namespace HoloLayoutViewDetail
{
	static FVector2D Axis2D(const FHoloComponent& C)
	{
		const holo::Vec3 A = C.Transform.GetAxis();
		FVector2D D(A.X, A.Y);
		return D.SizeSquared() > 1e-12 ? D.GetSafeNormal() : FVector2D(1, 0);
	}
}

void SHoloLayoutView::Construct(const FArguments& InArgs, FHoloUIContextRef InContext)
{
	Context = InContext;
	SetCanTick(false);
}

double SHoloLayoutView::SnapStep() const
{
	const UHoloUserSettings* S = Context->GetSettings();
	return S ? S->LayoutSnapMetres : 0.005;
}

FVector2f SHoloLayoutView::ToScreen(const FVector2D& M, const FVector2f& Size) const
{
	return FVector2f(Size.X * 0.5f + static_cast<float>((M.X - CenterM.X) * PixelsPerMetre), Size.Y * 0.5f - static_cast<float>((M.Y - CenterM.Y) * PixelsPerMetre));
}

FVector2D SHoloLayoutView::ToMetres(const FVector2f& S, const FVector2f& Size) const
{
	return FVector2D(CenterM.X + (S.X - Size.X * 0.5f) / PixelsPerMetre, CenterM.Y - (S.Y - Size.Y * 0.5f) / PixelsPerMetre);
}

void SHoloLayoutView::FitToContent()
{
	const FHoloProject& P = Context->Project->GetProject();
	if (P.Components.Num() == 0)
	{
		CenterM = FVector2D(0.25, 0.0);
		PixelsPerMetre = 1500.0;
		return;
	}
	FBox2D B(ForceInit);
	for (const FHoloComponent& C : P.Components) { B += FVector2D(C.Transform.PositionM.X, C.Transform.PositionM.Y); }
	CenterM = B.GetCenter();
	const FVector2D Extent = B.GetSize() + FVector2D(0.05, 0.05);
	const FVector2f Size = FVector2f(GetCachedGeometry().GetLocalSize());
	const double Sx = Size.X > 10 ? (Size.X * 0.85) / Extent.X : 1500.0;
	const double Sy = Size.Y > 10 ? (Size.Y * 0.85) / Extent.Y : 1500.0;
	PixelsPerMetre = FMath::Clamp(FMath::Min(Sx, Sy), 50.0, 2.0e6);
	bFitted = true;
}

FGuid SHoloLayoutView::HitTest(const FVector2f& Local, const FVector2f& Size) const
{
	FGuid Best;
	float BestD = 14.0f;
	for (const FHoloComponent& C : Context->Project->GetProject().Components)
	{
		const FVector2f S = ToScreen(FVector2D(C.Transform.PositionM.X, C.Transform.PositionM.Y), Size);
		const float D = (S - Local).Size();
		if (D < BestD)
		{
			BestD = D;
			Best = C.Id;
		}
	}
	return Best;
}

int32 SHoloLayoutView::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	using namespace HoloPaint;
	using namespace HoloLayoutViewDetail;
	const FVector2f Size = FVector2f(G.GetLocalSize());
	if (!bFitted && Size.X > 10)
	{
		const_cast<SHoloLayoutView*>(this)->FitToContent();
	}
	Box(Out, Layer, G, FVector2f(0, 0), Size, FHoloUIStyle::Background());

	// Grid with 1-2-5 spacing (>= 40 px).
	const double TargetM = 40.0 / PixelsPerMetre;
	const double Mag = std::pow(10.0, std::floor(std::log10(TargetM)));
	double Step = Mag;
	for (const double M : { 1.0, 2.0, 5.0, 10.0 }) { if (M * Mag >= TargetM) { Step = M * Mag; break; } }
	const FVector2D Min = ToMetres(FVector2f(0, Size.Y), Size), Max = ToMetres(FVector2f(Size.X, 0), Size);
	const FLinearColor GridC = FHoloUIStyle::Border() * FLinearColor(1, 1, 1, 0.6f);
	for (double X = std::floor(Min.X / Step) * Step; X <= Max.X; X += Step)
	{
		const float Sx = ToScreen(FVector2D(X, 0), Size).X;
		Line(Out, Layer + 1, G, { FVector2f(Sx, 0), FVector2f(Sx, Size.Y) }, GridC, 1.0f);
	}
	for (double Y = std::floor(Min.Y / Step) * Step; Y <= Max.Y; Y += Step)
	{
		const float Sy = ToScreen(FVector2D(0, Y), Size).Y;
		Line(Out, Layer + 1, G, { FVector2f(0, Sy), FVector2f(Size.X, Sy) }, GridC, 1.0f);
	}

	const FHoloProject& P = Context->Project->GetProject();
	const FHoloComponentCatalog& Cat = FHoloComponentCatalog::Get();
	const FGuid Selected = Context->Project->GetSelection();

	// Source axes.
	for (const FHoloComponent& C : P.Components)
	{
		const FHoloComponentType* T = Cat.Find(C.TypeId);
		if (!T || !T->IsSource() || !C.bEnabled) { continue; }
		const FVector2D O(C.Transform.PositionM.X, C.Transform.PositionM.Y);
		const FVector2D A = Axis2D(C);
		Line(Out, Layer + 2, G, { ToScreen(O, Size), ToScreen(O + A * 10.0, Size) }, FHoloUIStyle::Accent() * FLinearColor(1, 1, 1, 0.35f), 1.0f);
	}

	// Rays of the active ray-trace result (projected on the bench plane).
	if (Context->Experiments.IsValid())
	{
		const TSharedPtr<const FHoloRunResult> R = Context->Experiments->GetActiveResult();
		if (R.IsValid() && R->Rays.Num() > 0)
		{
			const holo::viz::EColormap Map = Context->GetColormap();
			const int32 MaxDraw = FMath::Min(R->Rays.Num(), 20000);
			for (int32 I = 0; I < MaxDraw; ++I)
			{
				const FHoloRaySegmentView& S = R->Rays[I];
				const holo::viz::Rgb8 C = holo::viz::Sample(Map, 0.15 + 0.85 * S.RelativePower);
				Line(Out, Layer + 3, G, { ToScreen(FVector2D(S.StartM.X, S.StartM.Y), Size), ToScreen(FVector2D(S.EndM.X, S.EndM.Y), Size) }, FLinearColor(FColor(C.R, C.G, C.B, 200)), 1.0f);
			}
		}
	}

	// Connections.
	for (const FHoloConnection& Conn : P.Connections)
	{
		const FHoloComponent* A = P.FindComponent(Conn.FromComponent);
		const FHoloComponent* B = P.FindComponent(Conn.ToComponent);
		if (!A || !B) { continue; }
		const FVector2f Sa = ToScreen(FVector2D(A->Transform.PositionM.X, A->Transform.PositionM.Y), Size);
		const FVector2f Sb = ToScreen(FVector2D(B->Transform.PositionM.X, B->Transform.PositionM.Y), Size);
		const FVector2f D = (Sb - Sa).GetSafeNormal();
		const FVector2f N(-D.Y, D.X);
		const FVector2f Tip = Sb - D * 12.0f;
		const FLinearColor C = FHoloUIStyle::Teal * FLinearColor(1, 1, 1, 0.8f);
		Line(Out, Layer + 4, G, { Sa + D * 12.0f, Tip }, C, 1.0f);
		Line(Out, Layer + 4, G, { Tip - D * 6.0f + N * 4.0f, Tip, Tip - D * 6.0f - N * 4.0f }, C, 1.0f);
	}

	// Components.
	const FSlateFontInfo LabelFont = FHoloUIStyle::Font(8);
	for (const FHoloComponent& C : P.Components)
	{
		const FHoloComponentType* T = Cat.Find(C.TypeId);
		const FVector3d Pos3 = (bDragging && C.Id == DragId) ? DragPreviewPos : C.Transform.PositionM;
		const FVector2f S = ToScreen(FVector2D(Pos3.X, Pos3.Y), Size);
		const FVector2D A2 = Axis2D(C);
		const FVector2f A(static_cast<float>(A2.X), static_cast<float>(-A2.Y)); // screen y is down
		const FVector2f N(-A.Y, A.X);
		const double Radius = C.GetNumber(TEXT("aperture_radius_m"), C.GetNumber(TEXT("radius_m"), C.GetNumber(TEXT("height_m"), 0.006) * 0.5));
		const float H = FMath::Clamp(static_cast<float>(Radius * PixelsPerMetre), 7.0f, 40.0f);
		FLinearColor Col = FHoloUIStyle::Text();
		if (!C.bEnabled) { Col = FHoloUIStyle::TextDim() * FLinearColor(1, 1, 1, 0.5f); }
		const FString Category = T ? T->Category : FString();
		if (Category == TEXT("Lens"))
		{
			const bool bPositive = C.GetNumber(TEXT("focal_length_m"), 1.0) > 0;
			Line(Out, Layer + 5, G, { S - N * H, S + N * H }, Col, 2.0f);
			const float Dir = bPositive ? 1.0f : -1.0f;
			Line(Out, Layer + 5, G, { S + N * H - A * 4.0f - N * (4.0f * Dir), S + N * H, S + N * H + A * 4.0f - N * (4.0f * Dir) }, Col, 2.0f);
			Line(Out, Layer + 5, G, { S - N * H - A * 4.0f + N * (4.0f * Dir), S - N * H, S - N * H + A * 4.0f + N * (4.0f * Dir) }, Col, 2.0f);
		}
		else if (Category == TEXT("Mirror"))
		{
			Line(Out, Layer + 5, G, { S - N * H, S + N * H }, Col, 3.0f);
			for (float K = -H; K <= H; K += 5.0f) { Line(Out, Layer + 5, G, { S + N * K, S + N * K + (A - N) * 4.0f }, Col, 1.0f); }
		}
		else if (Category == TEXT("Aperture"))
		{
			const float Gap = FMath::Clamp(static_cast<float>(C.GetNumber(TEXT("radius_m"), C.GetNumber(TEXT("width_m"), C.GetNumber(TEXT("slit_separation_m"), 0.0005)) * 0.5) * PixelsPerMetre), 2.0f, H - 2.0f);
			Line(Out, Layer + 5, G, { S + N * Gap, S + N * (H + 6.0f) }, Col, 3.0f);
			Line(Out, Layer + 5, G, { S - N * Gap, S - N * (H + 6.0f) }, Col, 3.0f);
		}
		else if (Category == TEXT("Beam Splitter"))
		{
			const FVector2f U = (A + N).GetSafeNormal() * H, V = (A - N).GetSafeNormal() * H;
			Line(Out, Layer + 5, G, { S + U, S + V, S - U, S - V, S + U }, Col, 1.5f);
			Line(Out, Layer + 5, G, { S + U, S - U }, Col, 1.5f);
		}
		else if (Category == TEXT("Grating"))
		{
			for (float K = -H; K < H; K += 4.0f) { Line(Out, Layer + 5, G, { S + N * K, S + N * (K + 2.0f) }, Col, 2.5f); }
		}
		else if (Category == TEXT("Modulator"))
		{
			Line(Out, Layer + 5, G, { S - N * H - A * 3.0f, S + N * H - A * 3.0f, S + N * H + A * 3.0f, S - N * H + A * 3.0f, S - N * H - A * 3.0f }, Col, 1.5f);
		}
		else if (Category == TEXT("Source"))
		{
			Line(Out, Layer + 5, G, { S - N * 6.0f - A * 16.0f, S + N * 6.0f - A * 16.0f, S + N * 6.0f, S - N * 6.0f, S - N * 6.0f - A * 16.0f }, FHoloUIStyle::Amber, 1.5f);
			Line(Out, Layer + 5, G, { S, S + A * 14.0f }, FHoloUIStyle::Amber, 2.0f);
			Line(Out, Layer + 5, G, { S + A * 9.0f + N * 4.0f, S + A * 14.0f, S + A * 9.0f - N * 4.0f }, FHoloUIStyle::Amber, 2.0f);
		}
		else // sensors and observation planes
		{
			Line(Out, Layer + 5, G, { S - N * H, S + N * H, S + N * H + A * 5.0f, S - N * H + A * 5.0f, S - N * H }, Col, 2.0f);
		}
		if (C.Id == Selected)
		{
			RectOutline(Out, Layer + 6, G, S - FVector2f(H + 8, H + 8), S + FVector2f(H + 8, H + 8), FHoloUIStyle::Accent(), 1.5f);
		}
		Text(Out, Layer + 6, G, S + FVector2f(-30.0f, H + 8.0f), C.Label + (C.bEnabled ? TEXT("") : TEXT(" (disabled)")), LabelFont, Col);
	}

	// Scale bar and cursor readout.
	const float BarPx = static_cast<float>(Step * PixelsPerMetre);
	Line(Out, Layer + 7, G, { FVector2f(12, Size.Y - 14), FVector2f(12 + BarPx, Size.Y - 14) }, FHoloUIStyle::Text(), 2.0f);
	Text(Out, Layer + 7, G, FVector2f(12, Size.Y - 32), UTF8_TO_TCHAR(holo::viz::FormatSI(Step, "m").c_str()), LabelFont, FHoloUIStyle::Text());
	Text(Out, Layer + 7, G, FVector2f(Size.X - 260, Size.Y - 18), FString::Printf(TEXT("x = %.2f mm, y = %.2f mm (top view, +X = optical axis)"), CursorM.X * 1e3, CursorM.Y * 1e3), LabelFont, FHoloUIStyle::TextDim());
	if (P.Components.Num() == 0)
	{
		Text(Out, Layer + 7, G, FVector2f(20, 20), TEXT("Empty layout. Add components from the Component Library, or start from a template (top bar)."), FHoloUIStyle::Font(10), FHoloUIStyle::TextDim());
	}
	return Layer + 8;
}

FReply SHoloLayoutView::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& E)
{
	const FVector2f Size = FVector2f(MyGeometry.GetLocalSize());
	const FVector2f Local = FVector2f(MyGeometry.AbsoluteToLocal(E.GetScreenSpacePosition()));
	LastMouse = Local;
	if (E.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		const FGuid Hit = HitTest(Local, Size);
		Context->Project->Select(Hit);
		if (Hit.IsValid())
		{
			const FHoloComponent* C = Context->Project->GetProject().FindComponent(Hit);
			bDragging = true;
			DragId = Hit;
			DragStartM = ToMetres(Local, Size);
			DragOriginalPos = C->Transform.PositionM;
			DragPreviewPos = DragOriginalPos;
			Context->Cue(TEXT("HV_AUD_UI_Select"));
		}
		return FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this), EFocusCause::Mouse);
	}
	if (E.GetEffectingButton() == EKeys::RightMouseButton || E.GetEffectingButton() == EKeys::MiddleMouseButton)
	{
		bPanning = true;
		return FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this), EFocusCause::Mouse);
	}
	return FReply::Unhandled();
}

FReply SHoloLayoutView::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& E)
{
	if (bDragging && E.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		bDragging = false;
		if (!DragPreviewPos.Equals(DragOriginalPos, 1e-12))
		{
			if (const FHoloComponent* C = Context->Project->GetProject().FindComponent(DragId))
			{
				FHoloTransform T = C->Transform;
				T.PositionM = DragPreviewPos;
				holo::ValidationReport R;
				if (!Context->Project->SetTransform(DragId, T, R)) { Report(R, TEXT("Move")); }
				else { Context->Cue(TEXT("HV_AUD_EQ_ServoMove")); }
			}
		}
		Invalidate(EInvalidateWidgetReason::Paint);
		return FReply::Handled().ReleaseMouseCapture();
	}
	if (bPanning)
	{
		bPanning = false;
		return FReply::Handled().ReleaseMouseCapture();
	}
	return FReply::Unhandled();
}

FReply SHoloLayoutView::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& E)
{
	const FVector2f Size = FVector2f(MyGeometry.GetLocalSize());
	const FVector2f Local = FVector2f(MyGeometry.AbsoluteToLocal(E.GetScreenSpacePosition()));
	CursorM = ToMetres(Local, Size);
	if (bDragging)
	{
		const FVector2D Delta = ToMetres(Local, Size) - DragStartM;
		const FVector3d Raw = DragOriginalPos + FVector3d(Delta.X, Delta.Y, 0.0);
		const double Snap = SnapStep();
		DragPreviewPos = FVector3d(FHoloLayoutOps::Snap(FVector3d(Raw.X, Raw.Y, 0), Snap).X, FHoloLayoutOps::Snap(FVector3d(Raw.X, Raw.Y, 0), Snap).Y, DragOriginalPos.Z);
	}
	else if (bPanning)
	{
		const FVector2f D = Local - LastMouse;
		CenterM -= FVector2D(D.X / PixelsPerMetre, -D.Y / PixelsPerMetre);
	}
	LastMouse = Local;
	Invalidate(EInvalidateWidgetReason::Paint);
	return FReply::Handled();
}

FReply SHoloLayoutView::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& E)
{
	const FVector2f Size = FVector2f(MyGeometry.GetLocalSize());
	const FVector2f Local = FVector2f(MyGeometry.AbsoluteToLocal(E.GetScreenSpacePosition()));
	const FVector2D Before = ToMetres(Local, Size);
	PixelsPerMetre = FMath::Clamp(PixelsPerMetre * (E.GetWheelDelta() > 0 ? 1.25 : 0.8), 20.0, 5.0e6);
	const FVector2D After = ToMetres(Local, Size);
	CenterM += Before - After;
	Invalidate(EInvalidateWidgetReason::Paint);
	return FReply::Handled();
}

void SHoloLayoutView::Report(const holo::ValidationReport& R, const TCHAR* What) const
{
	if (Context->Log.IsValid()) { Context->Log->AddReport(R, What); }
	if (R.HasErrors()) { Context->Cue(TEXT("HV_AUD_UI_Error")); }
}

void SHoloLayoutView::Nudge(const FVector3d& DeltaM)
{
	const FGuid Id = Context->Project->GetSelection();
	const FHoloComponent* C = Context->Project->GetProject().FindComponent(Id);
	if (!C) { return; }
	FHoloTransform T = C->Transform;
	T.PositionM += DeltaM;
	holo::ValidationReport R;
	if (!Context->Project->SetTransform(Id, T, R)) { Report(R, TEXT("Move")); }
}

FReply SHoloLayoutView::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& E)
{
	const FKey Key = E.GetKey();
	const double Step = SnapStep() > 0 ? SnapStep() : 0.001;
	const double Mult = E.IsShiftDown() ? 10.0 : 1.0;
	FHoloProjectService& S = *Context->Project;
	const FGuid Sel = S.GetSelection();
	if (Key == EKeys::Left) { Nudge(FVector3d(-Step * Mult, 0, 0)); }
	else if (Key == EKeys::Right) { Nudge(FVector3d(Step * Mult, 0, 0)); }
	else if (Key == EKeys::Up) { Nudge(FVector3d(0, Step * Mult, 0)); }
	else if (Key == EKeys::Down) { Nudge(FVector3d(0, -Step * Mult, 0)); }
	else if (Key == EKeys::Delete && Sel.IsValid())
	{
		holo::ValidationReport R;
		if (!S.RemoveComponent(Sel, R)) { Report(R, TEXT("Delete")); }
	}
	else if (Key == EKeys::R && Sel.IsValid())
	{
		if (const FHoloComponent* C = S.GetProject().FindComponent(Sel))
		{
			FHoloTransform T = C->Transform;
			T.RotationDeg.Z = FMath::UnwindDegrees(T.RotationDeg.Z + (E.IsShiftDown() ? -90.0 : 90.0));
			holo::ValidationReport R;
			if (!S.SetTransform(Sel, T, R)) { Report(R, TEXT("Rotate")); }
		}
	}
	else if (Key == EKeys::Tab)
	{
		const TArray<FHoloComponent>& Comps = S.GetProject().Components;
		if (Comps.Num() > 0)
		{
			const int32 Index = S.GetProject().IndexOfComponent(Sel);
			S.Select(Comps[(Index + (E.IsShiftDown() ? Comps.Num() - 1 : 1) + Comps.Num()) % Comps.Num()].Id);
		}
	}
	else if (Key == EKeys::F) { FitToContent(); }
	else if (Key == EKeys::Escape) { S.Select(FGuid()); }
	else { return FReply::Unhandled(); }
	Invalidate(EInvalidateWidgetReason::Paint);
	return FReply::Handled();
}
