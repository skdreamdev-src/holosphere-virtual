#pragma once

#include "CoreMinimal.h"
#include "HoloUIContext.h"
#include "HoloWidgets.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"

class SVerticalBox;
class STextBlock;

/** Base for panels that rebuild their content when project/experiment state changes. */
class HOLOUI_API SHoloPanelBase : public SCompoundWidget
{
protected:
	void BindRefresh(FHoloUIContextRef InContext, bool bOnProject, bool bOnSelection, bool bOnResults);
	virtual void Rebuild() {}
	TSharedPtr<FHoloUIContext> Ctx;
	TSharedPtr<SVerticalBox> Content;
	void HandleProjectChanged(EHoloProjectChange) { Rebuild(); }
	void HandleSelection(const FGuid&) { Rebuild(); }
	void HandleResult(TSharedPtr<const FHoloRunResult>) { Rebuild(); }
	void HandleSimple() { Rebuild(); }
};

/** Project explorer (component list, enable, delete, duplicate, align, auto-connect) + component library. */
class HOLOUI_API SHoloProjectExplorer : public SHoloPanelBase
{
public:
	SLATE_BEGIN_ARGS(SHoloProjectExplorer) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs, FHoloUIContextRef InContext);
protected:
	virtual void Rebuild() override;
	TSharedPtr<SVerticalBox> ListBox;
};

/** Parameter inspector for the canonical selection, or project properties when nothing is selected. */
class HOLOUI_API SHoloInspector : public SHoloPanelBase
{
public:
	SLATE_BEGIN_ARGS(SHoloInspector) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs, FHoloUIContextRef InContext);
protected:
	virtual void Rebuild() override;
	void AddModelSection(const FGuid& Id);
	TMap<FString, FString> FieldErrors;
	FGuid ErrorsFor;
	// Custom model import form (kept while the inspector rebuilds).
	FString ModelPath;
	FString ModelLicence = TEXT("own");
	FString ModelCreator;
	FString ModelSourceUrl;
	FString ModelAttribution;
	FString ModelStatus;
};

/** Live layout validation for the selected run kind + last edit and run diagnostics. */
class HOLOUI_API SHoloDiagnosticsPanel : public SHoloPanelBase
{
public:
	SLATE_BEGIN_ARGS(SHoloDiagnosticsPanel) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs, FHoloUIContextRef InContext);
protected:
	virtual void Rebuild() override;
};

/** Run settings (shared request), preflight, run / cancel, progress. */
class HOLOUI_API SHoloSimulationPanel : public SHoloPanelBase
{
public:
	SLATE_BEGIN_ARGS(SHoloSimulationPanel) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs, FHoloUIContextRef InContext);
	static void StartRun(const TSharedPtr<FHoloUIContext>& Ctx);
protected:
	virtual void Rebuild() override;
	TArray<FHoloDiagnosticRecord> PreflightItems;
};

/** Assumptions, limitations, scope labels and disclaimers of the active result (LIMITATIONS_AND_ASSUMPTIONS). */
class HOLOUI_API SHoloAssumptionsPanel : public SHoloPanelBase
{
public:
	SLATE_BEGIN_ARGS(SHoloAssumptionsPanel) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs, FHoloUIContextRef InContext);
protected:
	virtual void Rebuild() override;
};

/** Scientific viewport for the active result: images with legends, plots, metrics, validation state. */
class HOLOUI_API SHoloResultsPanel : public SHoloPanelBase
{
public:
	SLATE_BEGIN_ARGS(SHoloResultsPanel) : _Compact(false) {}
		SLATE_ARGUMENT(bool, Compact)
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs, FHoloUIContextRef InContext);
protected:
	virtual void Rebuild() override;
	void ShowImage();
	TSharedPtr<SHoloImageView> ImageView;
	TSharedPtr<SHoloPlot> Plot;
	TSharedPtr<SVerticalBox> MetricsBox;
	FString SelectedQuantity;
	bool bLog = false;
	bool bCompact = false;
};

/** Hologram studio (Journey B): CGH settings, generate, phase map, reconstruction, convergence, export. */
class HOLOUI_API SHoloStudioPanel : public SHoloPanelBase
{
public:
	SLATE_BEGIN_ARGS(SHoloStudioPanel) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs, FHoloUIContextRef InContext);
protected:
	virtual void Rebuild() override;
	TSharedPtr<SHoloImageView> PhaseView;
	TSharedPtr<SHoloImageView> ReconView;
	TSharedPtr<SHoloPlot> Convergence;
};

/** Research (Journey C): parameter sweeps, comparison against references, scope-labelled display research demos. */
class HOLOUI_API SHoloResearchPanel : public SHoloPanelBase
{
public:
	SLATE_BEGIN_ARGS(SHoloResearchPanel) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs, FHoloUIContextRef InContext);
protected:
	virtual void Rebuild() override;
	TSharedPtr<SHoloPlot> SweepPlot;
	FString SweepParameter;
	FString SweepValuesText = TEXT("0.18, 0.19, 0.2, 0.21, 0.22");
};

/** Experiment history: records, details, A/B comparison, report export. */
class HOLOUI_API SHoloHistoryPanel : public SHoloPanelBase
{
public:
	SLATE_BEGIN_ARGS(SHoloHistoryPanel) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs, FHoloUIContextRef InContext);
protected:
	virtual void Rebuild() override;
	FGuid Selected;
	FGuid CompareA;
	FGuid CompareB;
};

class HOLOUI_API SHoloConsolePanel : public SHoloPanelBase
{
public:
	SLATE_BEGIN_ARGS(SHoloConsolePanel) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs, FHoloUIContextRef InContext);
protected:
	virtual void Rebuild() override;
};

/** Asset browser: provenance and licence of every bundled asset; third-party notices. */
class HOLOUI_API SHoloAssetsPanel : public SHoloPanelBase
{
public:
	SLATE_BEGIN_ARGS(SHoloAssetsPanel) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs, FHoloUIContextRef InContext);
protected:
	virtual void Rebuild() override;
};

/** Accessibility, audio mix and laboratory comfort settings. */
class HOLOUI_API SHoloSettingsPanel : public SHoloPanelBase
{
public:
	SLATE_BEGIN_ARGS(SHoloSettingsPanel) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs, FHoloUIContextRef InContext);
protected:
	virtual void Rebuild() override;
};
