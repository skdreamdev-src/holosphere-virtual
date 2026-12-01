#pragma once

#include "CoreMinimal.h"
#include "HoloUIContext.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

/** Laboratory stations (DESIGN/LAB_ENVIRONMENT_DESIGN.md spatial zones). */
enum class EHoloStation : uint8
{
	Vestibule,       // arrival / orientation
	Chamber,         // central holographic demonstration chamber
	Bench,           // optical engineering bench
	WaveStation,     // wave-optics research station
	CghStudio,       // CGH creation studio
	Analysis,        // measurement and analysis station
	Archive,         // experiment archive / project wall
	Theatre          // presentation theatre
};

HOLOUI_API const TCHAR* GetStationName(EHoloStation Station);
HOLOUI_API const TCHAR* GetStationTask(EHoloStation Station);

/**
 * The content shown on a station's in-world screen. Uses the same Slate panels as the desktop shell so both modes
 * read the same services (PROJECT_RULES #3: shared project and service layer).
 */
HOLOUI_API TSharedRef<SWidget> MakeStationWidget(EHoloStation Station, FHoloUIContextRef Context, bool bFullInteractive);

/** First-person laboratory HUD: crosshair, interaction prompt, mode banner, help, captions, station overlay. */
class HOLOUI_API SHoloLabHud : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHoloLabHud) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, FHoloUIContextRef InContext);

	void SetPrompt(const FString& InPrompt) { Prompt = InPrompt; }
	void ToggleHelp() { bHelp = !bHelp; }
	void SetZone(const FString& InZone) { Zone = InZone; }
	void ShowCaption(const FString& Text);
	/** Opens a station's full panel over the view (mouse cursor enabled by the controller). */
	void OpenStationOverlay(EHoloStation Station);
	void CloseStationOverlay();
	bool IsOverlayOpen() const { return bOverlay; }

private:
	TSharedPtr<FHoloUIContext> Ctx;
	FString Prompt;
	FString Zone;
	bool bHelp = false;
	bool bOverlay = false;
	TSharedPtr<class SBox> OverlayBox;
	TSharedRef<TArray<TPair<double, FString>>> Captions = MakeShared<TArray<TPair<double, FString>>>();
};
