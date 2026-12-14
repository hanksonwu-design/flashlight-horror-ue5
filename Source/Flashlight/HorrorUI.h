#pragma once
#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"
#include "Styling/SlateBrush.h"

class AHorrorDirector;

// Whole game UI drawn in one paint pass (HUD, title, note, lock, pause, end, tuning panel, cursor).
// The widget does not take mouse events itself; the director forwards clicks so game input is never swallowed.
class SHorrorUI : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SHorrorUI) : _Director(nullptr) {}
		SLATE_ARGUMENT(AHorrorDirector*, Director)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1600, 900); }

	bool Click(FVector2D UV);     // UV: 0..1 of the viewport, y down. Returns true if a UI element used the click.
	void Drag(FVector2D UV);      // called while the left button is held
	void EndDrag() { DragSlider = -1; }
	bool OverButton(FVector2D UV) const;

private:
	struct FBtn { FBox2D R; TFunction<void()> Fn; int32 Slider = -1; };
	TWeakObjectPtr<AHorrorDirector> D;
	mutable TArray<FBtn> Btns;
	mutable FVector2D VSize = FVector2D(1600, 900);
	int32 DragSlider = -1;
	mutable float ToastT = 0; mutable FString Toast;
	FSlateBrush KeyBrush;
	void SetSlider(int32 Index, float U01);
};
