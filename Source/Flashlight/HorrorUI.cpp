// Slate UI: everything is painted in OnPaint at a 900-unit-tall virtual resolution.
#include "HorrorUI.h"
#include "HorrorDirector.h"
#include "Rendering/DrawElements.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/CompositeFont.h"
#include "Engine/Texture2D.h"

namespace
{
	const FLinearColor CText(0.87f, 0.84f, 0.77f);
	const FLinearColor CDim(0.56f, 0.53f, 0.48f);
	const FLinearColor CAccent(0.95f, 0.79f, 0.46f);
	const FLinearColor CRed(0.78f, 0.13f, 0.1f);
	const FLinearColor CInk(0.12f, 0.1f, 0.08f);

	struct FPaint
	{
		const FGeometry& Geo; FSlateWindowElementList& Out; int32 Layer; float S; const AHorrorDirector* D;

		static const FSlateBrush* White() { static FSlateColorBrush B(FLinearColor::White); return &B; }
		static const FSlateBrush* Round(int32 R)
		{
			static TMap<int32, TSharedPtr<FSlateRoundedBoxBrush>> M;
			TSharedPtr<FSlateRoundedBoxBrush>& B = M.FindOrAdd(R);
			if (!B) B = MakeShared<FSlateRoundedBoxBrush>(FLinearColor::White, (float)R);
			return B.Get();
		}
		FPaintGeometry PG(FVector2D P, FVector2D Sz) const { return Geo.ToPaintGeometry(FVector2f(Sz * S), FSlateLayoutTransform(FVector2f(P * S))); }
		void Next() { Layer += 3; }
		void Rect(FVector2D P, FVector2D Sz, FLinearColor C, int32 Radius = 0) const
		{
			FSlateDrawElement::MakeBox(Out, Layer, PG(P, Sz), Radius > 0 ? Round(FMath::RoundToInt(Radius * S)) : White(), ESlateDrawEffect::None, C);
		}
		void Frame(FVector2D P, FVector2D Sz, FLinearColor C, float T = 1.5f) const
		{
			Rect(P, FVector2D(Sz.X, T), C); Rect(P + FVector2D(0, Sz.Y - T), FVector2D(Sz.X, T), C);
			Rect(P, FVector2D(T, Sz.Y), C); Rect(P + FVector2D(Sz.X - T, 0), FVector2D(T, Sz.Y), C);
		}
		FSlateFontInfo Font(int32 Kind, float Size) const
		{
			const TSharedPtr<const FCompositeFont>& F = Kind == 2 ? D->FontSerif : Kind == 1 ? D->FontSansMed : D->FontSans;
			return FSlateFontInfo(F, FMath::Max(1.f, Size * S));
		}
		FVector2D Measure(const FString& T, int32 Kind, float Size) const
		{
			const FVector2D M = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(T, Font(Kind, Size));
			return M / S;
		}
		float Text(const FString& T, FVector2D P, float Size, FLinearColor C, int32 Kind = 0, float AlignX = 0, bool bShadow = true) const
		{
			if (T.IsEmpty()) return 0;
			const FVector2D M = Measure(T, Kind, Size);
			const FVector2D Q(P.X - M.X * AlignX, P.Y);
			const FSlateFontInfo F = Font(Kind, Size);
			if (bShadow) FSlateDrawElement::MakeText(Out, Layer + 1, PG(Q + FVector2D(1.5, 2.0), M), T, F, ESlateDrawEffect::None, FLinearColor(0, 0, 0, C.A * 0.85f));
			FSlateDrawElement::MakeText(Out, Layer + 2, PG(Q, M), T, F, ESlateDrawEffect::None, C);
			return M.X;
		}
		TArray<FString> Wrap(const FString& T, int32 Kind, float Size, float MaxW) const
		{
			TArray<FString> Out2, Paras;
			T.ParseIntoArray(Paras, TEXT("\n"), false);
			for (const FString& Para : Paras)
			{
				FString Line;
				for (int32 i = 0; i < Para.Len(); ++i)
				{
					const FString Try = Line + Para[i];
					if (!Line.IsEmpty() && Measure(Try, Kind, Size).X > MaxW) { Out2.Add(Line); Line = FString::Chr(Para[i]); }
					else Line = Try;
				}
				Out2.Add(Line);
			}
			return Out2;
		}
		float Para(const FString& T, FVector2D P, float Size, FLinearColor C, int32 Kind, float MaxW, float LineH, float AlignX = 0, bool bShadow = true) const
		{
			const TArray<FString> L = Wrap(T, Kind, Size, MaxW);
			for (int32 i = 0; i < L.Num(); ++i) Text(L[i], P + FVector2D(0, i * LineH), Size, C, Kind, AlignX, bShadow);
			return L.Num() * LineH;
		}
		void Ring(FVector2D C, float R, FLinearColor Col, float T = 1.6f) const
		{
			TArray<FVector2f> Pts;
			for (int32 i = 0; i <= 32; ++i) { const float A = i / 32.f * 2 * PI; Pts.Add(FVector2f((C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R) * S)); }
			FSlateDrawElement::MakeLines(Out, Layer + 2, Geo.ToPaintGeometry(), Pts, ESlateDrawEffect::None, Col, true, T * S);
		}
		void Dot(FVector2D C, float R, FLinearColor Col) const { FSlateDrawElement::MakeBox(Out, Layer + 2, PG(C - FVector2D(R), FVector2D(R * 2)), Round(FMath::Max(1, FMath::RoundToInt(R * S))), ESlateDrawEffect::None, Col); }
	};
}

