// EMBERHOME: live sound synthesis. (CLAUDE.md: Audio)
#include "Audio/HLAudioSynth.h"

#include "Misc/FileHelper.h"

using namespace HL;

namespace
{
	// Pentatonic scales for the sparse score: minor in the rain, major as the dawn comes.
	const float MinorScale[] = { 220.00f, 261.63f, 293.66f, 329.63f, 392.00f, 440.00f, 523.25f, 587.33f, 659.25f };
	const float MajorScale[] = { 220.00f, 246.94f, 277.18f, 329.63f, 369.99f, 440.00f, 493.88f, 554.37f, 659.25f };

	const int32 CombDelay48k[4] = { 1687, 1601, 2053, 2251 };
	const int32 ApDelay48k[2] = { 556, 441 };
}

UHLAudioSynth::UHLAudioSynth(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	NumChannels = 2;
	bAutoActivate = true;
	bIsUISound = true;          // keeps playing regardless of world pause
	bAllowSpatialization = false;
}

void UHLAudioSynth::BeginOffline()
{
	bOffline = true;
	Stop();
	if (CombBuf[0].Num() == 0)
	{
		int32 SampleRate = 48000;
		Init(SampleRate);
	}
}

void UHLAudioSynth::RenderOffline(float Seconds)
{
	OfflineCarry += Seconds * Rate;
	const int32 Frames = FMath::FloorToInt(OfflineCarry);
	OfflineCarry -= Frames;
	if (Frames <= 0) { return; }
	TArray<float> Buf;
	Buf.SetNumZeroed(Frames * 2);
	bInOfflineCall = true;
	OnGenerateAudio(Buf.GetData(), Frames * 2);
	bInOfflineCall = false;
	Recorded.Reserve(Recorded.Num() + Frames * 2);
	for (float V : Buf) { Recorded.Add((int16)FMath::RoundToInt(FMath::Clamp(V, -1.f, 1.f) * 32767.f)); }
}

bool UHLAudioSynth::SaveWav(const FString& Path) const
{
	TArray<uint8> Out;
	const uint32 DataBytes = Recorded.Num() * sizeof(int16), SampleRate = (uint32)Rate;
	auto Put32 = [&](uint32 V) { Out.Append((const uint8*)&V, 4); };
	auto Put16 = [&](uint16 V) { Out.Append((const uint8*)&V, 2); };
	Out.Append((const uint8*)"RIFF", 4); Put32(36 + DataBytes); Out.Append((const uint8*)"WAVEfmt ", 8);
	Put32(16); Put16(1); Put16(2); Put32(SampleRate); Put32(SampleRate * 4); Put16(4); Put16(16);
	Out.Append((const uint8*)"data", 4); Put32(DataBytes);
	Out.Append((const uint8*)Recorded.GetData(), DataBytes);
	return FFileHelper::SaveArrayToFile(Out, *Path);
}

bool UHLAudioSynth::Init(int32& SampleRate)
{
	if (bOffline && CombBuf[0].Num() > 0) { return true; }   // already set up for the trailer: leave the buffers alone
	NumChannels = 2;
	Rate = (float)SampleRate;
	for (int32 I = 0; I < 4; ++I)
	{
		CombBuf[I].SetNumZeroed(FMath::Max(64, (int32)(CombDelay48k[I] * Rate / 48000.f)));
		CombPos[I] = 0;
	}
	for (int32 I = 0; I < 2; ++I)
	{
		ApBuf[I].SetNumZeroed(FMath::Max(32, (int32)(ApDelay48k[I] * Rate / 48000.f)));
		ApPos[I] = 0;
	}
	return true;
}

// -------------------------------------------------------------------------------------------------
// Game thread

void UHLAudioSynth::Queue(const FVoiceSpec& Spec)
{
	Commands.Enqueue(FCommand{ Spec });
}

void UHLAudioSynth::SetMix(float InRain, float InWind, bool bMusic, bool bSound, bool bMenu, float InWarmth)
{
	TargetRain = bSound ? FMath::Clamp(InRain, 0.f, 2.f) : 0.f;
	TargetWind = bSound ? FMath::Clamp(InWind, 0.f, 2.f) : 0.f;
	TargetMusic = bMusic ? 1.f : 0.f;
	TargetSfx = bSound ? (bMenu ? 0.45f : 1.f) : 0.f;
	TargetWarmth = FMath::Clamp(InWarmth, 0.f, 1.f);
}

void UHLAudioSynth::OnUiSound(EHLUiSound Sound)
{
	FVoiceSpec V;
	V.Tone = 1;
	V.Wet = 0.2f;
	switch (Sound)
	{
	case EHLUiSound::Move: V.F0 = V.F1 = 1480; V.Dur = 0.05f; V.Amp = 0.018f; break;
	case EHLUiSound::Select: V.F0 = 880; V.F1 = 1320; V.Dur = 0.22f; V.Amp = 0.04f; V.Harm = 0.3f; break;
	case EHLUiSound::Grow:
		// the lantern takes: four notes climbing, and a breath of flame
		for (int32 I = 0; I < 4; ++I)
		{
			static const float Up[4] = { 392.f, 523.25f, 659.25f, 1046.5f };
			FVoiceSpec N; N.Delay = 0.13f * I; N.Tone = 1; N.F0 = N.F1 = Up[I]; N.Harm = 0.35f; N.Dur = 2.4f; N.Amp = 0.05f; N.Wet = 0.7f; Queue(N);
		}
		V.Tone = 0; V.Noise = 1; V.Cut1 = 0.2f; V.Cut2 = 0.02f; V.Attack = 0.25f; V.Dur = 1.1f; V.Amp = 0.09f; V.Wet = 0.4f;
		break;
	case EHLUiSound::Back: V.F0 = 740; V.F1 = 520; V.Dur = 0.16f; V.Amp = 0.03f; break;
	}
	Queue(V);
}

