#pragma once

#include "CoreMinimal.h"
#include "HoloUIContext.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SVerticalBox;

/**
 * Desktop application shell (DESIGN/DESKTOP_UI_DESIGN.md main layout):
 * top bar (project, save status, mode switch, undo/redo, run controls), left (project explorer + library),
 * centre (layout / results / hologram studio / research), right (inspector / simulation / diagnostics / assumptions),
 * bottom (history / console / assets / settings), plus project dialog, captions and UI scaling.
 */
class HOLOUI_API SHoloDesktopShell : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHoloDesktopShell) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, FHoloUIContextRef InContext);

	/** Shows a caption line for a few seconds (audio cues and narration always have a text equivalent). */
	void ShowCaption(const FString& Text);

	enum class EDialog : uint8 { None, Open, SaveAs, Templates, Help, Welcome };
	void OpenDialog(EDialog Which);
	void SelectCenterTab(int32 Index) { CenterTab = Index; }
	void SelectRightTab(int32 Index) { RightTab = Index; }   // 0 Inspector, 1 Simulation, 2 Diagnostics, 3 Assumptions
	void SelectBottomTab(int32 Index) { BottomTab = Index; } // 0 History, 1 Console, 2 Assets, 3 Settings

	virtual FReply OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }

	/** Bundled beginner material (Documentation/User/Guide, staged with the application). */
	static FString GetGuideDir();
	/** Opens a file of the bundled guide (index.html, video/...) in the system's default application; false with a reason. */
	static bool OpenGuideFile(const FString& RelativePath, FString& OutError);
	/** Replaces the project with an experiment template and prepares the matching run request. */
	bool CreateFromTemplate(const FString& TemplateId);
	/** Loads the hologram template at 512 x 512 and generates the "Wild world (dinosaurs)" picture hologram. */
	void ShowDinosaurHologram();

	/** Draws the captions on top of whatever is visible (also used by the laboratory HUD). */
	static TSharedRef<SWidget> MakeCaptionOverlay(TSharedRef<TArray<TPair<double, FString>>> Captions, TSharedPtr<FHoloUIContext> Ctx);

private:
	TSharedRef<SWidget> MakeTopBar();
	TSharedRef<SWidget> MakeTabs(const TArray<FString>& Names, int32* Index, const TArray<TSharedRef<SWidget>>& Pages);
	TSharedRef<SWidget> MakeDialog();
	void RebuildDialog();
	void Save();

	TSharedPtr<FHoloUIContext> Ctx;
	int32 CenterTab = 0;
	int32 RightTab = 0;
	int32 BottomTab = 0;
	EDialog Dialog = EDialog::None;
	FString DialogText;
	TSharedPtr<SVerticalBox> DialogContent;
	TSharedRef<TArray<TPair<double, FString>>> Captions = MakeShared<TArray<TPair<double, FString>>>();
};
