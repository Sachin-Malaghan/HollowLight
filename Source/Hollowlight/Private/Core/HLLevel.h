// EMBERHOME core: level definitions (data only). (CLAUDE.md: Core / levels)
#pragma once

#include "HLTypes.h"

#include <string>
#include <vector>

namespace HL
{
	// Solid from Top down to the bottom of the world. bStep marks the thin stair-steps a slope is built
	// from: they collide like any ground but are drawn as one smooth hillside (see FSlopeDef).
	// Slide != 0 marks scree: too steep and loose to stand on, the child slides down it that way (+1 right, -1 left).
	struct FGroundDef { double X0, X1, Top; bool bStep = false; int Slide = 0; };
	struct FBlockDef { double X0, Y0, X1, Y1; };               // free-standing solid (stone, stump, overhang)
	struct FCrateDef { double X; double Bottom; };             // X = left edge
	struct FTrapDef { double X; };                             // centre; rests on the surface below it
	struct FLogDef { double X, PivotY, Rope, Amp, Period, Phase; };
	// Moving bough: its top-centre travels A <-> B with an eased cosine over Period seconds.
	struct FPlatformDef { double AX, AY, BX, BY, Width, Period, Phase; int Style = 0; };   // Style 1: a plank of a rope bridge
	struct FCrumbleDef { double X0, X1, Top; bool bPlank = false; };                // rotten branch: gives way shortly after you stand on it
	struct FWaterDef { double X0, X1, Surface; };              // deadly to the child; crates float

	// --- 2.0: terrain, things to operate, the dog -------------------------------------------------
	struct FSlopeDef { double X0, Y0, X1, Y1; bool bScree = false; };   // drawn hillside; collision is the bStep grounds under it
	struct FLadderDef { double X, Top, Bottom; bool bRope = false; };   // bRope: a rope hung from a pulley, climbed the same way              // hold jump to climb, down to descend; Top is a surface
	// A door: solid while shut, slides up when open. With bBridge it is a drawbridge deck instead:
	// raised (and not solid) until opened, then it lowers and can be walked on.
	struct FGateDef { double X0, Y0, X1, Y1; bool bStartOpen = false; bool bBridge = false; };
	struct FLeverDef { double X; int Gate; double Y = kGroundY; };                  // ACT (or the dog) throws it: latches the gate open / shut
	struct FPlateDef { double X0, X1; int Gate; double Y = kGroundY; };             // gate is open while the child, a crate or the dog stands on it
	enum class EItem : uint8_t { Handle, Crowbar };
	struct FItemDef { double X; EItem Kind; double Y = kGroundY; };                 // a tool lying on the ground: ACT picks it up
	struct FSocketDef { double X; EItem Kind; int Gate; double Y = kGroundY; };     // ACT here with the right tool: opens the gate for good
	// When the child whistles (ACT with nothing else in reach) inside [X0, X1], the dog goes and throws
	// the lever - by a way only it can fit through.
	struct FDogTaskDef { double X0, X1; int Lever; };
	// If the child dithers inside [X0, X1] while gate UntilGate is still shut, the dog runs to PointX and
	// barks at it: a nudge toward the next step, never the whole answer.
	struct FHintDef { double X0, X1, PointX; int UntilGate; };

	// --- Chapter two: machines, fire, rising water, a hunter ------------------------------------------
	// A deadly thing on a clock. None of them is solid; touching one kills.
	//   Crusher: the box is the raised head; it slams down by Travel and climbs back, once a Period.
	//   Saw:     the box is the blade at one end of its rail; it slides Travel along x and back.
	//   Fire:    the box is the flame; it burns for Duty of each Period (Period 0: always).
	enum class EHazard : uint8_t { Crusher, Saw, Fire };
	struct FHazardDef { EHazard Kind; double X0, Y0, X1, Y1; double Travel = 0; double Period = 0; double Phase = 0; double Duty = 1; };
	// Water that starts rising (from StartY to EndY, at Speed) once the child passes TriggerX. Standing
	// more than 10 below its surface between X0 and X1 drowns. It drains again when the child respawns.
	struct FFloodDef { double X0, X1, StartY, EndY, Speed, TriggerX; };
	// A wolf: when the child passes TriggerX it bursts out at StartX and runs the child down at Speed. It
	// gives up at EndX - put something there it cannot follow up (a rope, a ledge).
	struct FChaserDef { double TriggerX, StartX, EndX; double Speed = 240.0; };
	// Posts and ropes of a hanging bridge (drawing only: the planks are platforms and crumbles).
	struct FBridgeDef { double X0, X1, Y; };