void UHLAudioSynth::OnCue(EHLCue Cue, float Near, float Pan)
{
	const float N = FMath::Clamp(Near, 0.f, 1.f), N2 = N * N;
	FVoiceSpec V;
	V.Pan = Pan * 0.7f;
	switch (Cue)
	{
	case EHLCue::SawWhirr:
		// a blade at speed: a harsh buzz that never quite holds its note
		V.Tone = 0.5f; V.Saw = 1.f; V.F0 = FMath::FRandRange(205.f, 225.f); V.F1 = V.F0 * 1.04f; V.Vib = 0.07f; V.VibHz = 47.f;
		V.Noise = 0.7f; V.Cut1 = 0.5f; V.Cut2 = 0.2f; V.Attack = 0.04f; V.Dur = 0.3f; V.Hold = 0.6f; V.Amp = 0.075f * N2; V.Wet = 0.2f;
		Queue(V);
		break;
	case EHLCue::FireCrackle:
		V.Noise = 1; V.Cut1 = FMath::FRandRange(0.6f, 0.95f); V.Cut2 = 0.3f; V.Dur = FMath::FRandRange(0.012f, 0.04f); V.Amp = FMath::FRandRange(0.03f, 0.11f) * N; V.Wet = 0.1f;
		V.Pan += FMath::FRandRange(-0.2f, 0.2f);
		Queue(V);
		break;
	case EHLCue::FireRoar:
		V.Noise = 1; V.Cut1 = 0.05f; V.Cut2 = 0.008f; V.Attack = 0.15f; V.Dur = 0.8f; V.Hold = 0.4f; V.Amp = 0.13f * N; V.Wet = 0.2f;
		Queue(V);
		break;
	case EHLCue::PlankStep:
		// a hollow knock of wood, and the plank's complaint
		V.Tone = 1; V.F0 = FMath::FRandRange(220.f, 260.f); V.F1 = 170; V.Harm = 0.5f; V.Dur = 0.09f; V.Amp = 0.12f; Queue(V);
		V.Tone = 0.5f; V.Saw = 0.8f; V.F0 = 310; V.FMid = FMath::FRandRange(390.f, 450.f); V.F1 = 300; V.Vib = 0.03f; V.VibHz = 31.f; V.Attack = 0.02f; V.Dur = 0.2f; V.Hold = 0.4f; V.Amp = 0.03f;
		Queue(V);
		break;
	case EHLCue::BridgeCreak:
		// rope taking the strain
		V.Tone = 0.5f; V.Saw = 0.9f; V.F0 = FMath::FRandRange(130.f, 160.f); V.FMid = V.F0 * 1.3f; V.F1 = V.F0 * 1.05f; V.KMid = 0.4f; V.Vib = 0.04f; V.VibHz = 23.f;
		V.Attack = 0.06f; V.Dur = 0.55f; V.Hold = 0.5f; V.Amp = 0.04f; V.Wet = 0.3f;
		Queue(V);
		break;
	case EHLCue::WolfPaws:
		V.Tone = 1; V.F0 = 115; V.F1 = 58; V.Dur = 0.07f; V.Amp = 0.17f * N; Queue(V);
		V.Tone = 0; V.Noise = 1; V.Cut1 = 0.2f; V.Cut2 = 0.03f; V.Dur = 0.05f; V.Amp = 0.07f * N; Queue(V);
		break;
	case EHLCue::WolfGrowl:
		// breath, then the growl under it
		V.Noise = 1; V.Cut1 = 0.3f; V.Cut2 = 0.08f; V.Attack = 0.04f; V.Dur = 0.2f; V.Hold = 0.4f; V.Amp = 0.1f * N; Queue(V);
		V.Noise = 0.3f; V.Tone = 0.6f; V.Saw = 1.f; V.F0 = FMath::FRandRange(135.f, 160.f); V.F1 = 115; V.Vib = 0.06f; V.VibHz = 29.f; V.Attack = 0.05f; V.Dur = 0.55f; V.Hold = 0.5f;
		V.Amp = 0.085f * N; V.Wet = 0.3f; V.Delay = 0.22f;
		Queue(V);
		break;
	case EHLCue::DogPaws:
		V.Noise = 1; V.Cut1 = 0.4f; V.Cut2 = 0.1f; V.Dur = 0.03f; V.Amp = 0.04f * N; V.Wet = 0.05f; Queue(V);
		break;
	case EHLCue::DogPant:
		V.Noise = 1; V.Cut1 = 0.36f; V.Cut2 = 0.12f; V.Attack = 0.03f; V.Dur = 0.11f; V.Hold = 0.3f; V.Amp = 0.03f * N; V.Wet = 0.05f; Queue(V);
		V.Delay = 0.17f; V.Cut1 = 0.28f; V.Amp = 0.022f * N; Queue(V);
		break;
	case EHLCue::GhostMoan:
		V.Tone = 1; V.F0 = FMath::FRandRange(280.f, 330.f); V.FMid = V.F0 * 1.26f; V.F1 = V.F0 * 0.9f; V.KMid = 0.4f; V.Attack = 0.45f; V.Dur = 1.6f; V.Hold = 0.3f;
		V.Vib = 0.035f; V.VibHz = 4.5f; V.Amp = 0.025f + 0.045f * N; V.Wet = 0.9f;
		Queue(V);
		V.F0 *= 1.414f; V.FMid *= 1.414f; V.F1 *= 1.414f; V.Amp *= 0.45f; Queue(V);
		break;
	case EHLCue::FloodRush:
		V.Noise = 1; V.Cut1 = 0.11f; V.Cut2 = 0.01f; V.Attack = 0.4f; V.Dur = 1.7f; V.Hold = 0.4f; V.Amp = 0.15f * N; V.Wet = 0.35f; Queue(V);
		V.Noise = 0; V.Tone = 1; V.F0 = FMath::FRandRange(280.f, 420.f); V.F1 = V.F0 * 1.9f; V.Attack = 0.004f; V.Dur = 0.07f; V.Hold = 0; V.Amp = 0.035f * N; V.Delay = FMath::FRandRange(0.f, 0.6f);
		Queue(V);   // a bubble
		break;
	case EHLCue::Ratchet:
		V.Noise = 1; V.Cut1 = 0.9f; V.Cut2 = 0.4f; V.Dur = 0.02f; V.Amp = 0.09f * N2; Queue(V);
		V.Noise = 0; V.Tone = 1; V.F0 = 900; V.F1 = 860; V.Harm = 0.5f; V.Dur = 0.05f; V.Amp = 0.015f * N2; Queue(V);
		break;
	case EHLCue::Scree:
		V.Noise = 1; V.Cut1 = FMath::FRandRange(0.2f, 0.35f); V.Cut2 = 0.03f; V.Attack = 0.02f; V.Dur = 0.22f; V.Amp = 0.1f; Queue(V);
		break;
	default:
		break;
	}
}

void UHLAudioSynth::OnThunder(float Strength, float Delay)
{
	FVoiceSpec V;
	V.Delay = Delay;
	V.Noise = 1;
	V.Cut1 = 0.012f;
	V.Cut2 = 0.0015f;
	V.Attack = 0.25f;
	V.Dur = 3.6f;
	V.Amp = 1.3f * Strength;
	V.Wet = 0.3f;
	Queue(V);
	FVoiceSpec Crack = V;
	Crack.Delay = Delay;
	Crack.Cut1 = 0.08f;
	Crack.Cut2 = 0.01f;
	Crack.Attack = 0.01f;
	Crack.Dur = 0.6f;
	Crack.Amp = 0.35f * Strength;
	Queue(Crack);
}

