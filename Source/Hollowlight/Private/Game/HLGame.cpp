// EMBERHOME: game flow. (CLAUDE.md: Game flow)
#include "Game/HLGame.h"

#include "Game/HLSaveGame.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/PlatformProcess.h"
#include "Kismet/GameplayStatics.h"

using namespace HL;

namespace
{
	constexpr double kCameraLead = 0.36;      // keep the child ~36% from the left edge
	constexpr double kCompleteDelay = 2.8;    // lamp glow before the results card
	constexpr double kAttractNextDelay = 3.5;
}

int32 FHLGame::NumLevels() const
{
	return (int32)GetLevels().size();
}

void FHLGame::Init(UHLSaveGame* InSave, IHLAudioSink* InAudio, bool bTouchDevice)
{
	Save = InSave;
	Audio = InAudio;
	if (Save->Version < 2)
	{
		// Saves from the ten-level game: The Mountain was added as level 9, so later records move up one.
		if (Save->BestTimes.Num() == 10) { Save->BestTimes.Insert(0.f, 8); }
		if (Save->BestDeaths.Num() == 10) { Save->BestDeaths.Insert(0, 8); }
		Save->Version = 2;
	}
	if (Save->BestTimes.Num() < NumLevels()) { Save->BestTimes.SetNumZeroed(NumLevels()); }
	if (Save->ReachedCheckpoints.Num() < NumLevels()) { Save->ReachedCheckpoints.SetNumZeroed(NumLevels()); }
	if (Save->EmberMask.Num() < NumLevels()) { Save->EmberMask.SetNumZeroed(NumLevels()); }
	if (Save->Medals.Num() < NumLevels()) { Save->Medals.SetNumZeroed(NumLevels()); }
	Save->PadScale = FMath::Clamp(Save->PadScale, 0.8f, 1.25f);
	if (Save->BestDeaths.Num() < NumLevels()) { Save->BestDeaths.SetNumZeroed(NumLevels()); }
	Save->UnlockedLevels = FMath::Clamp(Save->UnlockedLevels, 1, NumLevels());
	Save->LastLevel = FMath::Clamp(Save->LastLevel, 0, Save->UnlockedLevels - 1);
	LanternRank = RankFor(LightPoints());
	RankShown = LanternRank;
	StartAttract(Save->LastLevel);
	GoTo(EHLScreen::Title);
	if (bTouchDevice && !Save->bTouchCalibrated)
	{
		// First run on a phone: two taps on "the light" measure how this screen reports touches.
		CalibrateReturn = EHLScreen::Title;
		CalibrateStep = 0;
		GoTo(EHLScreen::Calibrate);
		return;
	}

	// Opening the app on a run in progress puts you back in it: the level you were on, from its last cairn,
	// with the clock and falls as they stood. It waits on a "welcome back" screen so the first thing you
	// press is RESUME, not a hazard. (Not for the scripted film and capture runs.)
	const TCHAR* Cmd = FCommandLine::Get();
	int32 ScratchLevel = 0;
	const bool bScripted = FParse::Param(Cmd, TEXT("HLCapture")) || FParse::Param(Cmd, TEXT("HLTrailer")) || FParse::Value(Cmd, TEXT("HLLevel="), ScratchLevel);
	const bool bRunInProgress = Save->LastCheckpoint >= 0 || Save->LastLevel > 0;
	UE_LOG(LogTemp, Display, TEXT("EMBERHOME: loaded progress: level %d, cairn %d, unlocked %d"), Save->LastLevel + 1, Save->LastCheckpoint + 1, Save->UnlockedLevels);
	if (!bScripted && bRunInProgress)
	{
		StartLevel(Save->LastLevel, Save->LastCheckpoint);
		GoTo(EHLScreen::Paused);
		bWelcome = true;
	}
}

int32 FHLGame::RankAt(int32 Rank)
{
	static const int32 Need[kRanks] = { 0, 4, 12, 26, 46, 72, 104 };
	return Need[FMath::Clamp(Rank, 0, kRanks - 1)];
}

int32 FHLGame::RankFor(int32 Points)
{
	int32 R = 0;
	while (R + 1 < kRanks && Points >= RankAt(R + 1)) { ++R; }
	return R;
}

const TCHAR* FHLGame::RankName(int32 Rank)
{
	static const TCHAR* Names[kRanks] = { TEXT("A Spark"), TEXT("A Small Flame"), TEXT("A Steady Flame"), TEXT("A Bright Flame"), TEXT("A Hearth"), TEXT("A Beacon"), TEXT("Daybreak") };
	return Names[FMath::Clamp(Rank, 0, kRanks - 1)];
}

int32 FHLGame::MedalsEarned() const
{
	int32 N = 0;
	for (int32 I = 0; I < Save->Medals.Num() && I < NumLevels(); ++I)
	{
		for (int32 B = 0; B < 3; ++B) { N += (Save->Medals[I] >> B) & 1; }
	}
	return N;
}

int32 FHLGame::NumCleared() const
{
	int32 N = 0;
	for (int32 I = 0; I < NumLevels() && I < Save->BestTimes.Num(); ++I) { N += Save->BestTimes[I] > 0 ? 1 : 0; }
	return N;
}

int32 FHLGame::ReachedCheckpoints(int32 Level) const
{
	const int32 Total = (int32)GetLevels()[Level].Checkpoints.size();
	if (Save->BestTimes.IsValidIndex(Level) && Save->BestTimes[Level] > 0) { return Total; }
	return Save->ReachedCheckpoints.IsValidIndex(Level) ? FMath::Clamp(Save->ReachedCheckpoints[Level], 0, Total) : 0;
}

int32 FHLGame::EmbersFound(int32 Level) const
{
	int32 N = 0;
	for (int32 I = 0; I < Save->EmberMask.Num() && I < NumLevels(); ++I)
	{
		if (Level >= 0 && I != Level) { continue; }
		const int32 Count = (int32)GetLevels()[I].Embers.size();
		for (int32 K = 0; K < Count; ++K) { N += (Save->EmberMask[I] >> K) & 1; }
	}
	return N;
}

