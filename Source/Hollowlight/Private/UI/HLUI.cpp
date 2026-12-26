// EMBERHOME: menus, HUD overlay, touch controls and the procedural serif title. (CLAUDE.md: UI)
#include "UI/HLUI.h"

#include "Core/HLLevel.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/HLGame.h"
#include "Game/HLSaveGame.h"
#include "Render/HLDraw.h"
#include "Rendering/SlateRenderer.h"
#include "CanvasItem.h"

using namespace HL;

namespace
{
	const FLinearColor Ink = HLColor(0xebe7dc);
	const FLinearColor Dim = HLColor(0x9d9a92);
	const FLinearColor Faint = HLColor(0x6d6b66);
	const FLinearColor Ember = HLColor(0xffc46e);

	FLinearColor WithAlpha(FLinearColor C, double A)
	{
		C.A *= (float)FMath::Clamp(A, 0.0, 1.0);
		return C;
	}

	FString Roman(int32 N)
	{
		static const int32 Val[] = { 50, 40, 10, 9, 5, 4, 1 };
		static const TCHAR* Sym[] = { TEXT("L"), TEXT("XL"), TEXT("X"), TEXT("IX"), TEXT("V"), TEXT("IV"), TEXT("I") };
		FString Out;
		for (int32 I = 0; I < 7 && N > 0; ++I)
		{
			while (N >= Val[I]) { Out += Sym[I]; N -= Val[I]; }
		}
		return Out;
	}

	FString FormatTime(double Seconds)
	{
		const int32 M = FMath::FloorToInt(Seconds / 60.0);
		const double S = Seconds - M * 60.0;
		return FString::Printf(TEXT("%d:%04.1f"), M, S);
	}

	// ---------------------------------------------------------------------------------------------
	// Text through the Slate font cache (crisp at any size).

	FSlateFontInfo FontInfo(UFont* Font, double Px, int32 Spacing, bool bBold)
	{
		FSlateFontInfo Info(Font, FMath::Max(1, FMath::RoundToInt(Px * 0.75)), bBold ? FName(TEXT("Bold")) : FName(TEXT("Light")));
		Info.LetterSpacing = Spacing;
		return Info;
	}

	FVector2D Measure(const FString& S, const FSlateFontInfo& Info, double Px)
	{
		if (FSlateApplication::IsInitialized())
		{
			const TSharedRef<FSlateFontMeasure> M = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			return M->Measure(S, Info);
		}
		return FVector2D(S.Len() * Px * 0.55, Px * 1.2);
	}

	struct FText2
	{
		FHLDraw& D;
		UCanvas* Canvas;
		UFont* Font;

		// Align: 0 left, 0.5 centre, 1 right. Y is the vertical centre of the line.
		FVector2D Draw(const FString& S, double X, double Y, double Px, const FLinearColor& Color, double Align = 0.5, int32 Spacing = 0, bool bBold = false)
		{
			if (!Font || S.IsEmpty() || Color.A <= 0.001f) { return FVector2D::ZeroVector; }
			D.Flush();
			const FSlateFontInfo Info = FontInfo(Font, Px, Spacing, bBold);
			const FVector2D Size = Measure(S, Info, Px);
			FCanvasTextItem Item(FVector2D(X - Size.X * Align, Y - Size.Y * 0.5), FText::FromString(S), Info, Color);
			Item.BlendMode = SE_BLEND_Translucent;
			// A soft shadow keeps text legible over bright mist.
			Item.EnableShadow(FLinearColor(0, 0, 0, 0.6f * Color.A), FVector2D(1, 1) * FMath::Max(1.0, Px * 0.05));
			Canvas->DrawItem(Item);
			return Size;
		}

		FVector2D Size(const FString& S, double Px, int32 Spacing = 0, bool bBold = false) const
		{
			return Measure(S, FontInfo(Font, Px, Spacing, bBold), Px);
		}
	};

	// ---------------------------------------------------------------------------------------------
	// Serif glyphs, drawn in pixels. Coordinates in letter heights: x right, y up from the baseline.

	double GlyphAdvance(TCHAR C)
	{
		switch (C)
		{
		case 'H': return 0.66;
		case 'O': return 0.78;
		case 'L': return 0.56;
		case 'W': return 1.02;
		case 'I': return 0.22;
		case 'G': return 0.76;
		case 'T': return 0.68;
		case 'V': return 0.66;
		case 'X': return 0.66;
		case 'E': return 0.58;
		case 'M': return 0.86;
		case 'B': return 0.62;
		case 'R': return 0.64;
		default: return 0.40;
		}
	}