void UHLAudioSynth::OnSimEvent(const HL::FEvent& E, float Pan, float Distance)
{
	const float Near = FMath::Clamp(1.f - Distance / 900.f, 0.12f, 1.f);
	const float S = (float)E.Strength;
	FVoiceSpec V;
	V.Pan = Pan * 0.6f;
	switch (E.Type)
	{
	case EEvent::Footstep:
		V.Noise = 1; V.Cut1 = 0.16f; V.Cut2 = 0.018f; V.Dur = 0.075f; V.Amp = 0.11f * S; V.Wet = 0.05f;
		Queue(V);
		V.Cut1 = 0.55f; V.Cut2 = 0.25f; V.Dur = 0.03f; V.Amp = 0.03f * S;   // wet grass tick
		Queue(V);
		break;
	case EEvent::Jump:
		V.Noise = 0.8f; V.Tone = 0.15f; V.F0 = 300; V.F1 = 520; V.Cut1 = 0.10f; V.Cut2 = 0.03f; V.Attack = 0.03f; V.Dur = 0.18f; V.Amp = 0.07f;
		Queue(V);
		break;
	case EEvent::Land:
		V.Tone = 1; V.F0 = 120; V.F1 = 45; V.Dur = 0.16f; V.Amp = 0.12f + 0.12f * S;
		Queue(V);
		V.Tone = 0; V.Noise = 1; V.Cut1 = 0.12f; V.Cut2 = 0.02f; V.Dur = 0.1f; V.Amp = 0.08f + 0.05f * S;
		Queue(V);
		break;
	case EEvent::PushStart:
		V.Noise = 1; V.Cut1 = 0.05f; V.Cut2 = 0.008f; V.Attack = 0.06f; V.Dur = 0.5f; V.Amp = 0.09f;
		Queue(V);
		break;
	case EEvent::TrapSnap:
	case EEvent::TrapSnapCrate:
		V.Amp = Near;
		{
			FVoiceSpec Click = V; Click.Noise = 1; Click.Cut1 = 0.9f; Click.Cut2 = 0.25f; Click.Dur = 0.035f; Click.Amp = 0.4f * Near; Queue(Click);
			FVoiceSpec Ring = V; Ring.Tone = 1; Ring.F0 = 2240; Ring.F1 = 2190; Ring.Harm = 0.4f; Ring.Dur = 0.32f; Ring.Amp = 0.05f * Near; Ring.Wet = 0.3f; Queue(Ring);
			FVoiceSpec Thud = V; Thud.Tone = 1; Thud.F0 = 95; Thud.F1 = 50; Thud.Dur = 0.14f; Thud.Amp = 0.25f * Near; Queue(Thud);
		}
		break;
	case EEvent::Death:
		{
			// What took the light decides how it sounds. S is the cause: 1 pit, 2 trap, 3 log, 4 water, 5 ghost,
			// 6 machine, 7 fire, 8 wolf.
			const int32 Cause = (int32)S;
			auto Yelp = [&](float Hi, float Lo, float Delay)
			{
				FVoiceSpec Y = V; Y.Delay = Delay; Y.Tone = 0.6f; Y.Saw = 0.7f; Y.F0 = Hi; Y.FMid = Hi * 1.15f; Y.F1 = Lo; Y.KMid = 0.2f; Y.Attack = 0.01f; Y.Dur = 0.28f; Y.Hold = 0.3f; Y.Amp = 0.07f; Y.Wet = 0.3f; Queue(Y);
			};
			// the lantern going out is always there
			FVoiceSpec Out = V; Out.Tone = 1; Out.F0 = 520; Out.F1 = 140; Out.Attack = 0.02f; Out.Dur = 1.1f; Out.Amp = 0.05f; Out.Wet = 0.5f; Out.bMusicBus = false; Queue(Out);
			switch (Cause)
			{
			case 1:   // a fall: a long falling whistle of air, then a far, dull thud
				{
					FVoiceSpec W = V; W.Tone = 1; W.F0 = 1500; W.F1 = 260; W.Harm = 0.2f; W.Attack = 0.02f; W.Dur = 0.7f; W.Hold = 0.1f; W.Amp = 0.06f; W.Wet = 0.5f; Queue(W);
					FVoiceSpec Air = V; Air.Noise = 1; Air.Cut1 = 0.3f; Air.Cut2 = 0.05f; Air.Attack = 0.05f; Air.Dur = 0.7f; Air.Amp = 0.07f; Queue(Air);
					FVoiceSpec Thud = V; Thud.Delay = 0.62f; Thud.Tone = 1; Thud.F0 = 70; Thud.F1 = 34; Thud.Dur = 0.5f; Thud.Amp = 0.2f; Thud.Wet = 0.5f; Queue(Thud);
					Yelp(900.f, 380.f, 0.f);
				}
				break;
			case 2:   // jaws: the snap is already playing; add the cry and the crunch
				Yelp(820.f, 330.f, 0.02f);
				{ FVoiceSpec C = V; C.Noise = 1; C.Cut1 = 0.7f; C.Cut2 = 0.2f; C.Dur = 0.05f; C.Amp = 0.18f; Queue(C); }
				break;
			case 3:   // a log: wood on bone
				{
					FVoiceSpec K = V; K.Tone = 1; K.F0 = 150; K.F1 = 70; K.Harm = 0.5f; K.Dur = 0.2f; K.Amp = 0.22f; Queue(K);
					FVoiceSpec Cr = V; Cr.Noise = 1; Cr.Cut1 = 0.5f; Cr.Cut2 = 0.1f; Cr.Dur = 0.08f; Cr.Amp = 0.12f; Queue(Cr);
					Yelp(760.f, 300.f, 0.03f);
				}
				break;
			case 4:   // water closing over: a glug and bubbles
				{
					FVoiceSpec G1 = V; G1.Tone = 1; G1.F0 = 200; G1.F1 = 90; G1.Dur = 0.2f; G1.Amp = 0.1f; G1.Wet = 0.5f; Queue(G1);
					for (int32 I = 0; I < 4; ++I)
					{
						FVoiceSpec B = V; B.Delay = 0.12f + 0.11f * I; B.Tone = 1; B.F0 = 260.f + 60.f * I; B.F1 = B.F0 * 1.8f; B.Dur = 0.07f; B.Amp = 0.04f; B.Wet = 0.4f; Queue(B);
					}
				}
				break;
			case 5:   // the ghost: a cold breath, and the light's last chime going down
				{
					FVoiceSpec Br = V; Br.Noise = 1; Br.Cut1 = 0.05f; Br.Cut2 = 0.01f; Br.Attack = 0.3f; Br.Dur = 1.4f; Br.Hold = 0.4f; Br.Amp = 0.2f; Br.Wet = 0.6f; Queue(Br);
					FVoiceSpec Ch = V; Ch.Tone = 1; Ch.F0 = 988; Ch.F1 = 740; Ch.Harm = 0.4f; Ch.Dur = 1.6f; Ch.Amp = 0.04f; Ch.Wet = 0.8f; Queue(Ch);
				}
				break;
			case 6:   // a machine: iron, bone, a ring
				{
					FVoiceSpec M = V; M.Tone = 1; M.F0 = 90; M.F1 = 42; M.Dur = 0.3f; M.Amp = 0.3f; Queue(M);
					FVoiceSpec Cr = V; Cr.Noise = 1; Cr.Cut1 = 0.65f; Cr.Cut2 = 0.15f; Cr.Dur = 0.14f; Cr.Amp = 0.22f; Queue(Cr);
					FVoiceSpec Rg = V; Rg.Tone = 1; Rg.F0 = 1320; Rg.F1 = 1290; Rg.Harm = 0.6f; Rg.Dur = 0.6f; Rg.Amp = 0.025f; Rg.Wet = 0.5f; Queue(Rg);
					Yelp(840.f, 320.f, 0.04f);
				}
				break;
			case 7:   // fire: a whoosh that takes the breath, and a hiss
				{
					FVoiceSpec Wh = V; Wh.Noise = 1; Wh.Cut1 = 0.25f; Wh.Cut2 = 0.03f; Wh.Attack = 0.05f; Wh.Dur = 0.7f; Wh.Hold = 0.3f; Wh.Amp = 0.22f; Queue(Wh);
					FVoiceSpec Hs = V; Hs.Delay = 0.1f; Hs.Noise = 1; Hs.Cut1 = 0.8f; Hs.Cut2 = 0.4f; Hs.Dur = 0.9f; Hs.Amp = 0.06f; Queue(Hs);
					Yelp(950.f, 420.f, 0.02f);
				}
				break;
			case 8:   // the wolf: a snarl at the throat and the snap of the jaws
				{
					FVoiceSpec Sn = V; Sn.Tone = 0.6f; Sn.Saw = 1.f; Sn.F0 = 150; Sn.F1 = 110; Sn.Vib = 0.07f; Sn.VibHz = 30.f; Sn.Noise = 0.6f; Sn.Cut1 = 0.2f; Sn.Cut2 = 0.03f; Sn.Attack = 0.02f; Sn.Dur = 0.5f; Sn.Hold = 0.4f; Sn.Amp = 0.14f; Queue(Sn);
					FVoiceSpec Sp = V; Sp.Delay = 0.08f; Sp.Noise = 1; Sp.Cut1 = 0.85f; Sp.Cut2 = 0.35f; Sp.Dur = 0.04f; Sp.Amp = 0.26f; Queue(Sp);
					Yelp(880.f, 350.f, 0.1f);
				}
				break;
			default:
				break;
			}
			FVoiceSpec Boom = V; Boom.Tone = 1; Boom.F0 = 62; Boom.F1 = 34; Boom.Dur = 1.4f; Boom.Amp = Cause == 1 ? 0.1f : 0.2f; Boom.Wet = 0.4f; Queue(Boom);
		}
		break;
	case EEvent::Respawn:
		for (int32 I = 0; I < 3; ++I)
		{
			FVoiceSpec N = V; N.Delay = 0.12f * I; N.Tone = 1; N.F0 = N.F1 = MinorScale[3 + I * 2]; N.Harm = 0.25f; N.Dur = 1.2f; N.Amp = 0.035f; N.Wet = 0.55f; Queue(N);
		}
		break;
	case EEvent::Checkpoint:
		{
			FVoiceSpec Bell = V; Bell.Tone = 1; Bell.F0 = Bell.F1 = 880; Bell.Harm = 0.5f; Bell.Dur = 2.2f; Bell.Amp = 0.05f; Bell.Wet = 0.6f; Queue(Bell);
			FVoiceSpec Hi = Bell; Hi.Delay = 0.09f; Hi.F0 = Hi.F1 = 1318.5f; Hi.Dur = 1.6f; Hi.Amp = 0.025f; Queue(Hi);
		}
		break;
	case EEvent::Goal:
		{
			const float Chord[] = { 220.f, 277.18f, 329.63f, 440.f, 554.37f, 659.25f };
			for (int32 I = 0; I < 6; ++I)
			{
				FVoiceSpec N; N.Delay = 0.16f * I; N.Tone = 1; N.F0 = N.F1 = Chord[I]; N.Harm = 0.2f; N.Attack = 0.9f; N.Dur = 6.0f; N.Amp = 0.045f; N.Wet = 0.7f; N.Pan = (I - 2.5f) * 0.12f; N.bMusicBus = true;
				Queue(N);
			}
		}
		break;
	case EEvent::CrateLand:
		V.Tone = 1; V.F0 = 85; V.F1 = 52; V.Dur = 0.2f; V.Amp = (0.12f + 0.15f * S) * Near; Queue(V);
		V.Tone = 0; V.Noise = 1; V.Cut1 = 0.09f; V.Cut2 = 0.015f; V.Dur = 0.12f; V.Amp = 0.1f * Near; Queue(V);
		break;
	case EEvent::CrateSplash:
	case EEvent::Splash:
		V.Noise = 1; V.Cut1 = 0.35f; V.Cut2 = 0.03f; V.Attack = 0.004f; V.Dur = 0.55f; V.Amp = 0.2f * Near; V.Wet = 0.35f; Queue(V);
		V.Noise = 0; V.Tone = 1; V.F0 = 320; V.F1 = 120; V.Dur = 0.25f; V.Amp = 0.04f * Near; Queue(V);
		break;
	case EEvent::CrateReset:
		V.Noise = 1; V.Cut1 = 0.1f; V.Cut2 = 0.05f; V.Attack = 0.2f; V.Dur = 0.6f; V.Amp = 0.05f * Near; Queue(V);
		break;
	case EEvent::CrumbleCreak:
		V.Tone = 0.6f; V.F0 = 150; V.F1 = 105; V.Harm = 0.8f; V.Noise = 0.4f; V.Cut1 = 0.05f; V.Cut2 = 0.01f; V.Dur = 0.45f; V.Amp = 0.07f; Queue(V);
		break;
	case EEvent::CrumbleFall:
		V.Noise = 1; V.Cut1 = 0.7f; V.Cut2 = 0.12f; V.Dur = 0.09f; V.Amp = 0.25f * Near; Queue(V);
		V.Cut1 = 0.08f; V.Cut2 = 0.01f; V.Delay = 0.05f; V.Dur = 0.35f; V.Amp = 0.12f * Near; Queue(V);
		break;
	case EEvent::Slide:
		V.Noise = 1; V.Cut1 = 0.09f; V.Cut2 = 0.012f; V.Attack = 0.02f; V.Dur = 0.55f; V.Amp = 0.12f; Queue(V);   // cloth on wet grass
		break;
	case EEvent::Vault:
		V.Noise = 0.8f; V.Tone = 0.1f; V.F0 = 260; V.F1 = 420; V.Cut1 = 0.12f; V.Cut2 = 0.03f; V.Attack = 0.02f; V.Dur = 0.14f; V.Amp = 0.07f; Queue(V);
		break;
	case EEvent::Grab:
		V.Tone = 1; V.F0 = 150; V.F1 = 90; V.Dur = 0.09f; V.Amp = 0.12f; Queue(V);
		V.Tone = 0; V.Noise = 1; V.Cut1 = 0.2f; V.Cut2 = 0.04f; V.Dur = 0.06f; V.Amp = 0.07f; Queue(V);
		break;
	case EEvent::Climb:
		V.Noise = 1; V.Cut1 = 0.07f; V.Cut2 = 0.015f; V.Attack = 0.05f; V.Dur = 0.3f; V.Amp = 0.07f; Queue(V);
		break;
	case EEvent::Roll:
		V.Noise = 1; V.Cut1 = 0.06f; V.Cut2 = 0.01f; V.Attack = 0.03f; V.Dur = 0.4f; V.Amp = 0.11f; Queue(V);
		break;
	case EEvent::HardLand:
		V.Tone = 1; V.F0 = 90; V.F1 = 38; V.Dur = 0.22f; V.Amp = 0.3f; Queue(V);
		V.Tone = 0; V.Noise = 1; V.Cut1 = 0.1f; V.Cut2 = 0.015f; V.Dur = 0.16f; V.Amp = 0.12f; Queue(V);
		break;
	case EEvent::LogSwoosh:
		V.Noise = 1; V.Cut1 = 0.07f; V.Cut2 = 0.025f; V.Attack = 0.16f; V.Dur = 0.5f; V.Amp = 0.13f * Near * Near; V.Wet = 0.2f; Queue(V);
		break;
	case EEvent::Lever:
		V.Noise = 1; V.Cut1 = 0.7f; V.Cut2 = 0.2f; V.Dur = 0.04f; V.Amp = 0.3f * Near; Queue(V);                     // clack
		V.Noise = 0; V.Tone = 1; V.F0 = 210; V.F1 = 120; V.Harm = 0.5f; V.Dur = 0.16f; V.Amp = 0.16f * Near; Queue(V);
		break;
	case EEvent::GateOpen:
	case EEvent::GateShut:
		// chain and timber: a low rumble with a rattle on top
		V.Noise = 1; V.Cut1 = 0.04f; V.Cut2 = 0.02f; V.Attack = 0.08f; V.Dur = 0.9f; V.Amp = 0.2f * Near; V.Wet = 0.25f; Queue(V);
		for (int32 I = 0; I < 5; ++I)
		{
			FVoiceSpec R = V; R.Delay = 0.1f + 0.13f * I; R.Cut1 = 0.8f; R.Cut2 = 0.3f; R.Attack = 0.002f; R.Dur = 0.03f; R.Amp = 0.09f * Near; Queue(R);
		}
		if (E.Type == EEvent::GateShut)
		{
			FVoiceSpec Thud = V; Thud.Delay = 0.5f; Thud.Noise = 0; Thud.Tone = 1; Thud.F0 = 80; Thud.F1 = 42; Thud.Attack = 0.003f; Thud.Dur = 0.25f; Thud.Amp = 0.25f * Near; Queue(Thud);
		}
		break;
	case EEvent::PlateDown:
	case EEvent::PlateUp:
		V.Tone = 1; V.F0 = E.Type == EEvent::PlateDown ? 180.f : 130.f; V.F1 = E.Type == EEvent::PlateDown ? 110.f : 190.f; V.Dur = 0.1f; V.Amp = 0.14f * Near; Queue(V);
		V.Tone = 0; V.Noise = 1; V.Cut1 = 0.5f; V.Cut2 = 0.1f; V.Dur = 0.04f; V.Amp = 0.12f * Near; Queue(V);
		break;
	case EEvent::Pickup:
		V.Tone = 1; V.F0 = 1320; V.F1 = 1300; V.Harm = 0.5f; V.Dur = 0.35f; V.Amp = 0.04f; V.Wet = 0.3f; Queue(V);   // iron on stone
		V.Tone = 0; V.Noise = 1; V.Cut1 = 0.3f; V.Cut2 = 0.06f; V.Dur = 0.07f; V.Amp = 0.1f; Queue(V);
		break;
	case EEvent::UseTool:
		for (int32 I = 0; I < 3; ++I)
		{
			FVoiceSpec R = V; R.Delay = 0.11f * I; R.Noise = 1; R.Cut1 = 0.6f; R.Cut2 = 0.15f; R.Dur = 0.05f; R.Amp = 0.2f; Queue(R);    // ratchet
		}
		V.Delay = 0.3f; V.Tone = 1; V.F0 = 160; V.F1 = 70; V.Harm = 0.6f; V.Dur = 0.3f; V.Amp = 0.2f; Queue(V);
		break;
	case EEvent::Whistle:
		// A person whistling for a dog: two breathy notes, the second bending up and settling.
		V.Tone = 1; V.Noise = 0.1f; V.Cut1 = 0.75f; V.Cut2 = 0.4f; V.Attack = 0.03f; V.Vib = 0.006f; V.Wet = 0.4f; V.Amp = 0.05f;
		V.F0 = 1480; V.FMid = 2200; V.F1 = 2120; V.KMid = 0.6f; V.Dur = 0.2f; V.Hold = 0.7f; Queue(V);
		V.Delay = 0.28f; V.F0 = 1720; V.FMid = 2760; V.F1 = 2480; V.KMid = 0.35f; V.Dur = 0.36f; V.Hold = 0.6f; V.Vib = 0.01f; Queue(V);
		break;
	case EEvent::Bark:
		// A small dog: two quick yaps, each a yelp up and down with a throaty edge and a puff of breath.
		for (int32 I = 0; I < 2; ++I)
		{
			FVoiceSpec Y = V;
			Y.Delay = 0.2f * I;
			Y.Tone = 0.55f; Y.Saw = 0.9f; Y.F0 = 610.f + 50.f * I; Y.FMid = 1010.f + 60.f * I; Y.F1 = 520; Y.KMid = 0.22f;
			Y.Attack = 0.006f; Y.Dur = 0.13f; Y.Hold = 0.3f; Y.Amp = 0.15f * Near; Y.Wet = 0.28f;
			Queue(Y);
			FVoiceSpec B = V;
			B.Delay = Y.Delay; B.Noise = 1; B.Cut1 = 0.5f; B.Cut2 = 0.14f; B.Attack = 0.004f; B.Dur = 0.07f; B.Amp = 0.13f * Near; B.Wet = 0.25f;
			Queue(B);
		}
		break;
	case EEvent::EmberCollect:
		for (int32 I = 0; I < 3; ++I)
		{
			const float Mult[3] = { 1.f, 1.25f, 1.5f };
			FVoiceSpec N = V; N.Delay = 0.07f * I; N.Tone = 1; N.F0 = N.F1 = 1318.5f * Mult[I]; N.Harm = 0.4f; N.Dur = 1.5f; N.Amp = 0.04f; N.Wet = 0.65f; Queue(N);
		}
		break;
	case EEvent::Crush:
		V.Tone = 1; V.F0 = 70; V.F1 = 34; V.Dur = 0.35f; V.Amp = 0.38f * Near * Near; V.Wet = 0.35f; Queue(V);
		V.Tone = 0; V.Noise = 1; V.Cut1 = 0.6f; V.Cut2 = 0.1f; V.Dur = 0.07f; V.Amp = 0.3f * Near * Near; Queue(V);
		V.Noise = 0; V.Tone = 1; V.F0 = 1480; V.F1 = 1440; V.Harm = 0.6f; V.Dur = 0.5f; V.Amp = 0.03f * Near * Near; V.Wet = 0.5f; Queue(V);   // the ring of iron
		break;
	case EEvent::FireOn:
		V.Noise = 1; V.Cut1 = 0.22f; V.Cut2 = 0.02f; V.Attack = 0.05f; V.Dur = 0.9f; V.Hold = 0.4f; V.Amp = 0.16f * Near * Near; V.Wet = 0.2f; Queue(V);
		V.Noise = 0; V.Tone = 1; V.F0 = 90; V.F1 = 140; V.Attack = 0.04f; V.Dur = 0.5f; V.Amp = 0.08f * Near * Near; Queue(V);
		break;
	case EEvent::FloodStart:
		// a valve gives way somewhere below: a groan of iron, then the rush
		V.Tone = 1; V.F0 = 110; V.F1 = 62; V.Harm = 0.7f; V.Saw = 0.5f; V.Attack = 0.1f; V.Dur = 1.4f; V.Hold = 0.3f; V.Amp = 0.12f; V.Wet = 0.6f; Queue(V);
		V.Tone = 0; V.Saw = 0; V.Noise = 1; V.Cut1 = 0.12f; V.Cut2 = 0.008f; V.Attack = 0.8f; V.Dur = 6.0f; V.Hold = 0.6f; V.Amp = 0.2f; V.Wet = 0.4f; V.Delay = 0.5f; Queue(V);
		break;
	case EEvent::WolfHowl:
		// a howl from behind: up, held, falling away
		V.Tone = 1; V.Saw = 0.35f; V.F0 = 330; V.FMid = 560; V.F1 = 420; V.KMid = 0.25f; V.Attack = 0.25f; V.Dur = 2.2f; V.Hold = 0.55f; V.Vib = 0.012f; V.VibHz = 5.f;
		V.Amp = 0.07f; V.Wet = 0.85f; Queue(V);
		V.Tone = 0; V.Saw = 0; V.Vib = 0; V.FMid = 0; V.Noise = 1; V.Cut1 = 0.06f; V.Cut2 = 0.01f; V.Attack = 0.02f; V.Dur = 0.5f; V.Hold = 0; V.Amp = 0.12f; Queue(V);   // and the snarl up close
		break;
	case EEvent::WolfGiveUp:
		V.Tone = 0.6f; V.Saw = 0.9f; V.F0 = 190; V.F1 = 120; V.Attack = 0.03f; V.Dur = 0.7f; V.Hold = 0.4f; V.Vib = 0.05f; V.VibHz = 28.f; V.Noise = 0.5f; V.Cut1 = 0.2f; V.Cut2 = 0.03f;
		V.Amp = 0.1f * Near; V.Wet = 0.4f; Queue(V);   // a growl of frustration
		break;
	case EEvent::GhostAppear:
		// Two voices a tritone apart, swelling out of nothing, and a cold breath under them.
		V.Tone = 1; V.Attack = 0.9f; V.Dur = 2.8f; V.Hold = 0.3f; V.Vib = 0.03f; V.VibHz = 4.0f; V.Wet = 0.9f;
		V.F0 = 415; V.F1 = 300; V.Amp = 0.04f; Queue(V);
		V.F0 = 587; V.F1 = 424; V.Amp = 0.022f; Queue(V);
		V.Tone = 0; V.Vib = 0; V.Noise = 1; V.Cut1 = 0.03f; V.Cut2 = 0.008f; V.Attack = 0.7f; V.Dur = 2.4f; V.Hold = 0.2f; V.Amp = 0.12f; V.Wet = 0.5f; Queue(V);
		break;
	case EEvent::GhostFlee:
		V.Tone = 1; V.F0 = 320; V.F1 = 1100; V.Attack = 0.04f; V.Dur = 0.8f; V.Vib = 0.04f; V.VibHz = 9.f; V.Amp = 0.04f; V.Wet = 0.85f; Queue(V);
		V.Tone = 0; V.Vib = 0; V.Noise = 1; V.Cut1 = 0.25f; V.Cut2 = 0.06f; V.Attack = 0.05f; V.Dur = 0.6f; V.Amp = 0.09f; V.Wet = 0.5f; Queue(V);
		break;
	case EEvent::LadderStep:
		if (S > 1.5f)
		{
			// a rope: a hand taking hold, the fibres creaking, the pulley answering above
			V.Noise = 1; V.Cut1 = 0.3f; V.Cut2 = 0.06f; V.Dur = 0.05f; V.Amp = 0.06f; Queue(V);
			V.Noise = 0; V.Tone = 0.5f; V.Saw = 0.9f; V.F0 = 170; V.FMid = 215; V.F1 = 160; V.Vib = 0.04f; V.VibHz = 24.f; V.Attack = 0.03f; V.Dur = 0.3f; V.Hold = 0.4f; V.Amp = 0.035f; Queue(V);
			V.Saw = 0; V.Tone = 1; V.Vib = 0; V.FMid = 0; V.F0 = 1150; V.F1 = 1320; V.Attack = 0.02f; V.Dur = 0.12f; V.Hold = 0.3f; V.Amp = 0.008f; V.Wet = 0.4f; V.Delay = 0.08f; Queue(V);
			break;
		}
		V.Tone = 1; V.F0 = 310; V.F1 = 240; V.Harm = 0.4f; V.Dur = 0.06f; V.Amp = 0.06f; Queue(V);
		V.Tone = 0; V.Noise = 1; V.Cut1 = 0.25f; V.Cut2 = 0.05f; V.Dur = 0.04f; V.Amp = 0.05f; Queue(V);
		break;
	case EEvent::DogPoof:
		V.Noise = 1; V.Cut1 = 0.15f; V.Cut2 = 0.03f; V.Attack = 0.03f; V.Dur = 0.25f; V.Amp = 0.07f * Near; Queue(V);
		break;
	default:
		break;
	}
}