int32 FHLGame::EmbersTotal() const
{
	int32 N = 0;
	for (const FLevelDef& L : GetLevels()) { N += (int32)L.Embers.size(); }
	return N;
}

double FHLGame::TotalBestTime() const
{
	double Sum = 0;
	for (int32 I = 0; I < NumLevels(); ++I)
	{
		if (!Save->BestTimes.IsValidIndex(I) || Save->BestTimes[I] <= 0) { return 0; }
		Sum += Save->BestTimes[I];
	}
	return Sum;
}

double FHLGame::BodyStretch() const
{
	const FPlayer& P = Sim.P;
	if (Sim.Phase == EPhase::Dying || P.Hang != 0 || P.Ladder >= 0) { return 0; }
	double V = 0;
	const double TL = RealTime - LandStamp, TJ = RealTime - JumpStamp;
	if (TL >= 0 && TL < 0.5) { V -= LandStrength * 0.26 * FMath::Exp(-TL / 0.075); }   // squash on landing
	if (TJ >= 0 && TJ < 0.5) { V += 0.2 * FMath::Exp(-TJ / 0.1); }                     // stretch on take-off
	if (!P.Grounded) { V += FMath::Clamp(FMath::Abs(P.VY) / 900.0, 0.0, 1.0) * 0.07; } // and a little while flying
	return FMath::Clamp(V, -0.3, 0.25);
}

void FHLGame::Burst(double X, double Y, int32 Count, double Speed, double Up, double Size, double Life, float Grey, float Alpha, double Gravity, bool bGrow, bool bWarm)
{
	for (int32 I = 0; I < Count && Particles.Num() < 360; ++I)
	{
		FHLParticle P;
		const double A = FMath::FRandRange(0.0, 2.0 * PI);
		const double V = Speed * FMath::FRandRange(0.35, 1.0);
		P.X = X + FMath::FRandRange(-3.0, 3.0);
		P.Y = Y + FMath::FRandRange(-1.5, 1.0);
		P.VX = FMath::Cos(A) * V;
		P.VY = FMath::Sin(A) * V * 0.45 - Up * FMath::FRandRange(0.4, 1.0);
		P.Life = P.MaxLife = Life * FMath::FRandRange(0.6, 1.0);
		P.Size = Size * FMath::FRandRange(0.6, 1.2);
		P.Gravity = Gravity;
		P.Grey = Grey;
		P.Alpha = Alpha;
		P.bGrow = bGrow;
		P.bWarm = bWarm;
		Particles.Add(P);
	}
}

// Game feel: dust, grit, ash, a jolt of the camera, a squash of the body. None of it touches the simulation.
void FHLGame::OnEventJuice(const HL::FEvent& E)
{
	switch (E.Type)
	{
	case EEvent::Footstep:
		if (E.Strength > 0.7) { Burst(E.X, E.Y, 1, 14, 8, 2.2, 0.45, 0.42f, 0.22f, -6, true); }
		break;
	case EEvent::Jump:
		JumpStamp = RealTime;
		Burst(E.X, E.Y, 4, 26, 6, 2.4, 0.4, 0.42f, 0.26f, -6, true);
		break;
	case EEvent::Land:
		LandStamp = RealTime;
		LandStrength = FMath::Max(0.4, E.Strength);
		Burst(E.X, E.Y, 4 + (int32)(E.Strength * 8.0), 30 + 50 * E.Strength, 8, 2.6, 0.55, 0.42f, 0.28f, -8, true);
		break;
	case EEvent::HardLand:
	case EEvent::Roll:
		Shake = FMath::Max(Shake, 2.2);
		Burst(E.X, E.Y, 14, 90, 14, 3.2, 0.7, 0.42f, 0.32f, -8, true);
		break;
	case EEvent::Vault:
		JumpStamp = RealTime;
		break;
	case EEvent::Slide:
		Burst(E.X, E.Y, 6, 40, 6, 2.6, 0.5, 0.42f, 0.26f, -6, true);
		break;
	case EEvent::CrateLand:
		Shake = FMath::Max(Shake, 0.8 + 1.2 * E.Strength);
		Burst(E.X, E.Y, 10, 70, 10, 3.0, 0.6, 0.42f, 0.3f, -8, true);
		break;
	case EEvent::TrapSnap:
	case EEvent::TrapSnapCrate:
		Shake = FMath::Max(Shake, E.Type == EEvent::TrapSnap ? 3.0 : 1.8);
		Burst(E.X, E.Y - 6, 8, 110, 60, 1.6, 0.5, 0.0f, 0.9f, 420, false);   // flecks of rust and earth
		break;
	case EEvent::GateShut:
		Shake = FMath::Max(Shake, 1.2);
		Burst(E.X, E.Y, 8, 60, 6, 2.8, 0.6, 0.42f, 0.28f, -8, true);
		break;
	case EEvent::Death:
		Shake = FMath::Max(Shake, 3.0);
		Burst(E.X, E.Y - 22, 26, 150, 70, 2.6, 0.9, 0.0f, 0.95f, 380, false);   // the dark comes apart
		Burst(E.X, E.Y - 14, 8, 60, 50, 1.4, 0.7, 1.0f, 0.9f, 60, false, true);  // the last sparks of the lantern
		break;
	case EEvent::EmberCollect:
		Burst(E.X, E.Y, 16, 90, 20, 1.6, 0.9, 1.0f, 0.9f, -30, false, true);
		break;
	case EEvent::Crush:
		if (FMath::Abs(E.X - Sim.P.X) < 320.0)
		{
			Shake = FMath::Max(Shake, 1.6 * (1.0 - FMath::Abs(E.X - Sim.P.X) / 320.0));
			Burst(E.X, E.Y, 8, 80, 8, 2.8, 0.5, 0.42f, 0.3f, -8, true);
		}
		break;
	case EEvent::FloodStart:
		Shake = FMath::Max(Shake, 1.8);
		break;
	case EEvent::FireOn:
		Burst(E.X, E.Y - 6, 5, 50, 60, 1.3, 0.6, 1.0f, 0.8f, -40, false, true);
		break;
	case EEvent::DogPoof:
		Burst(E.X, E.Y, 10, 50, 10, 3.0, 0.5, 0.5f, 0.3f, -10, true);
		break;
	default:
		break;
	}
}