	struct FGlyphPen
	{
		FHLDraw& D;
		double OX, BY, H;
		FLinearColor C;
		double Thick() const { return 0.088 * H; }
		double Thin() const { return 0.030 * H; }
		FVector2D P(double X, double Y) const { return FVector2D(OX + X * H, BY - Y * H); }
		void Bar(double X0, double Y0, double X1, double Y1) const
		{
			const FVector2D A = P(X0, Y0), B = P(X1, Y1);
			D.Rect(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y), FMath::Max(A.X, B.X), FMath::Max(A.Y, B.Y), C);
		}
		void Stroke(double X0, double Y0, double X1, double Y1, double W) const
		{
			const FVector2D A = P(X0, Y0), B = P(X1, Y1);
			D.Line(A.X, A.Y, B.X, B.Y, W, C);
		}
		void Stem(double XC) const { Bar(XC - 0.044, 0, XC + 0.044, 1); }
		void Serif(double XC, double Y, double Half = 0.1) const
		{
			const double T = 0.03;
			Bar(XC - Half, Y > 0.5 ? Y - T : Y, XC + Half, Y > 0.5 ? Y : Y + T);
			// bracket the serif into the stem
			const double Dir = Y > 0.5 ? -1 : 1;
			const FVector2D A = P(XC - 0.075, Y + Dir * T), B = P(XC + 0.075, Y + Dir * T), K = P(XC, Y + Dir * (T + 0.07));
			D.Tri(A.X, A.Y, B.X, B.Y, K.X, K.Y, C);
		}
		// Ring with vertical stress between angles (degrees, 0 = right, counter-clockwise, y up).
		void Bowl(double CX, double CY, double RX, double RY, double A0, double A1) const
		{
			const int N = 40;
			for (int I = 0; I < N; ++I)
			{
				const double T0 = FMath::DegreesToRadians(FMath::Lerp(A0, A1, double(I) / N));
				const double T1 = FMath::DegreesToRadians(FMath::Lerp(A0, A1, double(I + 1) / N));
				auto Outer = [&](double T) { return P(CX + FMath::Cos(T) * RX, CY + FMath::Sin(T) * RY); };
				auto Inner = [&](double T) { return P(CX + 0.012 + FMath::Cos(T) * (RX - 0.092), CY + FMath::Sin(T) * (RY - 0.034)); };
				D.Quad(Outer(T0), Outer(T1), Inner(T1), Inner(T0), C);
			}
		}
	};

	void DrawGlyph(FHLDraw& D, TCHAR Ch, double OX, double BY, double H, const FLinearColor& Col)
	{
		const FGlyphPen G{ D, OX, BY, H, Col };
		switch (Ch)
		{
		case 'H':
			G.Stem(0.10); G.Stem(0.56);
			G.Bar(0.10, 0.50, 0.56, 0.53);
			G.Serif(0.10, 1); G.Serif(0.10, 0); G.Serif(0.56, 1); G.Serif(0.56, 0);
			break;
		case 'O':
			G.Bowl(0.39, 0.5, 0.37, 0.515, 0, 360);
			break;
		case 'L':
			G.Stem(0.10);
			G.Bar(0.10, 0, 0.52, 0.032);
			G.Bar(0.49, 0, 0.52, 0.16);
			G.Serif(0.10, 1); G.Bar(0.0, 0, 0.12, 0.03);
			break;
		case 'W':
			G.Stroke(0.05, 1, 0.28, 0.0, G.Thick());
			G.Stroke(0.28, 0.0, 0.51, 0.93, G.Thin() * 1.2);
			G.Stroke(0.51, 0.93, 0.74, 0.0, G.Thick());
			G.Stroke(0.74, 0.0, 0.97, 1, G.Thin() * 1.2);
			G.Bar(-0.04, 0.97, 0.16, 1.0); G.Bar(0.43, 0.97, 0.59, 1.0); G.Bar(0.88, 0.97, 1.05, 1.0);
			break;
		case 'I':
			G.Stem(0.11); G.Serif(0.11, 1); G.Serif(0.11, 0);
			break;
		case 'G':
			G.Bowl(0.39, 0.5, 0.36, 0.515, 18, 338);
			G.Bar(0.44, 0.40, 0.72, 0.43);
			G.Bar(0.64, 0.06, 0.72, 0.43);
			G.Bar(0.66, 0.70, 0.69, 0.86);
			break;
		case 'T':
			G.Bar(0.0, 0.97, 0.68, 1.0);
			G.Bar(0.0, 0.84, 0.03, 1.0); G.Bar(0.65, 0.84, 0.68, 1.0);
			G.Stem(0.34); G.Serif(0.34, 0);
			break;
		case 'V':
			G.Stroke(0.03, 1, 0.33, 0.0, G.Thick());
			G.Stroke(0.33, 0.0, 0.63, 1, G.Thin() * 1.2);
			G.Bar(-0.06, 0.97, 0.14, 1.0); G.Bar(0.54, 0.97, 0.72, 1.0);
			break;
		case 'X':
			G.Stroke(0.06, 1, 0.60, 0.0, G.Thick());
			G.Stroke(0.60, 1, 0.06, 0.0, G.Thin() * 1.2);
			G.Bar(-0.04, 0.97, 0.18, 1.0); G.Bar(0.50, 0.97, 0.70, 1.0);
			G.Bar(-0.04, 0.0, 0.18, 0.03); G.Bar(0.48, 0.0, 0.70, 0.03);
			break;
		case 'E':
			G.Stem(0.10);
			G.Bar(0.10, 0.97, 0.52, 1.0); G.Bar(0.49, 0.84, 0.52, 1.0);     // top arm + beak serif
			G.Bar(0.10, 0.50, 0.44, 0.53); G.Bar(0.41, 0.43, 0.44, 0.60);   // middle arm
			G.Bar(0.10, 0.0, 0.54, 0.03); G.Bar(0.51, 0.0, 0.54, 0.17);     // bottom arm + beak serif
			G.Bar(0.0, 0.97, 0.12, 1.0); G.Bar(0.0, 0.0, 0.12, 0.03);
			break;
		case 'M':
			G.Stroke(0.08, 0.0, 0.08, 1.0, G.Thin() * 1.3);                // thin left stem
			G.Stroke(0.08, 1.0, 0.43, 0.02, G.Thick());                    // thick diagonal down
			G.Stroke(0.43, 0.02, 0.76, 1.0, G.Thin() * 1.3);               // thin diagonal up
			G.Stem(0.76);                                                 // thick right stem
			G.Bar(-0.02, 0.0, 0.18, 0.03); G.Bar(0.66, 0.0, 0.86, 0.03);
			G.Bar(-0.02, 0.97, 0.10, 1.0); G.Serif(0.76, 1);
			break;
		case 'B':
			G.Stem(0.10);
			G.Bar(0.10, 0.97, 0.36, 1.0); G.Bar(0.10, 0.49, 0.37, 0.52); G.Bar(0.10, 0.0, 0.37, 0.03);
			G.Bowl(0.36, 0.755, 0.20, 0.245, -90, 90);
			G.Bowl(0.37, 0.255, 0.24, 0.255, -90, 90);
			G.Bar(0.0, 0.97, 0.12, 1.0); G.Bar(0.0, 0.0, 0.12, 0.03);
			break;
		case 'R':
			G.Stem(0.10);
			G.Bar(0.10, 0.97, 0.36, 1.0); G.Bar(0.10, 0.475, 0.36, 0.505);
			G.Bowl(0.36, 0.7375, 0.21, 0.2625, -90, 90);
			G.Stroke(0.33, 0.49, 0.58, 0.015, G.Thick());                  // leg
			G.Bar(0.0, 0.97, 0.12, 1.0); G.Bar(0.0, 0.0, 0.20, 0.03); G.Bar(0.50, 0.0, 0.66, 0.03);
			break;
		default:
			break;
		}
	}

	// ---------------------------------------------------------------------------------------------

	struct FScreenCtx
	{
		FHLDraw& D;
		UCanvas* Canvas;
		FHLGame& Game;
		const FHLUiContext& Ctx;
		FText2 Text;
		double W, H;
		double U;   // one "unit": screen height / 400

		// A text button; registers its box with the game for pointer and keyboard input.
		void Button(const FString& Label, double CX, double CY, double Px, EHLAction Action, int32 Param = 0, bool bEnabled = true, double Alpha = 1.0)
		{
			const FVector2D S = Text.Size(Label, Px, 180);
			const double PadX = Px * 0.9, PadY = FMath::Max(Px * 0.45, (0.11 * H - S.Y) * 0.5);
			FHLButton B;
			B.Box = FBox2D(FVector2D(CX - S.X * 0.5 - PadX, CY - S.Y * 0.5 - PadY), FVector2D(CX + S.X * 0.5 + PadX, CY + S.Y * 0.5 + PadY));
			B.Action = Action;
			B.Param = Param;
			B.bEnabled = bEnabled;
			const int32 Index = Game.Buttons.Add(B);
			const bool bFocus = Index == Game.Focus && bEnabled;
			const FLinearColor Col = WithAlpha(bEnabled ? (bFocus ? Ink : Dim) : Faint, Alpha);
			Text.Draw(Label, CX, CY, Px, Col, 0.5, 180);
			if (bFocus)
			{
				const double Y = CY + S.Y * 0.5 + Px * 0.12;
				D.SetBlend(SE_BLEND_Translucent);
				D.SetTransform(1, 0, 0);
				D.Rect(CX - S.X * 0.5, Y, CX + S.X * 0.5, Y + FMath::Max(1.0, U * 0.6), WithAlpha(Ember, 0.8 * Alpha));
				D.SetBlend(SE_BLEND_Additive);
				D.Glow(CX - S.X * 0.5 - Px * 0.7, CY, Px * 0.55, FLinearColor(0.6f * (float)Alpha, 0.35f * (float)Alpha, 0.1f * (float)Alpha, 1), FLinearColor(0, 0, 0, 1), 12);
				D.SetBlend(SE_BLEND_Translucent);
			}
		}

		void Darken(double Alpha)
		{
			D.SetBlend(SE_BLEND_Translucent);
			D.SetTransform(1, 0, 0);
			D.ScreenRect(0, 0, W, H, FLinearColor(0, 0, 0, (float)Alpha));
		}

		double SafeL() const { return Ctx.Safe.X; }
		double SafeT() const { return Ctx.Safe.Y; }
		double SafeR() const { return Ctx.Safe.Z; }
		double SafeB() const { return Ctx.Safe.W; }
	};

	FString ControlsHint(const FHLUiContext& Ctx)
	{
		return Ctx.bShowTouch ? FString(TEXT("hold  ◀  ▶  to run   ·   JUMP   ·   SLIDE   ·   or swipe up / down"))
		                      : FString(TEXT("← →  or  A D  to run   ·   SPACE  jump   ·   S  ↓  slide   ·   E  whistle / take / use   ·   ESC  pause"));
	}

	// The round button is named for what it would do right now.
	const TCHAR* ActLabel(const HL::FSim& Sim)
	{
		switch (Sim.ActKind())
		{
		case HL::EActKind::Take: return TEXT("TAKE");
		case HL::EActKind::Use: return TEXT("USE");
		case HL::EActKind::Lever: return TEXT("PULL");
		default: return TEXT("WHISTLE");
		}
	}

	// Whistling is for the dog: no dog, nothing in reach, no button.
	bool ShowAct(const HL::FSim& Sim)
	{
		return Sim.Dog.Active || Sim.ActKind() != HL::EActKind::Whistle;
	}

	// How hard a level is: five little flames, lit as far as it goes.
	void DrawDanger(FScreenCtx& S, double CX, double CY, double H, int32 Danger, double Alpha)
	{
		S.D.SetTransform(1, 0, 0);
		for (int32 K = 0; K < 5; ++K)
		{
			const bool bLit = K < Danger;
			const double X = CX + (K - 2) * H * 1.15, Sway = FMath::Sin(S.Game.RealTime * 5.0 + K * 1.7) * H * 0.05;
			const FLinearColor C = bLit ? WithAlpha(Ember, Alpha) : WithAlpha(Faint, Alpha * 0.55);
			S.D.SetBlend(SE_BLEND_Translucent);
			S.D.Circle(X, CY + H * 0.18, H * 0.27, C, 14);
			S.D.Tri(X - H * 0.265, CY + H * 0.13, X + H * 0.265, CY + H * 0.13, X + Sway, CY - H * 0.55, C);
			if (bLit)
			{
				S.D.SetBlend(SE_BLEND_Additive);
				S.D.Glow(X, CY, H * 1.1, FLinearColor(0.22f * (float)Alpha, 0.13f * (float)Alpha, 0.04f * (float)Alpha, 1), FLinearColor(0, 0, 0, 1), 12);
				S.D.SetBlend(SE_BLEND_Translucent);
			}
		}
	}

	// The lantern's growth: its name, and a line of light filling toward the next.
	void DrawLantern(FScreenCtx& S, double CY, double Points, double Alpha)
	{
		const int32 Rank = FHLGame::RankFor((int32)(Points + 0.001));
		const bool bTop = Rank == FHLGame::kRanks - 1;
		const double From = FHLGame::RankAt(Rank), To = FHLGame::RankAt(Rank + 1);
		const double K = bTop ? 1.0 : FMath::Clamp((Points - From) / FMath::Max(1.0, To - From), 0.0, 1.0);
		const double HalfW = S.H * 0.2, X0 = S.W * 0.5 - HalfW, X = X0 + HalfW * 2.0 * K, T = FMath::Max(1.5, S.U * 0.7);
		S.Text.Draw(FString::Printf(TEXT("your lantern   ·   %s"), FHLGame::RankName(Rank)), S.W * 0.5, CY - S.H * 0.03, S.H * 0.024, WithAlpha(Ink, Alpha), 0.5, 140);
		S.D.SetTransform(1, 0, 0);
		S.D.SetBlend(SE_BLEND_Translucent);
		S.D.Rect(X0, CY, X0 + HalfW * 2.0, CY + T, WithAlpha(Faint, Alpha * 0.7));
		S.D.Rect(X0, CY, X, CY + T, WithAlpha(Ember, Alpha));
		S.D.SetBlend(SE_BLEND_Additive);
		const float A = (float)Alpha;
		S.D.Glow(X, CY + T * 0.5, S.H * (0.018 + 0.004 * Rank), FLinearColor(0.9f * A, 0.55f * A, 0.18f * A, 1), FLinearColor(0, 0, 0, 1), 18);
		S.D.SetBlend(SE_BLEND_Translucent);
	}

	// A thin chevron: Dir 0 left, 1 right, 2 up, 3 down.
	void DrawChevron(FScreenCtx& S, double X, double Y, double R, int32 Dir, const FLinearColor& C)
	{
		const FVector2D F = Dir == 0 ? FVector2D(-1, 0) : Dir == 1 ? FVector2D(1, 0) : Dir == 2 ? FVector2D(0, -1) : FVector2D(0, 1);
		const FVector2D N(-F.Y, F.X), Tip = FVector2D(X, Y) + F * R * 0.5, A = FVector2D(X, Y) - F * R * 0.35 + N * R * 0.8, B = FVector2D(X, Y) - F * R * 0.35 - N * R * 0.8;
		const double W = FMath::Max(2.0, R * 0.16);
		S.D.SetTransform(1, 0, 0);
		S.D.SetBlend(SE_BLEND_Translucent);
		S.D.Line(A.X, A.Y, Tip.X, Tip.Y, W, C);
		S.D.Line(B.X, B.Y, Tip.X, Tip.Y, W, C);
	}

	void DrawTitle(FScreenCtx& S)
	{
		// The world is the menu: the level the player has reached, playing itself, and very little else.
		FHLGame& G = S.Game;
		const double In = SmoothStep(0.2, 1.8, G.ScreenTime);
		S.D.SetTransform(1, 0, 0);
		S.D.SetBlend(SE_BLEND_Translucent);
		S.D.RectV(0, 0, S.W, S.H * 0.55, FLinearColor(0, 0, 0, (float)(0.5 * In)), FLinearColor(0, 0, 0, (float)(0.12 * In)));
		S.D.RectV(0, S.H * 0.55, S.W, S.H, FLinearColor(0, 0, 0, (float)(0.12 * In)), FLinearColor(0, 0, 0, (float)(0.78 * In)));

		const double TitleH = S.H * 0.1;
		FHLUI::DrawSerifWord(S.D, TEXT("EMBERHOME"), S.W * 0.5, S.H * 0.33, TitleH, TitleH * 0.5, WithAlpha(Ink, In));

		const bool bStarted = G.Save->LastLevel > 0 || G.Save->UnlockedLevels > 1 || G.Save->LastCheckpoint >= 0;
		const double BIn = SmoothStep(0.9, 2.2, G.ScreenTime);
		const double Y0 = S.H * 0.7;
		S.Button(bStarted ? TEXT("CONTINUE") : TEXT("PLAY"), S.W * 0.5, Y0, S.H * 0.046, EHLAction::Play, 0, true, BIn);
		if (bStarted)
		{
			S.Text.Draw(FString::Printf(TEXT("%s   %s"), *Roman(G.Save->LastLevel + 1), UTF8_TO_TCHAR(GetLevels()[G.Save->LastLevel].Name.c_str())),
				S.W * 0.5, Y0 + S.H * 0.065, S.H * 0.023, WithAlpha(Dim, BIn * 0.9), 0.5, 140);
		}
		const double Y1 = S.H * 0.89, Px = S.H * 0.027, Sp = S.H * 0.32;
		const bool bQuit = FHLGame::PlatformHasQuitButton();
		S.Button(TEXT("LEVELS"), S.W * 0.5 - Sp * (bQuit ? 1.0 : 0.5), Y1, Px, EHLAction::Levels, 0, true, BIn);
		S.Button(TEXT("SETTINGS"), S.W * 0.5 + Sp * (bQuit ? 0.0 : 0.5), Y1, Px, EHLAction::Settings, 0, true, BIn);
		if (bQuit) { S.Button(TEXT("QUIT"), S.W * 0.5 + Sp, Y1, Px, EHLAction::Quit, 0, true, BIn); }
	}

	void DrawBack(FScreenCtx& S, double Alpha)
	{
		S.Button(TEXT("‹  BACK"), S.SafeL() + S.H * 0.13, S.SafeT() + S.H * 0.08, S.H * 0.028, EHLAction::Back, 0, true, Alpha);
	}

	FString FormatClock(double Seconds)
	{
		const int32 Ms = FMath::FloorToInt(Seconds * 1000.0 + 0.5);
		return FString::Printf(TEXT("%d:%02d.%03d"), Ms / 60000, (Ms / 1000) % 60, Ms % 1000);
	}

	void DrawLevelSelect(FScreenCtx& S)
	{
		// The chosen level fills the screen, playing itself. Swipe, tap a numeral or use the arrows to move
		// along the road; tap the picture to go in.
		FHLGame& G = S.Game;
		const double In = SmoothStep(0.0, 0.5, G.ScreenTime);
		const int32 I = G.StripTarget, N = G.NumLevels();
		const bool bOpen = I < G.Save->UnlockedLevels;
		S.Darken(G.StripFade * (bOpen || G.StripShown != I ? 1.0 : 0.94));
		S.D.SetTransform(1, 0, 0);
		S.D.SetBlend(SE_BLEND_Translucent);
		S.D.RectV(0, 0, S.W, S.H * 0.26, FLinearColor(0, 0, 0, (float)(0.66 * In)), FLinearColor(0, 0, 0, 0));
		S.D.RectV(0, S.H * 0.42, S.W, S.H * 0.78, FLinearColor(0, 0, 0, 0), FLinearColor(0, 0, 0, (float)(0.84 * In)));
		S.D.Rect(0, S.H * 0.78, S.W, S.H, FLinearColor(0, 0, 0, (float)(0.84 * In)));

		static const TCHAR* Chapters[] = { TEXT("THE WAY HOME"), TEXT("THE LONG DARK") };
		S.Text.Draw(Chapters[FMath::Clamp(I / FHLGame::kChapterSize, 0, 1)], S.W * 0.5, S.SafeT() + S.H * 0.08, S.H * 0.026, WithAlpha(Dim, In), 0.5, 500);
		S.Text.Draw(FString::Printf(TEXT("%d of %d lights home"), G.NumCleared(), N), S.W - S.SafeR() - S.H * 0.06, S.SafeT() + S.H * 0.08, S.H * 0.021, WithAlpha(Faint, In), 1.0, 60);
		DrawBack(S, In);

		// The arrows, then the picture itself.
		auto Arrow = [&](int32 Dir, int32 To)
		{
			const double X = Dir == 0 ? S.SafeL() + S.H * 0.08 : S.W - S.SafeR() - S.H * 0.08, Y = S.H * 0.45, R = S.H * 0.03;
			FHLButton B;
			B.Box = FBox2D(FVector2D(X - R * 3.0, Y - R * 4.5), FVector2D(X + R * 3.0, Y + R * 4.5));
			B.Action = EHLAction::StripTo;
			B.Param = To;
			B.bEnabled = To >= 0 && To < N;
			G.Buttons.Add(B);
			if (B.bEnabled) { DrawChevron(S, X, Y, R, Dir, WithAlpha(Ink, In * 0.6)); }
		};
		Arrow(0, I - 1);
		Arrow(1, I + 1);
		{
			FHLButton B;
			B.Box = FBox2D(FVector2D(S.W * 0.2, S.H * 0.18), FVector2D(S.W * 0.8, S.H * 0.82));
			B.Action = EHLAction::SelectLevel;
			B.Param = I;
			B.bEnabled = bOpen;
			G.Buttons.Add(B);
		}

		const double CX = S.W * 0.5;
		const HL::FLevelDef& L = GetLevels()[I];
		if (bOpen)
		{
			S.Text.Draw(UTF8_TO_TCHAR(L.Name.c_str()), CX, S.H * 0.6, S.H * 0.058, WithAlpha(Ink, In), 0.5, 80);
			DrawDanger(S, CX, S.H * 0.672, S.H * 0.024, L.Danger, In);

			// what has been found and won here
			const float Best = G.Save->BestTimes.IsValidIndex(I) ? G.Save->BestTimes[I] : 0.f;
			const double Y = S.H * 0.728, Gap = S.H * 0.032;
			S.D.SetTransform(1, 0, 0);
			for (int32 K = 0; K < 3; ++K)
			{
				const bool bGot = G.Save->EmberMask.IsValidIndex(I) && ((G.Save->EmberMask[I] >> K) & 1);
				const double X = CX - S.H * 0.17 + K * Gap, R = S.H * 0.0095;
				S.D.SetBlend(SE_BLEND_Translucent);
				S.D.Quad(FVector2D(X, Y - R), FVector2D(X + R * 0.75, Y), FVector2D(X, Y + R), FVector2D(X - R * 0.75, Y), bGot ? WithAlpha(Ember, In) : WithAlpha(Faint, In * 0.6));
			}
			S.Text.Draw(Best > 0 ? FormatClock(Best) : FString(TEXT("not yet home")), CX, Y, S.H * 0.021, WithAlpha(Dim, In), 0.5, 40);
			const int32 Bits = G.Save->Medals.IsValidIndex(I) ? G.Save->Medals[I] : 0;
			S.D.SetTransform(1, 0, 0);
			for (int32 K = 0; K < 3; ++K)
			{
				const double X = CX + S.H * 0.17 - (2 - K) * Gap, R = S.H * 0.0085;
				S.D.SetBlend(SE_BLEND_Translucent);
				if ((Bits >> K) & 1) { S.D.Circle(X, Y, R, WithAlpha(Ember, In), 14); }
				else { S.D.Ring(X, Y, R * 0.75, R, WithAlpha(Faint, In * 0.8), WithAlpha(Faint, In * 0.8), 14); }
			}
			const float Beat = (float)(0.75 + 0.25 * FMath::Sin(G.RealTime * 2.4));
			S.Text.Draw(S.Ctx.bShowTouch ? TEXT("tap to go in") : TEXT("ENTER   go in"), CX, S.H * 0.785, S.H * 0.024, WithAlpha(Ember, In * Beat), 0.5, 200);
		}
		else
		{
			S.Text.Draw(TEXT("·   ·   ·"), CX, S.H * 0.6, S.H * 0.05, WithAlpha(Faint, In), 0.5, 80);
			S.Text.Draw(TEXT("the light has not reached this far"), CX, S.H * 0.68, S.H * 0.024, WithAlpha(Dim, In), 0.5, 100);
		}

		// The road: every level a lamp on a line, lit once its light is home.
		const double Pitch = S.H * 0.16, LineY = S.H * 0.872;
		S.D.SetTransform(1, 0, 0);
		S.D.SetBlend(SE_BLEND_Translucent);
		const double L0 = FMath::Max(0.0, CX - G.StripPos * Pitch), L1 = FMath::Min(S.W, CX + (N - 1 - G.StripPos) * Pitch);
		S.D.Rect(L0, LineY - 0.5, L1, LineY + FMath::Max(1.0, S.U * 0.3), WithAlpha(Faint, In * 0.5));
		for (int32 K = 0; K < N; ++K)
		{
			const double X = CX + (K - G.StripPos) * Pitch;
			if (X < -Pitch || X > S.W + Pitch) { continue; }
			const double Near = FMath::Clamp(1.0 - FMath::Abs(K - G.StripPos), 0.0, 1.0);
			const bool bK = K < G.Save->UnlockedLevels, bHome = G.Save->BestTimes.IsValidIndex(K) && G.Save->BestTimes[K] > 0;
			const float A = (float)In;
			S.D.SetTransform(1, 0, 0);
			S.D.SetBlend(SE_BLEND_Translucent);
			S.D.Circle(X, LineY, S.H * (0.006 + 0.003 * Near), bHome ? WithAlpha(Ember, In) : WithAlpha(bK ? Dim : Faint, In), 14);
			if (bHome)
			{
				S.D.SetBlend(SE_BLEND_Additive);
				S.D.Glow(X, LineY, S.H * (0.022 + 0.016 * Near), FLinearColor(0.7f * A, 0.42f * A, 0.13f * A, 1), FLinearColor(0, 0, 0, 1), 16);
			}
			const double NH = S.H * (0.028 + 0.016 * Near);
			FHLUI::DrawSerifWord(S.D, Roman(K + 1), X, LineY + S.H * 0.032 + NH, NH, NH * 0.12, WithAlpha(bK ? (Near > 0.5 ? Ink : Dim) : Faint, In));
			FHLButton B;
			B.Box = FBox2D(FVector2D(X - Pitch * 0.48, S.H * 0.835), FVector2D(X + Pitch * 0.48, S.H));
			B.Action = EHLAction::StripTo;
			B.Param = K;
			G.Buttons.Add(B);
		}
	}

	void DrawSettings(FScreenCtx& S)
	{
		FHLGame& G = S.Game;
		const double In = SmoothStep(0.0, 0.35, G.ScreenTime);
		S.Darken(0.8 * In);
		S.Text.Draw(TEXT("SETTINGS"), S.W * 0.5, S.H * 0.14, S.H * 0.036, WithAlpha(Ink, In), 0.5, 600);
		const UHLSaveGame* Sv = G.Save;
		auto OnOff = [](bool b) { return b ? TEXT("ON") : TEXT("OFF"); };
		const bool bTouch = S.Ctx.bShowTouch || S.Ctx.bTouchDevice;
		const TCHAR* Touch = Sv->TouchMode == EHLTouchMode::Auto ? TEXT("AUTO") : (Sv->TouchMode == EHLTouchMode::On ? TEXT("ON") : TEXT("OFF"));
		const TCHAR* Size = Sv->PadScale < 0.9f ? TEXT("SMALL") : (Sv->PadScale < 1.1f ? TEXT("NORMAL") : TEXT("LARGE"));
		const double Px = S.H * 0.03, Step = S.H * 0.115, Y = S.H * 0.29, XL = S.W * 0.5 - S.H * 0.4, XR = S.W * 0.5 + S.H * 0.4;
		S.Button(FString::Printf(TEXT("MUSIC   %s"), OnOff(Sv->bMusic)), XL, Y, Px, EHLAction::ToggleMusic, 0, true, In);
		S.Button(FString::Printf(TEXT("SOUND   %s"), OnOff(Sv->bSound)), XL, Y + Step, Px, EHLAction::ToggleSound, 0, true, In);
		S.Button(FString::Printf(TEXT("HINTS   %s"), Sv->bHintsAlways ? TEXT("ALWAYS") : TEXT("WHEN STUCK")), XL, Y + Step * 2, Px, EHLAction::ToggleHints, 0, true, In);
		S.Button(FString::Printf(TEXT("TIMER   %s"), OnOff(Sv->bTimer)), XL, Y + Step * 3, Px, EHLAction::ToggleTimer, 0, true, In);
		S.Button(TEXT("PRIVACY POLICY"), XL, Y + Step * 4, Px, EHLAction::PrivacyPolicy, 0, true, In);
		double Row = 0;
		auto Right = [&](const FString& Label, EHLAction Action) { S.Button(Label, XR, Y + Step * Row, Px, Action, 0, true, In); Row += 1.0; };
		Right(FString::Printf(TEXT("TOUCH CONTROLS   %s"), Touch), EHLAction::CycleTouch);
		if (bTouch)
		{
			Right(FString::Printf(TEXT("PAD SIZE   %s"), Size), EHLAction::CyclePadSize);
			Right(TEXT("CALIBRATE TOUCH"), EHLAction::Calibrate);
		}
		Right(FString::Printf(TEXT("FILM GRAIN   %s"), OnOff(Sv->bFilmGrain)), EHLAction::ToggleGrain);
		Right(FString::Printf(TEXT("REDUCE FLASHING   %s"), OnOff(Sv->bReduceFlashing)), EHLAction::ToggleFlashing);
		S.Button(TEXT("CREDITS"), S.W * 0.5, Y + Step * 5, Px, EHLAction::Credits, 0, true, In);
		DrawBack(S, In);
	}

	void DrawCredits(FScreenCtx& S)
	{
		FHLGame& G = S.Game;
		const double In = SmoothStep(0.0, 0.35, G.ScreenTime);
		S.Darken(0.7 * In);
		FHLUI::DrawSerifWord(S.D, TEXT("EMBERHOME"), S.W * 0.5, S.H * 0.25, S.H * 0.06, S.H * 0.025, WithAlpha(Ink, In));
		const TCHAR* Lines[] = {
			TEXT("a game by Brainrot Interactive Studios"),
			TEXT(""),
			TEXT("every tree, raindrop and sound is generated as you play"),
			TEXT("no images, no recordings"),
			TEXT(""),
			TEXT("made with Unreal Engine"),
		};
		double Y = S.H * 0.38;
		for (const TCHAR* L : Lines)
		{
			S.Text.Draw(L, S.W * 0.5, Y, S.H * 0.026, WithAlpha(Dim, In), 0.5, 120);
			Y += S.H * 0.055;
		}
		DrawBack(S, In);
	}

	// "Touch the light": two taps on known spots measure how this screen reports touches.
	void DrawCalibrate(FScreenCtx& S)
	{
		FHLGame& G = S.Game;
		const double In = SmoothStep(0.0, 0.4, G.ScreenTime);
		const float A = (float)In;
		S.Darken(0.82);
		const FVector2D T = FHLGame::CalibrateTarget(G.CalibrateStep);
		const double X = T.X * S.W, Y = T.Y * S.H;
		const float Pulse = (float)(0.8 + 0.2 * FMath::Sin(G.RealTime * 4.0)) * A;
		S.D.SetTransform(1, 0, 0);
		S.D.SetBlend(SE_BLEND_Additive);
		S.D.Glow(X, Y, S.H * 0.16, FLinearColor(0.75f * Pulse, 0.45f * Pulse, 0.14f * Pulse, 1), FLinearColor(0, 0, 0, 1), 32);
		S.D.Glow(X, Y, S.H * 0.035, FLinearColor(1.f * A, 0.78f * A, 0.42f * A, 1), FLinearColor(0, 0, 0, 1), 20);
		S.D.SetBlend(SE_BLEND_Translucent);
		// a thin cross so the exact centre is clear
		const double C = S.H * 0.05, W = FMath::Max(1.0, S.U * 0.4);
		S.D.Rect(X - C, Y - W, X + C, Y + W, WithAlpha(Ink, 0.5 * In));
		S.D.Rect(X - W, Y - C, X + W, Y + C, WithAlpha(Ink, 0.5 * In));
		S.Text.Draw(TEXT("Touch the light"), S.W * 0.5, S.H * 0.14, S.H * 0.05, WithAlpha(Ink, In), 0.5, 120);
		S.Text.Draw(FString::Printf(TEXT("%s  ·  %d of %d"), G.CalibrateStep == 0 ? TEXT("tap the centre of the glow") : TEXT("and the next one"), G.CalibrateStep + 1, FHLGame::kCalibratePoints),
			S.W * 0.5, S.H * 0.22, S.H * 0.024, WithAlpha(Dim, In), 0.5, 160);
		S.Button(TEXT("SKIP"), S.W * 0.5, S.H - S.SafeB() - S.H * 0.09, S.H * 0.026, EHLAction::SkipCalibrate, 0, true, In * 0.8);
	}

	void DrawPaused(FScreenCtx& S)
	{
		FHLGame& G = S.Game;
		const double In = SmoothStep(0.0, 0.25, G.ScreenTime);
		S.Darken(0.62 * In);
		S.Text.Draw(G.bWelcome ? TEXT("WELCOME BACK") : TEXT("PAUSED"), S.W * 0.5, S.H * 0.17, S.H * 0.045, WithAlpha(Ink, In), 0.5, 600);
		S.Text.Draw(FString::Printf(TEXT("%s  ·  %s"), *Roman(G.LevelIndex + 1), UTF8_TO_TCHAR(G.CurrentLevel().Name.c_str())),
			S.W * 0.5, S.H * 0.24, S.H * 0.024, WithAlpha(Dim, In), 0.5, 200);
		const double Px = S.H * 0.03, Step = S.H * 0.08, Y = S.H * 0.36;
		DrawLantern(S, S.H * 0.9, G.LightPoints(), In * 0.9);
		if (G.bWelcome)
		{
			const int32 Cairns = (int32)G.CurrentLevel().Checkpoints.size();
			S.Text.Draw(FString::Printf(TEXT("you stopped at cairn %d of %d"), FMath::Max(0, G.Sim.CheckpointIndex) + 1, Cairns), S.W * 0.5, S.H * 0.295, S.H * 0.022, WithAlpha(Dim, In), 0.5, 160);
		}
		S.Button(G.bWelcome ? TEXT("CONTINUE") : TEXT("RESUME"), S.W * 0.5, Y, Px * (G.bWelcome ? 1.15 : 1.0), EHLAction::Resume, 0, true, In);
		S.Button(TEXT("RESTART FROM CHECKPOINT"), S.W * 0.5, Y + Step, Px, EHLAction::RestartCheckpoint, 0, true, In);
		S.Button(TEXT("RESTART LEVEL"), S.W * 0.5, Y + Step * 2, Px, EHLAction::RestartLevel, 0, true, In);
		S.Button(TEXT("LEVELS"), S.W * 0.5, Y + Step * 3, Px, EHLAction::Levels, 0, true, In);
		S.Button(TEXT("SETTINGS"), S.W * 0.5, Y + Step * 4, Px, EHLAction::Settings, 0, true, In);
		S.Button(TEXT("QUIT TO TITLE"), S.W * 0.5, Y + Step * 5, Px, EHLAction::QuitToTitle, 0, true, In);
	}

	// Three medals for a level: a clean run, every ember, a time under par. Lit once earned (ever); the ones
	// just won say so.
	void DrawMedals(FScreenCtx& S, double CY, double In)
	{
		FHLGame& G = S.Game;
		const int32 Bits = G.Save->Medals.IsValidIndex(G.LevelIndex) ? G.Save->Medals[G.LevelIndex] : 0;
		const FString Names[3] = { TEXT("NO FALLS"), TEXT("ALL EMBERS"), FString::Printf(TEXT("UNDER %s"), *FormatClock(G.CurrentLevel().Par)) };
		S.D.SetTransform(1, 0, 0);
		for (int32 K = 0; K < 3; ++K)
		{
			const double X = S.W * 0.5 + (K - 1) * S.H * 0.34, R = S.H * 0.026;
			const bool bLit = (Bits >> K) & 1, bNew = (G.NewMedals >> K) & 1;
			const double Pop = bNew ? 1.0 + 0.25 * FMath::Exp(-(G.ScreenTime - 0.9) * 4.0) * (G.ScreenTime > 0.9 ? 1.0 : 0.0) : 1.0;
			S.D.SetBlend(SE_BLEND_Translucent);
			S.D.Ring(X, CY, R * 0.86 * Pop, R * Pop, WithAlpha(bLit ? Ember : Faint, In * (bLit ? 0.95 : 0.6)), WithAlpha(bLit ? Ember : Faint, In * (bLit ? 0.95 : 0.6)), 32);
			if (bLit)
			{
				S.D.Circle(X, CY, R * 0.62 * Pop, WithAlpha(Ember, In * 0.9), 24);
				S.D.SetBlend(SE_BLEND_Additive);
				S.D.Glow(X, CY, R * 2.4, FLinearColor(0.45f * (float)In, 0.28f * (float)In, 0.08f * (float)In, 1), FLinearColor(0, 0, 0, 1), 20);
				S.D.SetBlend(SE_BLEND_Translucent);
			}
			S.Text.Draw(Names[K], X, CY + R * 2.3, S.H * 0.019, WithAlpha(bLit ? Ink : Faint, In), 0.5, 80);
			if (bNew) { S.Text.Draw(TEXT("new"), X, CY + R * 3.8, S.H * 0.017, WithAlpha(Ember, In), 0.5, 200); }
		}
	}

	void DrawResults(FScreenCtx& S, bool bEnding)
	{
		FHLGame& G = S.Game;
		const double In = SmoothStep(0.0, 1.0, G.ScreenTime);
		S.Darken(0.72 * In);
		S.Text.Draw(bEnding ? TEXT("Every light is home.") : TEXT("The light is home."), S.W * 0.5, S.H * 0.17, S.H * 0.062, WithAlpha(Ink, In), 0.5, 60);
		const FString Stats = FString::Printf(TEXT("%s   ·   %s   ·   %d %s"), UTF8_TO_TCHAR(G.CurrentLevel().Name.c_str()), *FormatClock(G.ResultTime),
			G.ResultDeaths, G.ResultDeaths == 1 ? TEXT("fall") : TEXT("falls"));
		S.Text.Draw(bEnding ? FString(TEXT("thank you for carrying it")) : Stats, S.W * 0.5, S.H * 0.245, S.H * 0.024, WithAlpha(Dim, In), 0.5, 120);
		if (G.bNewBest && !bEnding) { S.Text.Draw(TEXT("new best"), S.W * 0.5, S.H * 0.285, S.H * 0.019, WithAlpha(Ember, SmoothStep(0.6, 1.2, G.ScreenTime)), 0.5, 400); }

		DrawMedals(S, S.H * 0.365, SmoothStep(0.4, 1.0, G.ScreenTime));

		// The light just earned pours into the lantern; if it was enough, the lantern grows.
		{
			const double LIn = SmoothStep(1.0, 1.6, G.ScreenTime), Fill = SmoothStep(1.4, 3.0, G.ScreenTime);
			const double Now = FMath::Lerp((double)G.PointsAtStart, (double)G.LightPoints(), Fill);
			DrawLantern(S, S.H * 0.565, Now, LIn);
			if (FHLGame::RankFor(G.LightPoints()) > FHLGame::RankFor(G.PointsAtStart) && Fill > 0.9)
			{
				S.Text.Draw(TEXT("your lantern has grown: it reaches further into the dark"), S.W * 0.5, S.H * 0.605, S.H * 0.021, WithAlpha(Ember, SmoothStep(2.8, 3.4, G.ScreenTime)), 0.5, 80);
			}
		}
		const double Px = S.H * 0.034, BY = S.H * 0.7, Step = S.H * 0.09;
		const double BIn = SmoothStep(0.5, 1.3, G.ScreenTime);
		if (bEnding)
		{
			S.Button(TEXT("PLAY AGAIN"), S.W * 0.5, BY, Px * 1.1, EHLAction::PlayAgain, 0, true, BIn);
			S.Button(TEXT("LEVELS"), S.W * 0.5, BY + Step, Px, EHLAction::Levels, 0, true, BIn);
			S.Button(TEXT("TITLE"), S.W * 0.5, BY + Step * 2, Px, EHLAction::QuitToTitle, 0, true, BIn);
		}
		else
		{
			S.Button(TEXT("NEXT LEVEL"), S.W * 0.5, BY, Px * 1.1, EHLAction::NextLevel, 0, true, BIn);
			S.Button(TEXT("PLAY AGAIN"), S.W * 0.5, BY + Step, Px, EHLAction::Replay, 0, true, BIn);
			S.Button(TEXT("LEVELS"), S.W * 0.5, BY + Step * 2, Px, EHLAction::Levels, 0, true, BIn);
		}
	}

	void DrawTouchControls(FScreenCtx& S)
	{
		const FHLTouchLayout L = FHLTouchLayout::Compute(S.W, S.H, S.Ctx.Safe, S.Ctx.PadScale);
		S.D.SetTransform(1, 0, 0);
		S.D.SetBlend(SE_BLEND_Translucent);
		// Named for the first two levels; after that just marks on the glass, faint until touched.
		const bool bNamed = S.Game.LevelIndex < 2;
		const float Q = bNamed ? 1.f : (float)FMath::Lerp(1.0, 0.55, SmoothStep(4.0, 7.0, S.Game.LevelTime));
		auto Pad = [&](const FVector2D& C, double R, bool bDown)
		{
			S.D.Circle(C.X, C.Y, R, FLinearColor(1, 1, 1, bDown ? 0.16f : 0.045f * Q), 36);
			const FLinearColor Edge(1, 1, 1, bDown ? 0.5f : 0.2f * Q);
			S.D.Ring(C.X, C.Y, R - FMath::Max(1.2, S.U * 0.45), R, Edge, Edge, 40);
		};
		auto Mark = [&](bool bDown) { return FLinearColor(1, 1, 1, bDown ? 0.9f : 0.55f * Q); };
		Pad(L.Left, L.Radius, S.Ctx.bLeftDown);
		Pad(L.Right, L.Radius, S.Ctx.bRightDown);
		Pad(L.Jump, L.JumpRadius, S.Ctx.bJumpDown);
		Pad(L.Slide, L.Radius, S.Ctx.bSlideDown);
		const bool bAct = ShowAct(S.Game.Sim);
		if (bAct) { Pad(L.Act, L.Radius, S.Ctx.bActDown); }
		DrawChevron(S, L.Left.X, L.Left.Y, L.Radius * 0.42, 0, Mark(S.Ctx.bLeftDown));
		DrawChevron(S, L.Right.X, L.Right.Y, L.Radius * 0.42, 1, Mark(S.Ctx.bRightDown));
		const double Lift = bNamed ? 0.2 : 0.0;
		DrawChevron(S, L.Jump.X, L.Jump.Y - L.JumpRadius * Lift, L.JumpRadius * 0.42, 2, Mark(S.Ctx.bJumpDown));
		DrawChevron(S, L.Slide.X, L.Slide.Y - L.Radius * Lift, L.Radius * 0.42, 3, Mark(S.Ctx.bSlideDown));
		if (bNamed)
		{
			S.Text.Draw(TEXT("JUMP"), L.Jump.X, L.Jump.Y + L.JumpRadius * 0.42, L.JumpRadius * 0.24, FLinearColor(1, 1, 1, 0.6f), 0.5, 200);
			S.Text.Draw(TEXT("SLIDE"), L.Slide.X, L.Slide.Y + L.Radius * 0.42, L.Radius * 0.26, FLinearColor(1, 1, 1, 0.6f), 0.5, 160);
		}
		if (bAct)
		{
			// The word stays: it changes with what is in reach, and it lights up when that is something.
			const FString Label = ActLabel(S.Game.Sim);
			const bool bThing = S.Game.Sim.ActKind() != HL::EActKind::Whistle;
			S.Text.Draw(Label, L.Act.X, L.Act.Y, L.Radius * (Label.Len() > 5 ? 0.27 : 0.34), bThing ? WithAlpha(Ember, 0.95) : FLinearColor(1, 1, 1, 0.55f * Q), 0.5, Label.Len() > 5 ? 80 : 200);
		}
	}

	void DrawPlayingHud(FScreenCtx& S)
	{
		FHLGame& G = S.Game;
		const HL::FLevelDef& L = G.CurrentLevel();

		// Level card
		const double T = G.LevelTime;
		const double CardA = SmoothStep(0.3, 1.1, T) * (1.0 - SmoothStep(3.4, 4.6, T));
		if (CardA > 0.001)
		{
			const double Y = S.H * 0.2;
			S.D.SetTransform(1, 0, 0);
			S.D.SetBlend(SE_BLEND_Translucent);
			S.D.RectV(0, 0, S.W, S.H * 0.28, FLinearColor(0, 0, 0, (float)(0.62 * CardA)), FLinearColor(0, 0, 0, (float)(0.5 * CardA)));
			S.D.RectV(0, S.H * 0.28, S.W, S.H * 0.62, FLinearColor(0, 0, 0, (float)(0.5 * CardA)), FLinearColor(0, 0, 0, 0));
			FHLUI::DrawSerifWord(S.D, Roman(G.LevelIndex + 1), S.W * 0.5, Y, S.H * 0.05, S.H * 0.006, WithAlpha(Ink, CardA));
			S.Text.Draw(UTF8_TO_TCHAR(L.Name.c_str()), S.W * 0.5, Y + S.H * 0.06, S.H * 0.036, WithAlpha(Ink, CardA), 0.5, 300);
			S.Text.Draw(UTF8_TO_TCHAR(L.Subtitle.c_str()), S.W * 0.5, Y + S.H * 0.11, S.H * 0.024, WithAlpha(Ink, CardA * 0.8), 0.5, 150);
			DrawDanger(S, S.W * 0.5, Y + S.H * 0.17, S.H * 0.026, L.Danger, CardA);
			const int32 Before = G.LevelIndex > 0 ? GetLevels()[G.LevelIndex - 1].Danger : L.Danger;
			if (L.Danger != Before)
			{
				S.Text.Draw(L.Danger > Before ? TEXT("the dark deepens") : TEXT("a little rest"), S.W * 0.5, Y + S.H * 0.22, S.H * 0.021, WithAlpha(Ember, CardA * 0.9), 0.5, 300);
			}
		}

		// First-level controls hint
		if (G.LevelIndex == 0 && G.Sim.CheckpointIndex <= 0)
		{
			const double HintA = SmoothStep(4.0, 5.0, T) * (1.0 - SmoothStep(11.0, 12.5, T));
			if (HintA > 0.001)
			{
				S.Text.Draw(ControlsHint(S.Ctx), S.W * 0.5, S.H * 0.12, S.H * 0.024, WithAlpha(Ink, HintA * 0.85), 0.5, 120);
			}
		}

		// Top left: the clock (to the millisecond, for anyone racing) and this level's three embers.
		{
			const double LX = S.SafeL() + S.H * 0.05, LY = S.SafeT() + S.H * 0.075;
			if (G.Save->bTimer)
			{
				S.Text.Draw(FormatClock(G.Sim.PlayTime), LX, LY, S.H * 0.03, WithAlpha(Ink, 0.75), 0.0, 60);
			}
			S.D.SetTransform(1, 0, 0);
			S.D.SetBlend(SE_BLEND_Translucent);
			// They show themselves as the level opens and when one is found, then leave the picture alone.
			const double Since = G.RealTime - G.EmberStamp;
			const double Pips = FMath::Max(1.0 - SmoothStep(5.0, 6.5, T), Since >= 0 ? 1.0 - SmoothStep(3.0, 4.0, Since) : 0.0);
			for (int32 K = 0; K < (int32)G.Sim.EmberTaken.size() && Pips > 0.01; ++K)
			{
				const double EX = LX + S.H * 0.008 + K * S.H * 0.03, EY = LY + S.H * 0.045, ER = S.H * 0.009;
				const bool bGot = G.Sim.EmberTaken[K];
				S.D.Quad(FVector2D(EX, EY - ER), FVector2D(EX + ER * 0.75, EY), FVector2D(EX, EY + ER), FVector2D(EX - ER * 0.75, EY),
					bGot ? WithAlpha(Ember, 0.95 * Pips) : FLinearColor(1, 1, 1, (float)(0.2 * Pips)));
			}
		}

		// The script, top right: what this stretch of the level is asking for.
		if (G.NoteAlpha > 0.01 && !G.NoteText.IsEmpty())
		{
			TArray<FString> Lines;
			G.NoteText.ParseIntoArray(Lines, TEXT("\n"));
			const double Px = S.H * 0.026, LH = Px * 1.5;
			const double XR = S.W - S.SafeR() - S.H * 0.045, Y0 = S.SafeT() + S.H * 0.17;
			double MaxW = 0;
			for (const FString& Line : Lines) { MaxW = FMath::Max(MaxW, S.Text.Size(Line, Px, 40).X); }
			const double Rule = FMath::Max(2.0, S.U * 0.8);
			S.D.SetTransform(1, 0, 0);
			S.D.SetBlend(SE_BLEND_Translucent);
			S.D.Rect(XR - MaxW - Px * 0.9, Y0 - LH * 0.8, XR + Px * 0.7, Y0 + LH * (Lines.Num() - 0.2), FLinearColor(0, 0, 0, (float)(0.42 * G.NoteAlpha)));
			S.D.Rect(XR + Px * 0.7 - Rule, Y0 - LH * 0.8, XR + Px * 0.7, Y0 + LH * (Lines.Num() - 0.2), WithAlpha(Ember, 0.8 * G.NoteAlpha));
			for (int32 I = 0; I < Lines.Num(); ++I)
			{
				S.Text.Draw(Lines[I], XR, Y0 + I * LH, Px, WithAlpha(Ink, G.NoteAlpha * 0.95), 1.0, 40);
			}
		}

		// Keyboard: say what E would do now.
		// The lantern has just grown.
		{
			const double Since = G.RealTime - G.RankStamp;
			const double A = Since >= 0 && Since < 4.5 ? SmoothStep(0.0, 0.5, Since) * (1.0 - SmoothStep(3.4, 4.4, Since)) : 0.0;
			if (A > 0.01)
			{
				S.Text.Draw(TEXT("your lantern grows"), S.W * 0.5, S.H * 0.17, S.H * 0.024, WithAlpha(Ink, A * 0.9), 0.5, 240);
				S.Text.Draw(FHLGame::RankName(G.LanternRank), S.W * 0.5, S.H * 0.225, S.H * 0.044, WithAlpha(Ember, A), 0.5, 160);
			}
		}

		if (!S.Ctx.bShowTouch && ShowAct(G.Sim) && (G.LevelIndex < 3 || G.Sim.ActKind() != HL::EActKind::Whistle))
		{
			S.Text.Draw(FString::Printf(TEXT("E  ·  %s"), ActLabel(G.Sim)), S.W - S.SafeR() - S.H * 0.05, S.H - S.SafeB() - S.H * 0.06, S.H * 0.024,
				WithAlpha(Ink, G.Sim.ActKind() == HL::EActKind::Whistle ? 0.45 : 0.85), 1.0, 160);
		}

		// Pause button (top right)
		{
			const double R = S.H * 0.035;
			const FVector2D C(S.W - S.SafeR() - R * 2.0, S.SafeT() + R * 2.0);
			FHLButton B;
			B.Box = FBox2D(C - FVector2D(R * 1.6, R * 1.6), C + FVector2D(R * 1.6, R * 1.6));
			B.Action = EHLAction::Pause;
			G.Buttons.Add(B);
			const float PA = (float)FMath::Lerp(0.42, 0.2, SmoothStep(4.0, 6.0, T));   // two quiet bars, no ring
			S.D.SetTransform(1, 0, 0);
			S.D.SetBlend(SE_BLEND_Translucent);
			S.D.Rect(C.X - R * 0.32, C.Y - R * 0.4, C.X - R * 0.12, C.Y + R * 0.4, FLinearColor(1, 1, 1, PA));
			S.D.Rect(C.X + R * 0.12, C.Y - R * 0.4, C.X + R * 0.32, C.Y + R * 0.4, FLinearColor(1, 1, 1, PA));
		}

		if (S.Ctx.bShowTouch) { DrawTouchControls(S); }
	}
}