void SHorrorUI::Construct(const FArguments& InArgs)
{
	D = InArgs._Director;
	SetVisibility(EVisibility::HitTestInvisible);
	if (D.IsValid() && D->KeyArt)
	{
		KeyBrush.SetResourceObject(D->KeyArt);
		KeyBrush.ImageSize = FVector2D(2048, 1152);
		KeyBrush.DrawAs = ESlateBrushDrawType::Image;
	}
}

void SHorrorUI::SetSlider(int32 Index, float U)
{
	const TArray<FParamDef>& Defs = AHorrorDirector::ParamDefs();
	if (!D.IsValid() || !Defs.IsValidIndex(Index)) return;
	const FParamDef& Def = Defs[Index];
	float V = Def.Min + FMath::Clamp(U, 0.f, 1.f) * (Def.Max - Def.Min);
	V = FMath::Clamp(FMath::RoundToFloat(V / Def.Step) * Def.Step, Def.Min, Def.Max);
	D->SetParam(Def.Key, V);
}

bool SHorrorUI::Click(FVector2D UV)
{
	const FVector2D V = UV * VSize;
	for (int32 i = Btns.Num() - 1; i >= 0; --i)
	{
		const FBtn& B = Btns[i];
		if (!B.R.IsInside(V)) continue;
		if (B.Slider >= 0) { DragSlider = B.Slider; SetSlider(B.Slider, (V.X - B.R.Min.X) / FMath::Max(1.0, B.R.Max.X - B.R.Min.X)); }
		else if (B.Fn) { TFunction<void()> Fn = B.Fn; Fn(); }
		return true;
	}
	return false;
}

void SHorrorUI::Drag(FVector2D UV)
{
	if (DragSlider < 0) return;
	const FVector2D V = UV * VSize;
	for (const FBtn& B : Btns)
		if (B.Slider == DragSlider) { SetSlider(B.Slider, (V.X - B.R.Min.X) / FMath::Max(1.0, B.R.Max.X - B.R.Min.X)); return; }
}

bool SHorrorUI::OverButton(FVector2D UV) const
{
	const FVector2D V = UV * VSize;
	for (const FBtn& B : Btns) if (B.R.IsInside(V)) return true;
	return false;
}