// Fires Cue C (at world X, audible within Range) no more often than Every seconds.
void FHLGame::Cue(EHLCue C, double X, double Range, double Every)
{
	double& T = CueTimer[(int32)C];
	if (T > 0 || !Audio) { return; }
	const double Near = 1.0 - FMath::Abs(X - Sim.P.X) / Range;
	if (Near <= 0.02) { return; }
	T = Every * FMath::FRandRange(0.8, 1.2);
	const float Pan = (float)FMath::Clamp(((X - CamX) / FMath::Max(1.0, ViewW)) * 2.0 - 1.0, -1.0, 1.0);
	Audio->OnCue(C, (float)Near, Pan);
}

// The sounds of what is going on around the child: machines, fire, the bridge, the wolf, the dog, the
// ghost, the water. Nearest source wins for each kind.
void FHLGame::TickAmbient(double Dt)
{
	for (double& T : CueTimer) { T -= Dt; }
	if (Sim.Phase != EPhase::Playing) { return; }
	const FLevelDef& L = *Sim.Level;
	const FPlayer& P = Sim.P;
	auto NearestX = [&](double X0, double X1) { return FMath::Clamp(P.X, X0, X1); };

	for (int32 I = 0; I < (int32)L.Hazards.size(); ++I)
	{
		const FHazardDef& H = L.Hazards[I];
		const FRect B = Sim.HazardBox(I);
		if (H.Kind == EHazard::Saw) { Cue(EHLCue::SawWhirr, (B.X0 + B.X1) * 0.5, 460, 0.16); }
		else if (H.Kind == EHazard::Fire && Sim.HazardActive(I))
		{
			Cue(EHLCue::FireCrackle, NearestX(B.X0, B.X1), 420, 0.07);
			Cue(EHLCue::FireRoar, NearestX(B.X0, B.X1), 420, 0.45);
		}
		else if (H.Kind == EHazard::Crusher && Sim.HazardPhase(I) > 0.72) { Cue(EHLCue::Ratchet, (B.X0 + B.X1) * 0.5, 380, 0.11); }   // winding back up
	}

	// On a hanging bridge: the ropes work as it takes the weight.
	if (P.Grounded && ((P.SupportKind == ESupport::Platform && P.SupportIndex >= 0 && L.Platforms[P.SupportIndex].Style == 1) ||
	                   (P.SupportKind == ESupport::Crumble && P.SupportIndex >= 0 && L.Crumbles[P.SupportIndex].bPlank)))
	{
		Cue(EHLCue::BridgeCreak, P.X, 100, FMath::Abs(P.VX) > 40.0 ? 0.55 : 1.6);
	}

	for (const FChaser& C : Sim.Chasers)
	{
		if (C.State == 1)
		{
			Cue(EHLCue::WolfPaws, C.X, 620, 0.2);
			Cue(EHLCue::WolfGrowl, C.X, 620, 0.85);
		}
	}

	if (Sim.Dog.Active && Sim.Dog.Grounded)
	{
		const double Spd = FMath::Abs(Sim.Dog.VX);
		if (Spd > 30.0) { Cue(EHLCue::DogPaws, Sim.Dog.X, 320, Spd > 170.0 ? 0.14 : 0.22); }
		if (Spd > 150.0 || (Spd < 5.0 && Sim.Dog.SitTime > 1.5 && Sim.Dog.SitTime < 5.0)) { Cue(EHLCue::DogPant, Sim.Dog.X, 260, 0.34); }   // out of breath after a run
	}

	if (Sim.Ghost.State == 1) { Cue(EHLCue::GhostMoan, Sim.Ghost.X, 520, 1.5); }

	for (int32 I = 0; I < (int32)L.Floods.size(); ++I)
	{
		if (Sim.FloodOn[I] && Sim.FloodY[I] > L.Floods[I].EndY + 0.5)
		{
			// louder as it gets closer to the child's feet
			const double Gap = FMath::Clamp((Sim.FloodY[I] - P.Y) / 260.0, 0.0, 0.9);
			Cue(EHLCue::FloodRush, P.X + Gap * 500.0, 520, 0.9);
		}
	}

	if (P.Scree != 0 && P.Grounded) { Cue(EHLCue::Scree, P.X, 100, 0.13); }
}

FString FHLGame::WantedNote() const
{
	if (Screen != EHLScreen::Playing || bAttract || Sim.Phase != EPhase::Playing) { return FString(); }
	if (Sim.Ghost.State == 1) { return TEXT("Something has come for the light.\nWHISTLE: the dog will see it off."); }
	for (const FChaser& C : Sim.Chasers) { if (C.State == 1) { return TEXT("RUN."); } }
	// The first five levels explain themselves at once. After that the player gets to work it out, and the
	// script only speaks when they have fallen here or have been standing about for a while.
	if (!Save->bHintsAlways && LevelIndex >= 5 && Sim.FallsHere < 2 && NoteWait < 10.0) { return FString(); }
	for (const FNoteDef& N : Sim.Level->Notes)
	{
		if (Sim.P.X >= N.X0 && Sim.P.X <= N.X1 && (N.UntilGate < 0 || !Sim.Gates[N.UntilGate].Open)) { return FString(UTF8_TO_TCHAR(N.Text.c_str())); }
	}
	return FString();
}

void FHLGame::SaveProgress()
{
	if (Save && !bNoSave && !UGameplayStatics::SaveGameToSlot(Save, UHLSaveGame::SlotName, 0))
	{
		UE_LOG(LogTemp, Error, TEXT("EMBERHOME: progress could NOT be saved"));
	}
}