// -------------------------------------------------------------------------------------------------
// Audio thread

float UHLAudioSynth::Noise()
{
	Rng ^= Rng << 13;
	Rng ^= Rng >> 17;
	Rng ^= Rng << 5;
	return (Rng & 0xffffff) / float(0x800000) - 1.f;
}

void UHLAudioSynth::StartVoice(const FVoiceSpec& Spec)
{
	int32 Slot = -1;
	double Oldest = -1;
	for (int32 I = 0; I < MaxVoices; ++I)
	{
		if (!Voices[I].bActive) { Slot = I; break; }
		if (Voices[I].T > Oldest) { Oldest = Voices[I].T; Slot = I; }
	}
	FVoice& V = Voices[Slot];
	V = FVoice();
	V.S = Spec;
	V.T = -Spec.Delay;
	V.bActive = true;
}

void UHLAudioSynth::PlayBeat()
{
	// A slow, warm round in C: C - G - A minor - F, one chord every eight beats. Soft pads and a bass note
	// under a music-box line that wanders the pentatonic scale, speaks for two phrases and rests for one.
	static const float Chords[4][3] = { { 130.81f, 164.81f, 196.00f }, { 123.47f, 146.83f, 196.00f }, { 110.00f, 130.81f, 164.81f }, { 87.31f, 130.81f, 174.61f } };
	static const float Bass[4] = { 65.41f, 49.00f, 55.00f, 43.65f };
	static const float Penta[8] = { 261.63f, 293.66f, 329.63f, 392.00f, 440.00f, 523.25f, 587.33f, 659.25f };
	static const int32 Home[4] = { 2, 3, 4, 5 };   // where the tune lands at the top of each bar: E, G, A, C
	const int32 Step = Beat % 8, Bar = (Beat / 8) % 4;
	Noise();
	const uint32 R = Rng >> 6;

	if (Step == 0)
	{
		for (int32 I = 0; I < 3; ++I)
		{
			FVoiceSpec Pad;
			Pad.Tone = 1; Pad.F0 = Pad.F1 = Chords[Bar][I] * (Warmth > 0.5f && I == 2 ? 2.f : 1.f);
			Pad.Harm = 0.12f; Pad.Attack = 1.5f; Pad.Dur = 5.6f; Pad.Hold = 0.25f; Pad.Amp = 0.017f; Pad.Vib = 0.002f; Pad.VibHz = 4.3f;
			Pad.Pan = (I - 1) * 0.45f; Pad.Wet = 0.6f; Pad.bMusicBus = true;
			StartVoice(Pad);
		}
		FVoiceSpec B;
		B.Tone = 1; B.F0 = B.F1 = Bass[Bar]; B.Harm = 0.2f; B.Attack = 0.06f; B.Dur = 3.6f; B.Amp = 0.045f; B.Wet = 0.25f; B.bMusicBus = true;
		StartVoice(B);
	}

	const bool bSpeaking = ((Beat / 32) % 3) != 2;
	const float Chance = Step == 0 ? 0.9f : (Step % 2 == 0 ? 0.62f : 0.2f);
	if (bSpeaking && (R & 1023) / 1023.f < Chance)
	{
		if (Step == 0) { MelodyIndex = Home[Bar] + ((R >> 10) & 1) * 2 - ((R >> 11) & 1) * 2; }
		else { MelodyIndex += (int32)((R >> 10) % 5) - 2; }
		MelodyIndex = FMath::Clamp(MelodyIndex, 0, 7);
		FVoiceSpec N;
		N.Tone = 1; N.F0 = N.F1 = Penta[MelodyIndex]; N.Harm = 0.3f; N.Attack = 0.005f; N.Dur = 2.6f; N.Amp = 0.03f;
		N.Pan = ((R >> 14) & 255) / 255.f * 0.7f - 0.35f; N.Wet = 0.7f; N.bMusicBus = true;
		StartVoice(N);
		N.Delay = 0.84f; N.Amp = 0.011f; N.Pan = -N.Pan;   // an echo across the wood
		StartVoice(N);
	}
	++Beat;
}

