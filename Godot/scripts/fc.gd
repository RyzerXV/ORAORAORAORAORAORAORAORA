class_name Fc
## Constants shared with the C++ core (Source/IronClash/Core/FightTypes.h). Keep the order in sync.

enum Ev { NONE, MOVE_START, WHOOSH, HIT, HEAVY_HIT, COUNTER, CRITICAL, PUNISH, BLOCK, PERFECT_BLOCK, THROW_CONNECT, THROW_ESCAPE,
	PARRY, ARMOR, KNOCKDOWN, LAND, JUMP, DASH, WALL_HIT, PROJECTILE, PROJECTILE_END, ULT_START, RAGE_START, ULT_READY,
	ROUND_CALL, FIGHT, KO, PERFECT, TIME_UP, DRAW, ROUND_WON, MATCH_WON, NO_ENERGY }
enum Phase { INTRO, ROUND_CALL, FIGHT, ROUND_OVER, WIN_POSE, MATCH_OVER }
enum Sfx { WHOOSH, HIT_LIGHT, HIT_HEAVY, BLOCK, PERFECT_BLOCK, PARRY, THROW, LAND, SPECIAL, PROJECTILE, ULT_START, RAGE, KO, SMASH, UI_MOVE, UI_ACCEPT, UI_BACK, GONG }
enum Track { NONE, MENU, FIGHT, BOSS }
enum Kind { NORMAL, SPECIAL, ULTIMATE, THROW }

## Button bits, in the order of fc::Btn. PAUSE only exists in the menus.
enum Btn { UP, DOWN, LEFT, RIGHT, LP, HP, LK, HK, BLOCK, GRAB, SIDE_IN, SIDE_OUT, DASH, SPECIAL, ULT, PAUSE }
const NUM_ACTIONS := 16
const FIGHT_MASK := 0x7FFF

const NUM_STAGES := 5
const FPS := 60

## Impact colour per fc::Fx element.
const ELEMENTS: Array[Color] = [Color("ffd27a"), Color("7fc4ff"), Color("ff2e63"), Color("ffb02e"), Color("9a4dff"), Color("ff6a1a"), Color("9fefff"), Color("ff3a4c"), Color("39ff88")]