void FHLGame::StartLevel(int32 Index, int32 Checkpoint)
{
	LevelIndex = FMath::Clamp(Index, 0, NumLevels() - 1);
	// Coming back to the run that was left (after closing the app, or from the title): same level, same
	// checkpoint, and the clock and falls as they stood when that cairn was lit.
	const bool bResume = Checkpoint >= 0 && LevelIndex == Save->LastLevel && Checkpoint == Save->LastCheckpoint;
	Sim.Load(GetLevels()[LevelIndex], Checkpoint);
	if (bResume)
	{
		Sim.PlayTime = Save->LastTime;
		Sim.Deaths = Save->LastDeaths;
	}
	Sim.P.JumpHeld = true;  // the key that confirmed the menu must be released before it jumps
	// Embers found on an earlier visit stay found.
	for (int32 K = 0; K < (int32)Sim.EmberTaken.size() && Save->EmberMask.IsValidIndex(LevelIndex); ++K)
	{
		if ((Save->EmberMask[LevelIndex] >> K) & 1) { Sim.EmberTaken[K] = true; }
	}
	Particles.Reset();
	Pilot.Reset();
	bAttract = false;
	Accumulator = 0;
	PrevX = RenderX = Sim.P.X;
	PrevY = RenderY = Sim.P.Y;
	LevelTime = 0;
	Lightning = 0;
	Shake = 0;
	UpdateCamera(0, true);
	Save->LastLevel = LevelIndex;
	Save->LastCheckpoint = Sim.CheckpointIndex;
	Save->LastTime = (float)Sim.PlayTime;
	Save->LastDeaths = Sim.Deaths;
	NoteText.Reset();
	NoteAlpha = 0;
	NoteIndex = -1;
	NoteWait = 0;
	PointsAtStart = LightPoints();
	bWelcome = false;
	SaveProgress();
	GoTo(EHLScreen::Playing);
}

void FHLGame::SkipAhead(double Seconds)
{
	for (int32 I = 0; I < (int32)(Seconds / HL::kStep); ++I)
	{
		const FInput In = Pilot.Decide(Sim);
		Sim.Events.clear();
		Sim.Step(In);
	}
	Sim.Events.clear();
	for (HL::FChaser& C : Sim.Chasers) { if (C.State == 1) { C.X = FMath::Max(C.X, Sim.P.X - 140.0); } }
	PrevX = RenderX = Sim.P.X;
	PrevY = RenderY = Sim.P.Y;
	UpdateCamera(0, true);
}

void FHLGame::StartAttract(int32 Index, int32 Checkpoint)
{
	LevelIndex = FMath::Clamp(Index, 0, NumLevels() - 1);
	Sim.Load(GetLevels()[LevelIndex], Checkpoint);
	Particles.Reset();
	Pilot.Reset();
	bAttract = true;
	Accumulator = 0;
	PrevX = RenderX = Sim.P.X;
	PrevY = RenderY = Sim.P.Y;
	LevelTime = 0;
	UpdateCamera(0, true);
}

void FHLGame::GoTo(EHLScreen NewScreen)
{
	Screen = NewScreen;
	ScreenTime = 0;
	Focus = 0;
	Buttons.Reset();
}

void FHLGame::StoreRun()
{
	// Leaving a run part-way: keep the clock as it stands, so coming back does not lose time played since the
	// last cairn (the place itself is always the last cairn).
	if (bAttract || bAutopilotInPlay || (Screen != EHLScreen::Playing && Screen != EHLScreen::Paused) || Sim.Phase == EPhase::Won) { return; }
	Save->LastLevel = LevelIndex;
	Save->LastCheckpoint = Sim.CheckpointIndex;
	Save->LastTime = (float)Sim.PlayTime;
	Save->LastDeaths = Sim.Deaths;
}

void FHLGame::OnAppBackground()
{
	StoreRun();
	if (Screen == EHLScreen::Playing) { GoTo(EHLScreen::Paused); }
	SaveProgress();
}

void FHLGame::OpenLevels(int32 Target)
{
	StripTarget = FMath::Clamp(Target, 0, NumLevels() - 1);
	StripPos = StripTarget;
	StripShown = -1;
	StripFade = 1;
	GoTo(EHLScreen::LevelSelect);
	Focus = 3;   // the picture (after BACK and the two arrows)
}

void FHLGame::TickStrip(double Dt, const FHLMenuInput& Menu)
{
	// A drag carries the strip along; letting go settles on the nearest level.
	if (Menu.bDragging)
	{
		StripPos = FMath::Clamp(StripPos - Menu.DragX / (PixelH * 0.16), -0.4, NumLevels() - 0.6);
		StripDrag += FMath::Abs(Menu.DragX);
		if (StripDrag > PixelH * 0.05) { StripTarget = FMath::Clamp(FMath::RoundToInt(StripPos), 0, NumLevels() - 1); }
	}
	else
	{
		StripDrag = 0;
		StripPos += (StripTarget - StripPos) * (1.0 - FMath::Exp(-Dt * 10.0));
	}
	// The world behind goes dark, changes, and comes back.
	if (StripShown != StripTarget)
	{
		StripFade = FMath::Min(1.0, StripFade + Dt * 5.0);
		if (StripFade >= 1.0 && !Menu.bDragging)
		{
			StripShown = StripTarget;
			if (StripTarget < Save->UnlockedLevels) { StartAttract(StripTarget, 1); }
		}
	}
	else if (StripShown < Save->UnlockedLevels) { StripFade = FMath::Max(0.0, StripFade - Dt * 2.0); }
}