float UHLAudioSynth::Reverb(float In)
{
	float Sum = 0;
	for (int32 I = 0; I < 4; ++I)
	{
		TArray<float>& B = CombBuf[I];
		const float Out = B[CombPos[I]];
		CombLp[I] += 0.35f * (Out - CombLp[I]);
		B[CombPos[I]] = In + CombLp[I] * 0.84f;
		CombPos[I] = (CombPos[I] + 1) % B.Num();
		Sum += Out;
	}
	Sum *= 0.25f;
	for (int32 I = 0; I < 2; ++I)
	{
		TArray<float>& B = ApBuf[I];
		const float Buf = B[ApPos[I]];
		const float Out = -Sum + Buf;
		B[ApPos[I]] = Sum + Buf * 0.5f;
		ApPos[I] = (ApPos[I] + 1) % B.Num();
		Sum = Out;
	}
	return Sum;
}

int32 UHLAudioSynth::OnGenerateAudio(float* OutAudio, int32 NumSamples)
{
	if (bOffline && !bInOfflineCall)
	{
		FMemory::Memzero(OutAudio, NumSamples * sizeof(float));   // the device gets silence; RenderOffline does the work
		return NumSamples;
	}
	FCommand Cmd;
	while (Commands.Dequeue(Cmd)) { StartVoice(Cmd.Spec); }

	const int32 Frames = NumSamples / 2;
	const float Dt = 1.f / Rate;
	const float Smooth = 1.f - FMath::Exp(-Dt * 3.f);
	const float TRain = TargetRain.load(), TWind = TargetWind.load(), TMusic = TargetMusic.load(), TSfx = TargetSfx.load(), TWarm = TargetWarmth.load();

	for (int32 F = 0; F < Frames; ++F)
	{
		Rain += (TRain - Rain) * Smooth;
		Wind += (TWind - Wind) * Smooth;
		Music += (TMusic - Music) * Smooth;
		Sfx += (TSfx - Sfx) * Smooth;
		Warmth += (TWarm - Warmth) * Smooth;

		float L = 0, R = 0, Wet = 0;

		// Rain bed: two decorrelated noise streams, a soft low roar plus hiss.
		if (Rain > 0.001f)
		{
			const float NL = Noise(), NR = Noise();
			RainLpL += 0.22f * (NL - RainLpL);
			RainLpR += 0.22f * (NR - RainLpR);
			RainHpL += 0.02f * (RainLpL - RainHpL);
			RainHpR += 0.02f * (RainLpR - RainHpR);
			RainLow += 0.004f * ((NL + NR) * 0.5f - RainLow);
			const float G = 0.075f * FMath::Min(Rain, 1.6f) * (1.f - 0.5f * Warmth);
			L += ((RainLpL - RainHpL) + RainLow * 2.5f) * G;
			R += ((RainLpR - RainHpR) + RainLow * 2.5f) * G;

			// Drips on leaves.
			DripClock -= Dt;
			if (DripClock <= 0)
			{
				DripClock = (0.02 + ((Rng >> 9) & 1023) / 1023.0 * 0.12) / FMath::Max(0.2f, Rain);
				FVoiceSpec D;
				D.Noise = 1; D.Cut1 = 0.55f; D.Cut2 = 0.22f; D.Dur = 0.014f; D.Amp = 0.035f + 0.03f * FMath::Abs(Noise()); D.Pan = Noise();
				D.Wet = 0.1f;
				StartVoice(D);
			}
		}

		// Wind: slow, low gusts.
		if (Wind > 0.001f)
		{
			WindPhase += Dt * 0.13;
			const float Gust = 0.55f + 0.45f * FMath::Sin((float)(WindPhase * 2.0 * PI)) * FMath::Sin((float)(WindPhase * 0.37 * 2.0 * PI + 1.0));
			WindLp += 0.006f * (Noise() - WindLp);
			WindLp2 += 0.02f * (WindLp - WindLp2);
			const float W = WindLp2 * 1.6f * Wind * Gust;
			L += W;
			R += W * 0.85f;
		}

		// Score: a low drone and sparse notes.
		if (Music > 0.001f)
		{
			const float Freq[3] = { 55.f, 82.41f, Warmth > 0.5f ? 138.59f : 130.81f };
			float Drone = 0;
			for (int32 I = 0; I < 3; ++I)
			{
				DronePhase[I] += Freq[I] * Dt;
				if (DronePhase[I] > 1.0) { DronePhase[I] -= 1.0; }
				const float Swell = 0.6f + 0.4f * FMath::Sin((float)(MusicClock * (0.05 + I * 0.031) * 2.0 * PI + I));
				Drone += FMath::Sin((float)(DronePhase[I] * 2.0 * PI)) * Swell * (I == 2 ? 0.25f : 0.5f);
			}
			Drone *= 0.016f * Music;
			L += Drone;
			R += Drone;
			Wet += Drone * 0.4f;
			MusicClock += Dt;
			if (MusicClock >= NextBeat)
			{
				NextBeat += 0.56;
				PlayBeat();
			}
		}

		// Voices
		for (int32 I = 0; I < MaxVoices; ++I)
		{
			FVoice& V = Voices[I];
			if (!V.bActive) { continue; }
			V.T += Dt;
			if (V.T < 0) { continue; }
			const FVoiceSpec& S = V.S;
			if (V.T > S.Dur + S.Attack) { V.bActive = false; continue; }
			const float T = (float)V.T;
			const float After = T - S.Attack, Held = S.Hold * S.Dur;
			const float Env = T < S.Attack ? T / S.Attack : (After < Held ? 1.f : FMath::Exp(-(After - Held) * 6.9f / FMath::Max(0.01f, S.Dur - Held)));
			float Sample = 0;
			if (S.Tone > 0)
			{
				const float K = FMath::Clamp(T / S.Dur, 0.f, 1.f);
				float Hz;
				if (S.FMid > 0)
				{
					Hz = K < S.KMid ? S.F0 * FMath::Pow(S.FMid / FMath::Max(1.f, S.F0), K / S.KMid)
					                : S.FMid * FMath::Pow(FMath::Max(1.f, S.F1) / S.FMid, (K - S.KMid) / (1.f - S.KMid));
				}
				else { Hz = S.F0 * FMath::Pow(FMath::Max(1.f, S.F1) / FMath::Max(1.f, S.F0), K); }
				if (S.Vib > 0) { Hz *= 1.f + S.Vib * FMath::Sin(T * S.VibHz * 2.f * PI); }
				V.Phase += Hz * Dt;
				if (V.Phase > 1.0) { V.Phase -= 1.0; }
				const float P = (float)(V.Phase * 2.0 * PI);
				Sample += S.Tone * (FMath::Sin(P) + S.Harm * FMath::Sin(P * 2.f) * FMath::Exp(-T * 3.f));
				if (S.Saw > 0) { Sample += S.Tone * S.Saw * (0.5f * FMath::Sin(P * 2.f) + 0.33f * FMath::Sin(P * 3.f) + 0.25f * FMath::Sin(P * 4.f) + 0.2f * FMath::Sin(P * 5.f)); }
			}
			if (S.Noise > 0)
			{
				V.Lp1 += S.Cut1 * (Noise() - V.Lp1);
				V.Lp2 += S.Cut2 * (V.Lp1 - V.Lp2);
				Sample += S.Noise * (V.Lp1 - V.Lp2) * 2.f;
			}
			Sample *= Env * S.Amp * (S.bMusicBus ? Music : Sfx);
			const float PanR = 0.5f + 0.5f * S.Pan;
			L += Sample * FMath::Sqrt(1.f - PanR);
			R += Sample * FMath::Sqrt(PanR);
			Wet += Sample * S.Wet;
		}

		const float Verb = Reverb(Wet);
		L += Verb * 0.55f;
		R += Verb * 0.55f;
		// gentle soft clip
		OutAudio[F * 2 + 0] = FMath::Clamp(L / (1.f + FMath::Abs(L) * 0.5f), -1.f, 1.f);
		OutAudio[F * 2 + 1] = FMath::Clamp(R / (1.f + FMath::Abs(R) * 0.5f), -1.f, 1.f);
	}
	return NumSamples;
}