	// An ember: an optional glowing thing to collect, three to a level, each a little out of the way.
	// It is taken when it comes within 12 of the child's body.
	struct FEmberDef { double X, Y; };

	// A line of script shown at the top right of the screen while the child is inside [X0, X1] (and gate
	// UntilGate, if given, is still shut): it says what the problem is, not how every step goes. Use \n
	// for a second line. Button words: JUMP, SLIDE, WHISTLE, TAKE, USE, PULL.
	struct FNoteDef { double X0, X1; std::string Text; int UntilGate = -1; };

	// One step of the solution the autopilot follows on puzzle levels (and in the attract mode). It is
	// what proves a level can be solved; without a script the autopilot just heads for the lamp post.
	enum class EStepKind : uint8_t { Go, Act, Wait, WaitGate, WaitDogStay, Climb, CallDog };
	// Go: V = x (and Y = the floor it is on, when that matters)   Wait: V = seconds   WaitGate: V = gate index
	// Climb: up the ladder the child is standing at   CallDog: whistle the dog back to heel if it is staying
	struct FSolveStep { EStepKind Kind; double V = 0; double Y = -1.0e9; };

	enum class ESetting : uint8_t { Forest, Warehouse, Railway, Station, Mountain };

	// Look of a level. Everything stays monochrome: these only shift greys, density and weather.
	struct FTheme
	{
		double Brightness = 1.0;     // multiplies every grey of the sky and tree layers
		double Fog = 1.0;            // fog band strength
		double Rain = 1.0;           // rain density (1 = ~170 streaks)
		double RainSlant = 0.28;     // horizontal drift per unit fall
		double Darkness = 0.55;      // lantern overlay darkness away from the child
		double LightRadius = 1.0;    // lantern reach
		double Shafts = 1.0;         // light shaft strength
		double Lightning = 0.0;      // chance of a flash per second
		double Wind = 0.0;           // extra scarf flutter and rain slant
		double Dawn = 0.0;           // 0..1 how far the sky has warmed at the goal (last level)
		double ForegroundDensity = 1.0;
		ESetting Setting = ESetting::Forest;   // what stands behind the play layer
		uint32_t Seed = 1;
	};

	struct FLevelDef
	{
		std::string Name;
		std::string Subtitle;
		double StartX = 60;
		double GoalX = 4700;
		double MinX = -800, MaxX = 5500;
		std::vector<FGroundDef> Ground;
		std::vector<FBlockDef> Blocks;
		std::vector<FCrateDef> Crates;
		std::vector<FTrapDef> Traps;
		std::vector<FLogDef> Logs;
		std::vector<FPlatformDef> Platforms;
		std::vector<FCrumbleDef> Crumbles;
		std::vector<FWaterDef> Water;
		std::vector<double> Checkpoints;
		std::vector<FSlopeDef> Slopes;
		std::vector<FLadderDef> Ladders;
		std::vector<FGateDef> Gates;
		std::vector<FLeverDef> Levers;
		std::vector<FPlateDef> Plates;
		std::vector<FItemDef> Items;
		std::vector<FSocketDef> Sockets;
		std::vector<FDogTaskDef> DogTasks;
		std::vector<FHintDef> Hints;
		std::vector<FSolveStep> Solution;
		bool bDog = false;           // the dog comes along on this level
		int Danger = 1;              // 1..5, how hard the level is: shown to the player as flames
		double CrumbleTime = 0.55;   // seconds a rotten branch or plank holds
		double GhostWait = kGhostWait;   // seconds of lingering before the ghost comes
		double Par = 0;              // seconds: finish under this for the PAR medal
		bool bGhost = false;         // linger here and something comes for the light; the dog can see it off
		std::vector<FNoteDef> Notes;
		std::vector<FEmberDef> Embers;
		std::vector<FHazardDef> Hazards;
		std::vector<FFloodDef> Floods;
		std::vector<FChaserDef> Chasers;
		std::vector<FBridgeDef> Bridges;
		FTheme Theme;
	};

	// The levels, in play order.
	const std::vector<FLevelDef>& GetLevels();
}