void FHLGame::Tick(float DeltaSeconds, const FHLControls& Controls, const FHLMenuInput& Menu, double ScreenW, double ScreenH)
{
	const double Dt = FMath::Clamp((double)DeltaSeconds, 0.0, 0.1);
	RealTime += Dt;
	ScreenTime += Dt;
	Scale = FMath::Max(1.0, ScreenH) / kViewHeight;
	ViewW = FMath::Max(1.0, ScreenW) / Scale;
	PixelW = FMath::Max(1.0, ScreenW);
	PixelH = FMath::Max(1.0, ScreenH);

	HandleMenu(Menu);
	if (Screen == EHLScreen::LevelSelect) { TickStrip(Dt, Menu); }

	// The lantern grows the moment enough light has been gathered.
	{
		const int32 Rank = DebugRank >= 0 ? DebugRank : RankFor(LightPoints());
		if (Rank > LanternRank && !bAttract)
		{
			RankStamp = RealTime;
			Burst(Sim.P.X, Sim.P.Y - 14.0, 26, 130, 40, 1.9, 1.3, 1.0f, 1.0f, -30, false, true);
			if (Audio) { Audio->OnUiSound(EHLUiSound::Grow); }
		}
		LanternRank = Rank;
		MenuLift += ((Screen == EHLScreen::LevelSelect ? 78.0 : Screen == EHLScreen::Title ? 30.0 : 0.0) - MenuLift) * (1.0 - FMath::Exp(-Dt * 5.0));
		RankShown += (LanternRank - RankShown) * (1.0 - FMath::Exp(-Dt * 2.0));
	}

	if (Screen != EHLScreen::Paused)
	{
		StepWorld(Dt, Controls);
	}
	UpdateCamera(Dt, false);

	// The script line at the top right: fade the old one out before the new one comes in.
	{
		int32 Here = -1;
		for (int32 I = 0; I < (int32)Sim.Level->Notes.size() && Here < 0; ++I)
		{
			const FNoteDef& N = Sim.Level->Notes[I];
			if (Sim.P.X >= N.X0 && Sim.P.X <= N.X1 && (N.UntilGate < 0 || !Sim.Gates[N.UntilGate].Open)) { Here = I; }
		}
		if (Here != NoteIndex) { NoteIndex = Here; NoteWait = 0; }
		else if (Screen == EHLScreen::Playing) { NoteWait += Dt; }
		const FString Want = WantedNote();
		if (Want == NoteText && !Want.IsEmpty()) { NoteAlpha = FMath::Min(1.0, NoteAlpha + Dt * 2.5); }
		else
		{
			NoteAlpha -= Dt * 3.0;
			if (NoteAlpha <= 0) { NoteAlpha = 0; NoteText = Want; }
		}
	}

	// Particles drift, rise or fall, and fade (frozen while paused).
	if (Screen != EHLScreen::Paused)
	{
		TickAmbient(Dt);
		for (int32 I = Particles.Num() - 1; I >= 0; --I)
		{
			FHLParticle& Pt = Particles[I];
			Pt.Life -= Dt;
			if (Pt.Life <= 0) { Particles.RemoveAtSwap(I, EAllowShrinking::No); continue; }
			Pt.VY += Pt.Gravity * Dt;
			const double Drag = FMath::Exp(-Dt * (Pt.bGrow ? 3.0 : 1.2));
			Pt.VX *= Drag;
			if (Pt.bGrow) { Pt.VY *= Drag; }
			Pt.X += Pt.VX * Dt;
			Pt.Y += Pt.VY * Dt;
		}
		// Shoving a crate scuffs up a steady trail of dust.
		if (Sim.Phase == EPhase::Playing && Sim.P.PushTimer > 0 && Sim.P.Grounded)
		{
			PushDust -= Dt;
			if (PushDust <= 0)
			{
				PushDust = 0.07;
				Burst(Sim.P.X + Sim.P.Facing * 12.0, Sim.P.Y, 1, 22, 8, 2.6, 0.5, 0.42f, 0.26f, -6, true);
			}
		}
	}

	Shake = FMath::Max(0.0, Shake - Dt * 12.0);
	Lightning = FMath::Max(0.0, Lightning - Dt * 3.2);

	if (Audio)
	{
		const FTheme& T = Sim.Level->Theme;
		const bool bMenu = Screen != EHLScreen::Playing;
		double Warm = 0;
		if (T.Dawn > 0)
		{
			Warm = T.Dawn * SmoothStep(0.45, 1.0, (RenderX - Sim.Level->StartX) / FMath::Max(1.0, Sim.Level->GoalX - Sim.Level->StartX));
		}
		Audio->SetMix((float)T.Rain, (float)T.Wind, Save->bMusic, Save->bSound, bMenu, (float)Warm);
	}
}