// -------------------------------------------------------------------------------------------------

FHLTouchLayout FHLTouchLayout::Compute(double W, double H, const FVector4& Safe, double PadScale)
{
	FHLTouchLayout L;
	L.Radius = H * 0.095 * PadScale;
	L.JumpRadius = H * 0.12 * PadScale;
	const double Y = H - Safe.W - H * 0.16;
	L.Left = FVector2D(Safe.X + H * 0.16, Y);
	L.Right = FVector2D(Safe.X + H * 0.16 + L.Radius * 2.5, Y);
	L.Jump = FVector2D(W - Safe.Z - H * 0.18, Y - H * 0.02);
	L.Slide = FVector2D(L.Jump.X - L.JumpRadius - L.Radius * 1.35, Y + H * 0.035);
	L.Act = FVector2D(L.Jump.X - L.JumpRadius * 0.55 - L.Radius * 0.9, L.Jump.Y - L.JumpRadius - L.Radius * 1.3);
	return L;
}

bool FHLTouchLayout::HitLeft(const FVector2D& P) const
{
	// Generous zones: everything left of the midpoint between the arrows is "left".
	const double Mid = (Left.X + Right.X) * 0.5;
	return P.X < Mid && P.Y > Left.Y - Radius * 2.0 && P.X < Right.X + Radius;
}