int32 SHorrorUI::OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
	AHorrorDirector* Dr = D.Get();
	if (!Dr || !Dr->FontSans.IsValid()) return LayerId;
	const FVector2D L = Geo.GetLocalSize();
	if (L.X < 10 || L.Y < 10) return LayerId;
	const float S = L.Y / 900.f;
	const float VW = L.X / S;
	VSize = FVector2D(VW, 900);
	Btns.Reset();
	FPaint P{ Geo, Out, LayerId, S, Dr };
	const FVector2D Mouse = Dr->MouseUV() * VSize;
	const float T = Dr->TitleTime;
	const float Dt = FSlateApplication::Get().GetDeltaTime();
	if (ToastT > 0) ToastT -= Dt;

	auto Button = [&](const FString& Label, FVector2D Pos, FVector2D Sz, TFunction<void()> Fn, bool bBig = false)
	{
		const bool bHover = FBox2D(Pos, Pos + Sz).IsInside(Mouse);
		if (bBig) P.Rect(Pos, Sz, bHover ? FLinearColor(1.f, 0.88f, 0.6f, 1) : CAccent, 6);
		else
		{
			P.Rect(Pos, Sz, bHover ? FLinearColor(1, 1, 1, 0.18f) : FLinearColor(1, 1, 1, 0.07f), 6);
			if (bHover) P.Frame(Pos, Sz, FLinearColor(1, 1, 1, 0.25f), 1);
		}
		const float H = P.Measure(Label, 1, 19).Y;
		P.Text(Label, Pos + FVector2D(Sz.X / 2, (Sz.Y - H) / 2), 19, bBig ? CInk : CText, 1, 0.5f, false);
		Btns.Add({ FBox2D(Pos, Pos + Sz), MoveTemp(Fn), -1 });
	};
	auto ButtonRow = [&](const TArray<TPair<FString, TFunction<void()>>>& Items, float CX, float Y, float W = 190, float H = 50, float Gap = 14)
	{
		const float Total = Items.Num() * W + (Items.Num() - 1) * Gap;
		for (int32 i = 0; i < Items.Num(); ++i) Button(Items[i].Key, FVector2D(CX - Total / 2 + i * (W + Gap), Y), FVector2D(W, H), Items[i].Value, i == 0);
	};
	auto Controls = [&](FVector2D Pos, bool bFull)
	{
		struct FRow { const TCHAR* K; const TCHAR* V; };
		TArray<FRow> Rows;
		if (bFull) { Rows.Add({ TEXT("移動滑鼠"), TEXT("手電筒照向哪裡（只點得到照亮的東西）") }); Rows.Add({ TEXT("左鍵"), TEXT("互動；門和箭頭在黑暗中也能走") }); }
		Rows.Add({ TEXT("F／空白鍵／右鍵"), TEXT("開關手電筒") });
		Rows.Add({ TEXT("R"), bFull ? TEXT("換電池（換的時候是全黑的）") : TEXT("換電池") });
		Rows.Add({ TEXT("← → ↑ ↓　或　A D W S"), TEXT("左轉、右轉、前進、轉身") });
		Rows.Add({ TEXT("Tab"), TEXT("數值調整面板") });
		Rows.Add({ TEXT("H／Esc"), TEXT("即時數值／暫停") });
		for (int32 i = 0; i < Rows.Num(); ++i)
		{
			P.Text(Rows[i].K, Pos + FVector2D(0, i * 34), 17, CAccent, 1);
			P.Text(Rows[i].V, Pos + FVector2D(300, i * 34), 17, CText, 0);
		}
	};

	// ======================== title screen ========================
	if (!Dr->bStarted)
	{
		P.Rect(FVector2D::ZeroVector, VSize, FLinearColor::Black);
		if (KeyBrush.GetResourceObject())
		{
			const float Zoom = 1.04f + 0.02f * FMath::Sin(T * 0.15f);
			const float IW = FMath::Max(VW, 900 * 16.f / 9.f) * Zoom, IH = IW * 9.f / 16.f;
			FSlateDrawElement::MakeBox(Out, P.Layer, P.PG(FVector2D((VW - IW) / 2, (900 - IH) / 2), FVector2D(IW, IH)), &KeyBrush, ESlateDrawEffect::None, FLinearColor(0.8f, 0.8f, 0.8f, 1));
		}
		P.Next();
		for (int32 i = 0; i < 24; ++i)   // left-side darkening for the text column
		{
			const float X = i * 40.f;
			P.Rect(FVector2D(X, 0), FVector2D(40.5f, 900), FLinearColor(0, 0, 0, FMath::Clamp(0.86f - i * 0.04f, 0.f, 1.f)));
		}
		P.Rect(FVector2D(0, 760), FVector2D(VW, 140), FLinearColor(0, 0, 0, 0.35f));
		P.Next();
		const float Fl = (FMath::Frac(T * 0.37f) < 0.03f) ? 0.35f : 1.f;
		P.Text(TEXT("手電筒"), FVector2D(110, 150), 92, FLinearColor(CText.R, CText.G, CText.B, Fl), 2);
		P.Text(TEXT("F L A S H L I G H T 　·　U N R E A L   E N G I N E   5   D E M O"), FVector2D(114, 290), 13, CDim, 0);
		P.Text(TEXT("你只有一支手電筒。只要光還亮著，它就不會靠近。"), FVector2D(112, 335), 21, CText);
		P.Text(TEXT("找到讓燈亮起來的方法，打開抽屜，逃出這棟老房子。"), FVector2D(112, 370), 21, CText);
		Controls(FVector2D(112, 435), true);
		if (Dr->bLoaded) Button(TEXT("開始"), FVector2D(112, 690), FVector2D(220, 56), [Dr] { Dr->StartGame(); }, true);
		else P.Text(TEXT("載入中…"), FVector2D(112, 705), 19, CDim);
		P.Text(TEXT("建議戴耳機遊玩。它靠近時，你會先聽到它。　Enter 也可以開始。"), FVector2D(112, 768), 15, CDim);
		P.Next();
		P.Dot(Mouse, 3.5f, CText); P.Ring(Mouse, 10, FLinearColor(1, 1, 1, 0.5f));
		return P.Layer + 3;
	}

	const bool bLit = Dr->IsLitHere();

	// ======================== in-game HUD ========================
	if (!Dr->bOver && Dr->Dying <= 0)
	{
		// battery
		const FVector2D B0(40, 900 - 72);
		const float Bat = FMath::Clamp(Dr->G.Battery, 0.f, 1.f);
		const float DimAt = Dr->P.FindRef(TEXT("dimAt")) / 100.f, FlAt = Dr->P.FindRef(TEXT("flickerAt")) / 100.f;
		const FLinearColor BC = Bat < FlAt ? CRed : Bat < DimAt ? FLinearColor(0.95f, 0.55f, 0.2f) : CText;
		const float HudA = bLit ? 0.45f : 0.9f;
		P.Frame(B0, FVector2D(58, 26), FLinearColor(CText.R, CText.G, CText.B, HudA), 2);
		P.Rect(B0 + FVector2D(58, 8), FVector2D(4, 10), FLinearColor(CText.R, CText.G, CText.B, HudA));
		P.Rect(B0 + FVector2D(4, 4), FVector2D(50 * Bat, 18), FLinearColor(BC.R, BC.G, BC.B, HudA * (Bat < FlAt ? 0.6f + 0.4f * FMath::Sin(T * 12) : 1.f)));
		P.Text(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Bat * 100)), B0 + FVector2D(74, 0), 18, FLinearColor(CText.R, CText.G, CText.B, HudA), 1);
		for (int32 i = 0; i < Dr->G.Spares; ++i)
		{
			const FVector2D SP = B0 + FVector2D(140 + i * 22, 3);
			P.Frame(SP, FVector2D(14, 22), FLinearColor(CAccent.R, CAccent.G, CAccent.B, HudA), 1.5f);
			P.Rect(SP + FVector2D(4, -3), FVector2D(6, 3), FLinearColor(CAccent.R, CAccent.G, CAccent.B, HudA));
		}
		if (Dr->G.Spares > 0) P.Text(TEXT("R"), B0 + FVector2D(146 + Dr->G.Spares * 22, 2), 15, CDim, 1);
		if (Dr->Reloading > 0)
		{
			const float K = 1 - Dr->Reloading / FMath::Max(0.01f, Dr->P.FindRef(TEXT("reloadSec")));
			P.Text(TEXT("換電池中……"), B0 + FVector2D(0, -38), 17, CText, 1);
			P.Rect(B0 + FVector2D(0, -12), FVector2D(180, 4), FLinearColor(1, 1, 1, 0.12f));
			P.Rect(B0 + FVector2D(0, -12), FVector2D(180 * K, 4), CAccent);
		}
		// inventory
		TArray<FString> Inv;
		if (Dr->G.InvFuse) Inv.Add(TEXT("保險絲"));
		if (Dr->G.InvNote1) Inv.Add(TEXT("紙條（一）"));
		if (Dr->G.InvNote2) Inv.Add(TEXT("紙條（二）"));
		if (Dr->G.InvKey) Inv.Add(TEXT("鑰匙"));
		float IX = VW - 40;
		for (int32 i = Inv.Num() - 1; i >= 0; --i)
		{
			const float W = P.Measure(Inv[i], 1, 16).X + 28;
			IX -= W;
			P.Rect(FVector2D(IX, 900 - 70), FVector2D(W, 34), FLinearColor(0, 0, 0, 0.45f), 17);
			P.Frame(FVector2D(IX, 900 - 70), FVector2D(W, 34), FLinearColor(1, 1, 1, 0.12f), 1);
			P.Text(Inv[i], FVector2D(IX + 14, 900 - 64), 16, CText, 1);
			IX -= 10;
		}
		P.Next();
		// message
		if (Dr->MsgT > 0 && !Dr->Msg.IsEmpty() && !Dr->bNote && !Dr->bLock && !Dr->bPaused && !Dr->bPanel)
		{
			const float A = FMath::Clamp(Dr->MsgT / 0.6f, 0.f, 1.f);
			const float W = P.Measure(Dr->Msg, 0, 22).X;
			P.Rect(FVector2D(VW / 2 - W / 2 - 28, 900 - 158), FVector2D(W + 56, 46), FLinearColor(0, 0, 0, 0.42f * A), 23);
			P.Text(Dr->Msg, FVector2D(VW / 2, 900 - 149), 22, FLinearColor(CText.R, CText.G, CText.B, A), 0, 0.5f);
		}
		// hint
		P.Text(TEXT("Tab 調整數值　H 即時數值　Esc 暫停"), FVector2D(VW - 30, 26), 14, FLinearColor(CDim.R, CDim.G, CDim.B, 0.7f), 0, 1.f);
		// live numbers
		if (Dr->bHud)
		{
			P.Rect(FVector2D(24, 20), FVector2D(380, 150), FLinearColor(0, 0, 0, 0.55f), 8);
			struct FBar { const TCHAR* N; float V; FLinearColor C; };
			const FBar Bars[3] = { { TEXT("電量"), Dr->G.Battery, CText }, { TEXT("鬼"), FMath::Min(1.f, Dr->Ghost), FLinearColor(0.64f, 0.2f, 0.2f) }, { TEXT("適應"), Dr->Adapt, FLinearColor(0.47f, 0.66f, 0.6f) } };
			for (int32 i = 0; i < 3; ++i)
			{
				const float Y = 36 + i * 30;
				P.Text(Bars[i].N, FVector2D(40, Y - 3), 15, CText, 1);
				P.Rect(FVector2D(96, Y + 5), FVector2D(220, 8), FLinearColor(1, 1, 1, 0.1f));
				P.Rect(FVector2D(96, Y + 5), FVector2D(220 * FMath::Clamp(Bars[i].V, 0.f, 1.f), 8), Bars[i].C);
				P.Text(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Bars[i].V * 100)), FVector2D(330, Y - 3), 15, CText);
			}
			P.Para(Dr->DebugText(), FVector2D(40, 128), 13, CDim, 0, 350, 18, 0, false);
		}
		P.Next();
		// navigation arrows and hover label
		if (!Dr->Blocked())
		{
			const float BaseA = 0.16f;
			P.Text(TEXT("◀"), FVector2D(26, 430), 30, FLinearColor(1, 1, 1, Dr->NavZone == 1 ? 0.9f : BaseA));
			P.Text(TEXT("▶"), FVector2D(VW - 26, 430), 30, FLinearColor(1, 1, 1, Dr->NavZone == 2 ? 0.9f : BaseA), 0, 1.f);
			if (Dr->bFwd)
			{
				P.Text(TEXT("▲"), FVector2D(VW / 2, 900 - 96), 26, FLinearColor(1, 1, 1, Dr->NavZone == 3 ? 0.9f : BaseA), 0, 0.5f);
				if (Dr->NavZone == 3) P.Text(Dr->FwdLabel, FVector2D(VW / 2, 900 - 62), 17, CText, 1, 0.5f);
			}
		}
	}
	P.Next();

	// ======================== darkness / scare overlays ========================
	if (Dr->ScareT > 0)
	{
		const float A = Dr->ScareBig ? 0.22f * (0.6f + 0.4f * FMath::Sin(T * 40)) : FMath::Clamp((Dr->ScareT - 0.55f) / 0.15f, 0.f, 1.f) * 0.35f;
		P.Rect(FVector2D::ZeroVector, VSize, Dr->ScareBig ? FLinearColor(0.5f, 0, 0, A) : FLinearColor(1, 1, 1, A));
	}
	if (Dr->Fade > 0.001f) P.Rect(FVector2D::ZeroVector, VSize, FLinearColor(0, 0, 0, Dr->Fade));
	P.Next();

	// ======================== overlays ========================
	auto Dim = [&](float A) { P.Rect(FVector2D::ZeroVector, VSize, FLinearColor(0, 0, 0, A)); P.Next(); };
	if (Dr->bNote)
	{
		Dim(0.72f);
		const FVector2D C0(VW / 2 - 290, 120), Sz(580, 600);
		P.Rect(C0 + FVector2D(6, 8), Sz, FLinearColor(0, 0, 0, 0.5f), 4);
		P.Rect(C0, Sz, FLinearColor(0.74f, 0.69f, 0.58f), 3);
		P.Rect(C0 + FVector2D(0, Sz.Y - 60), FVector2D(Sz.X, 60), FLinearColor(0.62f, 0.56f, 0.45f, 0.5f), 3);
		P.Next();
		P.Text(Dr->NoteTitle, C0 + FVector2D(50, 46), 30, CInk, 2, 0, false);
		P.Para(Dr->NoteBody, C0 + FVector2D(50, 118), 22, FLinearColor(0.16f, 0.13f, 0.1f), 2, Sz.X - 100, 40, 0, false);
		P.Next();
		Button(TEXT("收起來"), FVector2D(VW / 2 - 95, 750), FVector2D(190, 50), [Dr] { Dr->CloseNote(); }, true);
	}
	else if (Dr->bLock)
	{
		Dim(0.7f);
		const FVector2D C0(VW / 2 - 270, 190), Sz(540, 470);
		P.Rect(C0, Sz, FLinearColor(0.07f, 0.065f, 0.06f, 0.96f), 10);
		P.Frame(C0, Sz, FLinearColor(CAccent.R, CAccent.G, CAccent.B, 0.25f), 1);
		P.Next();
		P.Text(TEXT("抽屜上的密碼鎖"), FVector2D(VW / 2, C0.Y + 34), 24, CText, 2, 0.5f);
		for (int32 i = 0; i < 3; ++i)
		{
			const FVector2D W0(VW / 2 - 165 + i * 120, C0.Y + 100);
			Button(TEXT("▲"), W0, FVector2D(90, 44), [Dr, i] { Dr->LockStep(i, 1); });
			P.Rect(W0 + FVector2D(0, 54), FVector2D(90, 120), FLinearColor(0.2f, 0.16f, 0.1f), 6);
			P.Frame(W0 + FVector2D(0, 54), FVector2D(90, 120), FLinearColor(0.75f, 0.58f, 0.3f, 0.6f), 2);
			P.Text(FString::FromInt(Dr->LockDigits[i]), W0 + FVector2D(45, 66), 64, CAccent, 2, 0.5f);
			Button(TEXT("▼"), W0 + FVector2D(0, 184), FVector2D(90, 44), [Dr, i] { Dr->LockStep(i, -1); });
		}
		P.Text(Dr->LockMsg, FVector2D(VW / 2, C0.Y + 345), 18, CRed, 1, 0.5f);
		P.Next();
		ButtonRow({ { TEXT("轉開"), [Dr] { Dr->TryLock(); } }, { TEXT("離開"), [Dr] { Dr->CloseLock(); } } }, VW / 2, C0.Y + 390);
	}
	else if (Dr->bOver && !Dr->EndTitle.IsEmpty() && Dr->Dying <= 0 && Dr->EndDelay <= 0)
	{
		P.Next();
		const FLinearColor TC = Dr->bWin ? CText : FLinearColor(0.82f, 0.18f, 0.14f);
		P.Text(Dr->EndTitle, FVector2D(VW / 2, 120), 70, TC, 2, 0.5f);
		P.Text(Dr->EndSub, FVector2D(VW / 2, 232), 22, CText, 0, 0.5f);
		const FString Rep = Dr->ReportText(false);
		P.Para(Rep, FVector2D(VW / 2 - 400, 300), 15, CDim, 0, 800, 24);
		P.Next();
		if (!Dr->bWin)
			ButtonRow({ { TEXT("從存檔點重來"), [Dr] { Dr->Respawn(); } }, { TEXT("從頭開始"), [Dr] { Dr->NewGame(); } },
				{ TEXT("複製測試數據"), [this, Dr] { Dr->CopyReport(); Toast = TEXT("已複製到剪貼簿"); ToastT = 2.f; } }, { TEXT("調整數值"), [Dr] { Dr->TogglePanel(); } } }, VW / 2, 760, 200);
		else
			ButtonRow({ { TEXT("從頭開始"), [Dr] { Dr->NewGame(); } }, { TEXT("複製測試數據"), [this, Dr] { Dr->CopyReport(); Toast = TEXT("已複製到剪貼簿"); ToastT = 2.f; } },
				{ TEXT("離開遊戲"), [Dr] { Dr->QuitGame(); } } }, VW / 2, 760, 200);
	}
	else if (Dr->bPaused)
	{
		Dim(0.7f);
		P.Text(TEXT("暫停"), FVector2D(VW / 2, 150), 52, CText, 2, 0.5f);
		Controls(FVector2D(VW / 2 - 300, 280), false);
		P.Next();
		ButtonRow({ { TEXT("繼續"), [Dr] { Dr->SetPaused(false); } }, { TEXT("從頭開始"), [Dr] { Dr->NewGame(); } }, { TEXT("離開遊戲"), [Dr] { Dr->QuitGame(); } } }, VW / 2, 560);
	}

	// ======================== tuning panel ========================
	if (Dr->bPanel)
	{
		P.Next();
		const float PW = 600, X0 = VW - PW;
		P.Rect(FVector2D(X0, 0), FVector2D(PW, 900), FLinearColor(0.035f, 0.034f, 0.038f, 0.94f));
		P.Rect(FVector2D(X0, 0), FVector2D(1, 900), FLinearColor(1, 1, 1, 0.1f));
		P.Next();
		const float HW = P.Text(TEXT("數值調整"), FVector2D(X0 + 28, 20), 22, CText, 1);
		P.Text(TEXT("改了立刻生效，會自動記住"), FVector2D(X0 + 44 + HW, 27), 14, CDim);
		const TArray<FParamDef>& Defs = AHorrorDirector::ParamDefs();
		for (int32 i = 0; i < Defs.Num(); ++i)
		{
			const FParamDef& Def = Defs[i];
			const float Y = 66 + i * 29.f;
			const float V = Dr->P.FindRef(Def.Key);
			P.Text(Def.Label, FVector2D(X0 + 28, Y), 14, CText);
			const FVector2D BarP(X0 + 230, Y + 4), BarS(230, 14);
			const bool bHover = FBox2D(BarP - FVector2D(0, 6), BarP + BarS + FVector2D(0, 6)).IsInside(Mouse) || DragSlider == i;
			P.Rect(BarP + FVector2D(0, 5), FVector2D(BarS.X, 4), FLinearColor(1, 1, 1, bHover ? 0.2f : 0.1f), 2);
			const float K = (V - Def.Min) / FMath::Max(0.0001f, Def.Max - Def.Min);
			P.Rect(BarP + FVector2D(0, 5), FVector2D(BarS.X * K, 4), CAccent, 2);
			P.Dot(BarP + FVector2D(BarS.X * K, 7), bHover ? 7.f : 5.5f, bHover ? FLinearColor::White : CAccent);
			P.Text(FString::Printf(TEXT("%g %s"), V, Def.Unit), FVector2D(X0 + 476, Y), 14, CText);
			Btns.Add({ FBox2D(BarP - FVector2D(8, 7), BarP + BarS + FVector2D(8, 7)), nullptr, i });
		}
		const float BY = 66 + Defs.Num() * 29.f + 12;
		Button(TEXT("恢復預設值"), FVector2D(X0 + 28, BY), FVector2D(170, 40), [Dr] { Dr->ResetParams(); });
		Button(TEXT("從頭開始"), FVector2D(X0 + 212, BY), FVector2D(170, 40), [Dr] { Dr->NewGame(); });
		Button(TEXT("複製測試數據"), FVector2D(X0 + 396, BY), FVector2D(170, 40), [this, Dr] { Dr->CopyReport(); Toast = TEXT("已複製到剪貼簿"); ToastT = 2.f; });
		P.Text(TEXT("即時數值與紀錄"), FVector2D(X0 + 28, BY + 56), 15, CAccent, 1);
		const float Used = P.Para(Dr->DebugText(), FVector2D(X0 + 28, BY + 84), 12.5f, CText, 0, PW - 56, 19, 0, false);
		const TArray<FString> Rep = P.Wrap(Dr->ReportText(false), 0, 12.5f, PW - 56);
		const int32 MaxLines = FMath::Max(0, FMath::FloorToInt((900 - 70 - (BY + 92 + Used)) / 19));
		for (int32 i = 0; i < FMath::Min(MaxLines, Rep.Num()); ++i) P.Text(Rep[i], FVector2D(X0 + 28, BY + 92 + Used + i * 19), 12.5f, CDim, 0, 0, false);
		P.Next();
		Button(TEXT("關閉（Tab）"), FVector2D(X0 + 28, 900 - 58), FVector2D(PW - 56, 40), [Dr] { Dr->TogglePanel(); }, true);
	}

	// ======================== toast + cursor ========================
	P.Next();
	if (ToastT > 0) P.Text(Toast, FVector2D(VW / 2, 60), 18, FLinearColor(CText.R, CText.G, CText.B, FMath::Clamp(ToastT, 0.f, 1.f)), 1, 0.5f);
	const bool bUI = Dr->Blocked();
	if (bUI) { P.Dot(Mouse, 3.5f, CText); P.Ring(Mouse, 10, FLinearColor(1, 1, 1, 0.45f)); }
	else if (Dr->NavZone == 0)
	{
		if (!Dr->HoverLabel.IsEmpty())
		{
			P.Ring(Mouse, 15 + 1.5f * FMath::Sin(T * 5), CAccent, 2);
			P.Dot(Mouse, 3, CAccent);
			const float W = P.Measure(Dr->HoverLabel, 1, 17).X;
			P.Rect(Mouse + FVector2D(24, 14), FVector2D(W + 22, 32), FLinearColor(0, 0, 0, 0.55f), 16);
			P.Text(Dr->HoverLabel, Mouse + FVector2D(35, 19), 17, CText, 1);
		}
		else
		{
			P.Dot(Mouse, 2.5f, FLinearColor(1, 1, 1, 0.75f));
			P.Ring(Mouse, 11, FLinearColor(1, 1, 1, 0.22f), 1.2f);
		}
	}
	return P.Layer + 3;
}