void FHLGame::StepWorld(double Dt, const FHLControls& Controls)
{
	LevelTime += Dt;
	Accumulator += Dt;
	const FTheme& T = Sim.Level->Theme;
	while (Accumulator >= kStep)
	{
		PrevX = Sim.P.X;
		PrevY = Sim.P.Y;
		FInput In;
		if (bAttract || (bAutopilotInPlay && Screen == EHLScreen::Playing))
		{
			In = Pilot.Decide(Sim);
		}
		else if (Screen == EHLScreen::Playing)
		{
			In.Dir = Controls.Dir;
			In.Jump = Controls.Jump;
			In.Down = Controls.Down;
			In.Act = Controls.Act;
		}
		Sim.Events.clear();
		Sim.Step(In);
		for (const HL::FEvent& E : Sim.Events)
		{
			OnEventJuice(E);
			if (E.Type == EEvent::Footstep && Sim.P.SupportIndex >= 0 &&
				((Sim.P.SupportKind == ESupport::Platform && Sim.Level->Platforms[Sim.P.SupportIndex].Style == 1) ||
				 (Sim.P.SupportKind == ESupport::Crumble && Sim.Level->Crumbles[Sim.P.SupportIndex].bPlank)))
			{
				CueTimer[(int32)EHLCue::PlankStep] = 0;
				Cue(EHLCue::PlankStep, E.X, 100, 0.05);
			}
			if (E.Type == EEvent::Land && E.Strength > 0.75) { Shake = FMath::Max(Shake, 1.2); }
			if (E.Type == EEvent::EmberCollect && !bAttract && !bAutopilotInPlay && Save->EmberMask.IsValidIndex(LevelIndex))
			{
				EmberStamp = RealTime;
				for (int32 K = 0; K < (int32)Sim.EmberTaken.size(); ++K) { if (Sim.EmberTaken[K]) { Save->EmberMask[LevelIndex] |= (1 << K); } }
				SaveProgress();
			}
			if (E.Type == EEvent::Respawn) { PrevX = Sim.P.X; PrevY = Sim.P.Y; }
			if (E.Type == EEvent::Checkpoint && !bAttract && !bAutopilotInPlay && Screen == EHLScreen::Playing)
			{
				// Progress is kept checkpoint by checkpoint: CONTINUE comes back to this one.
				Save->LastCheckpoint = Sim.CheckpointIndex;
				Save->LastTime = (float)Sim.PlayTime;
				Save->LastDeaths = Sim.Deaths;
				if (Save->ReachedCheckpoints.IsValidIndex(LevelIndex))
				{
					Save->ReachedCheckpoints[LevelIndex] = FMath::Max(Save->ReachedCheckpoints[LevelIndex], Sim.CheckpointIndex + 1);
				}
				SaveProgress();
			}
			if (Audio)
			{
				const float Pan = (float)FMath::Clamp(((E.X - CamX) / FMath::Max(1.0, ViewW)) * 2.0 - 1.0, -1.0, 1.0);
				const float Dist = (float)FMath::Abs(E.X - Sim.P.X);
				Audio->OnSimEvent(E, Pan, Dist);
			}
		}
		Accumulator -= kStep;
	}

	const double A = Accumulator / kStep;
	if (FMath::Abs(Sim.P.X - PrevX) > 40.0 || FMath::Abs(Sim.P.Y - PrevY) > 40.0)
	{
		RenderX = Sim.P.X;
		RenderY = Sim.P.Y;
	}
	else
	{
		RenderX = FMath::Lerp(PrevX, Sim.P.X, A);
		RenderY = FMath::Lerp(PrevY, Sim.P.Y, A);
	}

	// Storm lightning: a flash, then thunder a moment later.
	if (T.Lightning > 0 && RealTime >= NextLightningCheck)
	{
		NextLightningCheck = RealTime + 1.0;
		if (FMath::FRand() < T.Lightning)
		{
			const float Strength = FMath::FRandRange(0.6f, 1.0f);
			Lightning = Save->bReduceFlashing ? 0.0 : Strength;
			if (Audio) { Audio->OnThunder(Strength, FMath::FRandRange(0.3f, 1.4f)); }
		}
	}

	if (bAttract && Sim.Phase == EPhase::Won && Sim.PhaseTime > kAttractNextDelay)
	{
		// Cycle the attract mode through the levels the player has reached.
		if (Screen == EHLScreen::LevelSelect) { StartAttract(LevelIndex, 1); }
		else { StartAttract((LevelIndex + 1) % FMath::Max(1, Save->UnlockedLevels)); }
	}
	else if (!bAttract && Screen == EHLScreen::Playing && Sim.Phase == EPhase::Won && Sim.PhaseTime > kCompleteDelay)
	{
		CompleteLevel();
	}
}

void FHLGame::UpdateCamera(double Dt, bool bSnap)
{
	const FLevelDef& L = *Sim.Level;
	double TX = RenderX - kCameraLead * ViewW;
	TX = FMath::Clamp(TX, L.MinX, FMath::Max(L.MinX, L.MaxX - ViewW));
	const double TY = FMath::Min(0.0, (RenderY - kPlayerH) - 110.0);
	if (bSnap)
	{
		CamX = TX;
		CamY = TY;
		return;
	}
	CamX += (TX - CamX) * (1.0 - FMath::Exp(-Dt * 6.0));
	CamY += (TY - CamY) * (1.0 - FMath::Exp(-Dt * 4.0));
}

void FHLGame::CompleteLevel()
{
	ResultTime = (float)Sim.PlayTime;
	ResultDeaths = Sim.Deaths;
	float& Best = Save->BestTimes[LevelIndex];
	bNewBest = Best <= 0 || ResultTime < Best;
	if (bNewBest)
	{
		Best = ResultTime;
		Save->BestDeaths[LevelIndex] = ResultDeaths;
	}
	// Medals: a clean run (no falls), every ember, and a time under par.
	{
		int32 M = 0;
		if (Sim.Deaths == 0) { M |= 1; }
		if (Sim.EmberTaken.size() > 0 && Sim.EmbersTaken() == (int32)Sim.EmberTaken.size()) { M |= 2; }
		if (Sim.Level->Par > 0 && Sim.PlayTime <= Sim.Level->Par) { M |= 4; }
		const int32 Old = Save->Medals.IsValidIndex(LevelIndex) ? Save->Medals[LevelIndex] : 0;
		ResultMedals = M;
		NewMedals = M & ~Old;
		if (Save->Medals.IsValidIndex(LevelIndex)) { Save->Medals[LevelIndex] = Old | M; }
	}
	Save->UnlockedLevels = FMath::Clamp(FMath::Max(Save->UnlockedLevels, LevelIndex + 2), 1, NumLevels());
	Save->LastCheckpoint = -1;
	Save->LastTime = 0.f;
	Save->LastDeaths = 0;
	if (Save->ReachedCheckpoints.IsValidIndex(LevelIndex)) { Save->ReachedCheckpoints[LevelIndex] = (int32)Sim.Level->Checkpoints.size(); }
	const bool bLast = LevelIndex == NumLevels() - 1;
	if (bLast)
	{
		Save->bFinishedGame = true;
		Save->LastLevel = 0;
	}
	else
	{
		Save->LastLevel = LevelIndex + 1;
	}
	SaveProgress();
	GoTo(bLast ? EHLScreen::Ending : EHLScreen::LevelComplete);
	if (Audio) { Audio->OnUiSound(EHLUiSound::Select); }
}