bool FHLTouchLayout::HitRight(const FVector2D& P) const
{
	const double Mid = (Left.X + Right.X) * 0.5;
	return P.X >= Mid && P.X < Right.X + Radius * 1.8 && P.Y > Right.Y - Radius * 2.0;
}

int32 FHLTouchLayout::NearestAction(const FVector2D& P) const
{
	// Generous zones; whichever pad is nearest (relative to its size) wins, so they never overlap.
	const double DJ = FVector2D::Distance(P, Jump) / JumpRadius, DS = FVector2D::Distance(P, Slide) / Radius, DA = FVector2D::Distance(P, Act) / Radius;
	if (DJ <= DS && DJ <= DA) { return DJ < 1.7 ? 0 : -1; }
	if (DS <= DA) { return DS < 1.6 ? 1 : -1; }
	return DA < 1.6 ? 2 : -1;
}

bool FHLTouchLayout::HitJump(const FVector2D& P) const { return NearestAction(P) == 0; }
bool FHLTouchLayout::HitSlide(const FVector2D& P) const { return NearestAction(P) == 1; }
bool FHLTouchLayout::HitAct(const FVector2D& P) const { return NearestAction(P) == 2; }

double FHLUI::SerifWordWidth(const FString& Word, double Height, double Tracking)
{
	double W = 0;
	for (int32 I = 0; I < Word.Len(); ++I)
	{
		W += GlyphAdvance(Word[I]) * Height;
		if (I + 1 < Word.Len()) { W += Tracking; }
	}
	return W;
}