void FHLGame::Back()
{
	switch (Screen)
	{
	case EHLScreen::LevelSelect:
		if (ReturnScreen == EHLScreen::Paused)
		{
			// The run was put away while other levels played behind the strip: take it out again.
			StartLevel(Save->LastLevel, Save->LastCheckpoint);
			GoTo(EHLScreen::Paused);
		}
		else
		{
			if (!bAttract) { StartAttract(Save->LastLevel); }
			GoTo(EHLScreen::Title);
		}
		break;
	case EHLScreen::Settings:
		GoTo(ReturnScreen);
		break;
	case EHLScreen::Credits:
		GoTo(EHLScreen::Settings);
		break;
	case EHLScreen::Paused:
		GoTo(EHLScreen::Playing);
		break;
	case EHLScreen::Playing:
		GoTo(EHLScreen::Paused);
		break;
	case EHLScreen::LevelComplete:
		ReturnScreen = EHLScreen::Title;
		OpenLevels(Save->LastLevel);
		break;
	case EHLScreen::Title:
		// Android convention: Back on the first screen leaves the app. (Esc on desktop does nothing
		// here, so a stray key press can't close the game; use the QUIT button.)
#if PLATFORM_ANDROID
		SaveProgress();
		bQuitRequested = true;
#endif
		return;
	default:
		return;
	}
	if (Audio) { Audio->OnUiSound(EHLUiSound::Back); }
}

void FHLGame::Activate(const FHLButton& B)
{
	if (!B.bEnabled) { return; }
	if (Audio && B.Action != EHLAction::Pause) { Audio->OnUiSound(B.Action == EHLAction::Back ? EHLUiSound::Back : EHLUiSound::Select); }
	switch (B.Action)
	{
	case EHLAction::Play:
		StartLevel(FMath::Clamp(Save->LastLevel, 0, Save->UnlockedLevels - 1), Save->LastCheckpoint);
		break;
	case EHLAction::Levels:
		StoreRun();
		ReturnScreen = Screen == EHLScreen::Paused ? EHLScreen::Paused : EHLScreen::Title;
		OpenLevels(Screen == EHLScreen::Paused ? LevelIndex : Save->LastLevel);
		break;
	case EHLAction::StripTo:
		StripTarget = FMath::Clamp(B.Param, 0, NumLevels() - 1);
		break;
	case EHLAction::ToggleHints:
		Save->bHintsAlways = !Save->bHintsAlways;
		SaveProgress();
		break;
	case EHLAction::Settings:
		ReturnScreen = Screen;
		GoTo(EHLScreen::Settings);
		break;
	case EHLAction::Credits:
		GoTo(EHLScreen::Credits);
		break;
	case EHLAction::Back:
		Back();
		break;
	case EHLAction::SelectLevel:
		// The level that was left half-way carries on from its last cairn; any other starts from the beginning.
		if (B.Param < Save->UnlockedLevels) { StartLevel(B.Param, B.Param == Save->LastLevel ? Save->LastCheckpoint : -1); }
		break;
	case EHLAction::Resume:
		bWelcome = false;
		GoTo(EHLScreen::Playing);
		break;
	case EHLAction::RestartCheckpoint:
		{
			// The clock keeps running through a retry: going back to the cairn does not wind it back.
			const double Time = Sim.PlayTime;
			const int32 Falls = Sim.Deaths;
			StartLevel(LevelIndex, Sim.CheckpointIndex);
			Sim.PlayTime = Time;
			Sim.Deaths = Falls;
		}
		break;
	case EHLAction::RestartLevel:
	case EHLAction::Replay:
		StartLevel(LevelIndex);
		break;
	case EHLAction::QuitToTitle:
		StoreRun();
		SaveProgress();
		StartAttract(Save->LastLevel);
		GoTo(EHLScreen::Title);
		break;
	case EHLAction::NextLevel:
		StartLevel(LevelIndex + 1);
		break;
	case EHLAction::PlayAgain:
		StartLevel(0);
		break;
	case EHLAction::ToggleMusic:
		Save->bMusic = !Save->bMusic;
		SaveProgress();
		break;
	case EHLAction::ToggleSound:
		Save->bSound = !Save->bSound;
		SaveProgress();
		break;
	case EHLAction::CycleTouch:
		Save->TouchMode = (EHLTouchMode)(((int32)Save->TouchMode + 1) % 3);
		SaveProgress();
		break;
	case EHLAction::ToggleGrain:
		Save->bFilmGrain = !Save->bFilmGrain;
		SaveProgress();
		break;
	case EHLAction::CyclePadSize:
		Save->PadScale = Save->PadScale < 0.9f ? 1.f : (Save->PadScale < 1.1f ? 1.2f : 0.85f);
		SaveProgress();
		break;
	case EHLAction::ToggleTimer:
		Save->bTimer = !Save->bTimer;
		SaveProgress();
		break;
	case EHLAction::ToggleFlashing:
		Save->bReduceFlashing = !Save->bReduceFlashing;
		SaveProgress();
		break;
	case EHLAction::Calibrate:
		CalibrateReturn = Screen;
		CalibrateStep = 0;
		GoTo(EHLScreen::Calibrate);
		break;
	case EHLAction::SkipCalibrate:
		Save->bTouchCalibrated = true;
		SaveProgress();
		GoTo(CalibrateReturn);
		break;
	case EHLAction::PrivacyPolicy:
		// Store policy: the privacy policy must be reachable from inside the app.
		FPlatformProcess::LaunchURL(TEXT("https://sachin-malaghan.github.io/HollowLight/privacy.html"), nullptr, nullptr);
		break;
	case EHLAction::Quit:
		SaveProgress();
		bQuitRequested = true;
		break;
	case EHLAction::Pause:
		GoTo(EHLScreen::Paused);
		break;
	default:
		break;
	}
}

void FHLGame::HandleCalibration(const FHLMenuInput& Menu)
{
	if (!Menu.bClick || ScreenTime < 0.4) { return; }
	const FVector2D Raw(Menu.RawPointer.X / PixelW, Menu.RawPointer.Y / PixelH);
	const FVector2D Target = CalibrateTarget(CalibrateStep);
	// Ignore stray taps far from the light (the SKIP button is handled as a normal button).
	if (FMath::Abs(Raw.X - Target.X) > 0.2 || FMath::Abs(Raw.Y - Target.Y) > 0.3) { return; }
	CalibrateRaw[CalibrateStep] = Raw;
	if (Audio) { Audio->OnUiSound(EHLUiSound::Select); }
	if (CalibrateStep < kCalibratePoints - 1)
	{
		++CalibrateStep;
		ScreenTime = 0;
		return;
	}

	// reported = Scale * true + Offset, fitted per axis to all four taps (least squares).
	double MTx = 0, MTy = 0, MRx = 0, MRy = 0;
	for (int32 I = 0; I < kCalibratePoints; ++I)
	{
		const FVector2D T = CalibrateTarget(I);
		MTx += T.X; MTy += T.Y; MRx += CalibrateRaw[I].X; MRy += CalibrateRaw[I].Y;
	}
	MTx /= kCalibratePoints; MTy /= kCalibratePoints; MRx /= kCalibratePoints; MRy /= kCalibratePoints;
	double Sxx = 0, Sxy = 0, Syy = 0, Syx = 0;
	for (int32 I = 0; I < kCalibratePoints; ++I)
	{
		const FVector2D T = CalibrateTarget(I);
		Sxx += (T.X - MTx) * (T.X - MTx);
		Sxy += (T.X - MTx) * (CalibrateRaw[I].X - MRx);
		Syy += (T.Y - MTy) * (T.Y - MTy);
		Syx += (T.Y - MTy) * (CalibrateRaw[I].Y - MRy);
	}
	double SX = Sxx > 1e-6 ? Sxy / Sxx : 1.0, SY = Syy > 1e-6 ? Syx / Syy : 1.0;
	double OX = MRx - SX * MTx, OY = MRy - SY * MTy;
	// How far the taps sit from the fitted line, and from where they were asked for.
	double Residual = 0, ErrX = 0, ErrY = 0;
	for (int32 I = 0; I < kCalibratePoints; ++I)
	{
		const FVector2D T = CalibrateTarget(I);
		Residual = FMath::Max(Residual, FMath::Max(FMath::Abs(SX * T.X + OX - CalibrateRaw[I].X), FMath::Abs(SY * T.Y + OY - CalibrateRaw[I].Y)));
		ErrX = FMath::Max(ErrX, FMath::Abs(CalibrateRaw[I].X - T.X));
		ErrY = FMath::Max(ErrY, FMath::Abs(CalibrateRaw[I].Y - T.Y));
	}
	// Four taps that do not agree with each other are a shaky hand, not a skewed screen: leave touches alone.
	// Otherwise correct anything bigger than a fingertip's wobble, within limits that make sense.
	const bool bConsistent = Residual < 0.05;
	const bool bSaneX = SX > 0.8 && SX < 1.25 && FMath::Abs(OX) < 0.15;
	const bool bSaneY = SY > 0.8 && SY < 1.25 && FMath::Abs(OY) < 0.15;
	if (!bConsistent || !bSaneX || ErrX < 0.006) { SX = 1; OX = 0; }
	if (!bConsistent || !bSaneY || ErrY < 0.01) { SY = 1; OY = 0; }
	Save->TouchScaleX = (float)SX;
	Save->TouchOffsetX = (float)OX;
	Save->TouchScaleY = (float)SY;
	Save->TouchOffsetY = (float)OY;
	Save->bTouchCalibrated = true;
	SaveProgress();
	GoTo(CalibrateReturn);
}

void FHLGame::HandleMenu(const FHLMenuInput& Menu)
{
	if (Screen == EHLScreen::Calibrate) { HandleCalibration(Menu); }
	if (Screen == EHLScreen::Playing && (Menu.Pause || Menu.Back))
	{
		GoTo(EHLScreen::Paused);
		if (Audio) { Audio->OnUiSound(EHLUiSound::Back); }
		return;
	}

	const int32 N = Buttons.Num();
	if (Menu.bPointerMoved || Menu.bClick) { bPointerActive = true; }

	int32 Hover = -1;
	if (Menu.bPointerValid)
	{
		for (int32 I = 0; I < N; ++I)
		{
			if (Buttons[I].bEnabled && Buttons[I].Box.IsInside(Screen == EHLScreen::Calibrate ? Menu.RawPointer : Menu.Pointer)) { Hover = I; break; }
		}
	}
	if (Menu.bPointerMoved && Hover >= 0 && Hover != Focus)
	{
		Focus = Hover;
		if (Audio) { Audio->OnUiSound(EHLUiSound::Move); }
	}
	if (Menu.bClick && Hover >= 0 && !(Screen == EHLScreen::LevelSelect && StripDrag > PixelH * 0.05))
	{
		const FHLButton B = Buttons[Hover];
		Activate(B);
		return;
	}

	// Keyboard / gamepad navigation (not during play: there the only button is pause).
	if (N == 0 || Screen == EHLScreen::Playing) { return; }
	if (Screen == EHLScreen::LevelSelect)
	{
		const int32 Step = (Menu.Right || Menu.Down ? 1 : 0) - (Menu.Left || Menu.Up ? 1 : 0);
		if (Step != 0)
		{
			StripTarget = FMath::Clamp(StripTarget + Step, 0, NumLevels() - 1);
			if (Audio) { Audio->OnUiSound(EHLUiSound::Move); }
		}
		if (Menu.Confirm)
		{
			FHLButton Play;
			Play.Action = EHLAction::SelectLevel;
			Play.Param = StripTarget;
			Play.bEnabled = StripTarget < Save->UnlockedLevels;
			Activate(Play);
			return;
		}
		if (Menu.Back) { Back(); }
		return;
	}
	if (Menu.Up || Menu.Down || Menu.Left || Menu.Right || Menu.Confirm) { bPointerActive = false; }
	auto Move = [&](int32 Delta)
	{
		for (int32 Tries = 0; Tries < N; ++Tries)
		{
			Focus = (Focus + Delta + N) % N;
			if (Buttons[Focus].bEnabled) { break; }
		}
		if (Audio) { Audio->OnUiSound(EHLUiSound::Move); }
	};
	const int32 Row = 1;
	if (Menu.Up) { Move(-Row); }
	if (Menu.Down) { Move(Row); }
	if (Menu.Left) { Move(-1); }
	if (Menu.Right) { Move(1); }
	Focus = FMath::Clamp(Focus, 0, N - 1);
	if (Menu.Confirm && Buttons.IsValidIndex(Focus))
	{
		const FHLButton B = Buttons[Focus];
		Activate(B);
		return;
	}
	if (Menu.Back) { Back(); }
}