void FHLUI::DrawSerifWord(FHLDraw& D, const FString& Word, double CenterX, double BaselineY, double Height, double Tracking, const FLinearColor& Color)
{
	if (Color.A <= 0.001f) { return; }
	D.SetTransform(1, 0, 0);
	D.SetBlend(SE_BLEND_Translucent);
	double X = CenterX - SerifWordWidth(Word, Height, Tracking) * 0.5;
	for (int32 I = 0; I < Word.Len(); ++I)
	{
		DrawGlyph(D, Word[I], X, BaselineY, Height, Color);
		X += GlyphAdvance(Word[I]) * Height + Tracking;
	}
}

void FHLUI::DrawTrailer(FHLDraw& D, UCanvas* Canvas, FHLGame& Game, const FHLUiContext& Ctx)
{
	FScreenCtx S{ D, Canvas, Game, Ctx, FText2{ D, Canvas, Ctx.Font }, D.ScreenW, D.ScreenH, D.ScreenH / HL::kViewHeight };
	D.SetTransform(1, 0, 0);
	D.SetBlend(SE_BLEND_Translucent);
	// each clip comes up out of black and goes back to it
	const double T = Game.TrailerClipTime, Len = Game.TrailerClipLen;
	const double Cut = 1.0 - FMath::Min(SmoothStep(0.0, 0.3, T), 1.0 - SmoothStep(Len - 0.25, Len, T));
	if (Cut > 0.001 && Game.TrailerCard <= 0) { D.Rect(0, 0, S.W, S.H, FLinearColor(0, 0, 0, (float)Cut)); }

	if (Game.TrailerCard > 0)
	{
		const double A = Game.TrailerCard;
		S.Darken(0.72 * A);
		const double TitleH = S.H * 0.095;
		FHLUI::DrawSerifWord(D, TEXT("EMBERHOME"), S.W * 0.5, S.H * 0.44, TitleH, TitleH * 0.42, WithAlpha(Ink, A));
		S.Text.Draw(TEXT("bring the light home"), S.W * 0.5, S.H * 0.44 + TitleH * 0.7, S.H * 0.04, WithAlpha(Ink, A * 0.9), 0.5, 420);
		if (Game.bTrailerSoon)
		{
			const double B = SmoothStep(0.9, 1.6, T);
			S.Text.Draw(TEXT("COMING SOON"), S.W * 0.5, S.H * 0.72, S.H * 0.07, WithAlpha(Ember, B), 0.5, 700);
			S.Text.Draw(TEXT("to Google Play"), S.W * 0.5, S.H * 0.81, S.H * 0.034, WithAlpha(Dim, B), 0.5, 300);
		}
	}
	else if (!Game.TrailerCaption.IsEmpty())
	{
		const double A = SmoothStep(0.25, 0.7, T) * (1.0 - SmoothStep(Len - 0.45, Len - 0.15, T));
		D.RectV(0, S.H * 0.74, S.W, S.H, FLinearColor(0, 0, 0, 0), FLinearColor(0, 0, 0, (float)(0.6 * A)));
		S.Text.Draw(Game.TrailerCaption, S.W * 0.5, S.H * 0.885, S.H * 0.062, WithAlpha(Ink, A), 0.5, 160);
	}
	D.Flush();
}

void FHLUI::Draw(FHLDraw& D, UCanvas* Canvas, FHLGame& Game, const FHLUiContext& Ctx)
{
	Game.Buttons.Reset();
	FScreenCtx S{ D, Canvas, Game, Ctx, FText2{ D, Canvas, Ctx.Font }, D.ScreenW, D.ScreenH, D.ScreenH / HL::kViewHeight };
	D.SetTransform(1, 0, 0);
	D.SetBlend(SE_BLEND_Translucent);

	switch (Game.Screen)
	{
	case EHLScreen::Title: DrawTitle(S); break;
	case EHLScreen::LevelSelect: DrawLevelSelect(S); break;
	case EHLScreen::Settings: DrawSettings(S); break;
	case EHLScreen::Credits: DrawCredits(S); break;
	case EHLScreen::Playing: DrawPlayingHud(S); break;
	case EHLScreen::Paused: DrawPaused(S); break;
	case EHLScreen::LevelComplete: DrawResults(S, false); break;
	case EHLScreen::Ending: DrawResults(S, true); break;
	case EHLScreen::Calibrate: DrawCalibrate(S); break;
	}
	Game.Focus = FMath::Clamp(Game.Focus, 0, FMath::Max(0, Game.Buttons.Num() - 1));

	// Touch feedback: a faint ring under the finger on menus and the pause button.
	if (Ctx.bMenuTouchDown)
	{
		D.SetTransform(1, 0, 0);
		D.SetBlend(SE_BLEND_Translucent);
		const double R = D.ScreenH * 0.035;
		D.Ring(Ctx.MenuTouch.X, Ctx.MenuTouch.Y, R * 0.8, R, FLinearColor(1, 1, 1, 0.45f), FLinearColor(1, 1, 1, 0.45f), 32);
		D.Circle(Ctx.MenuTouch.X, Ctx.MenuTouch.Y, R * 0.8, FLinearColor(1, 1, 1, 0.08f), 24);
	}
	D.Flush();
}
