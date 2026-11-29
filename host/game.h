// Addresses and field offsets of the Japanese TH075 v1.11 executable.
//
// Every value comes from the byte-exact reconstruction
// (github.com/N0zoM1z0/th075); the source file that documents it is noted.
// Accessors read the live game image directly, so they are only valid inside
// the frame hook of the process that runs the game.
#pragma once
#include <stdint.h>

#define RD8(a) (*(volatile int8_t *)(uintptr_t)(a))
#define RDU8(a) (*(volatile uint8_t *)(uintptr_t)(a))
#define RD16(a) (*(volatile int16_t *)(uintptr_t)(a))
#define RD32(a) (*(volatile int32_t *)(uintptr_t)(a))
#define RDU32(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define RDF(a) (*(volatile float *)(uintptr_t)(a))

// ---- Globals (src/config/ConfigLoadF194.cpp, src/engine/GameSharedState.hpp)
#define G_COMBAT_MODE 0x006714B4u      // CombatMode below
#define G_DIFFICULTY 0x006714D0u       // 0 Easy .. 3 Lunatic (config.ini byte 86)
#define G_REPLAY_MODE 0x0066C238u      // 1 Recording, 2 Playback, 3/4 dialogue
#define G_FIGHTERS 0x00671418u         // Fighter* [2]
#define G_PLAYER_ID 0x006714C8u        // signed char [2], character ids below
#define G_SPELL_FIRST 0x00671610u      // signed char [2], first spell-card set choice
#define G_SPELL_SECOND 0x006714CCu     // signed char [2], second spell-card set choice
#define G_STAGE 0x0067161Eu            // Arcade/Story stage counter
#define G_STAGE_SELECTION 0x0067161Du  // background/arena id
#define G_ARCADE_STAGES 0x0067161Fu    // number of Arcade matches in this run

enum { MODE_DUEL_CPU = 1, MODE_DUEL_HUMAN = 2, MODE_STORY = 3, MODE_ARCADE = 4, MODE_PRACTICE = 5 };

// Character ids (src/battle/BattleCharacterLoadBossF407.cpp).
enum {
    CH_REIMU, CH_MARISA, CH_SAKUYA, CH_ALICE, CH_PATCHOULI, CH_YOUMU,
    CH_REMILIA, CH_YUYUKO, CH_YUKARI, CH_SUIKA, CH_MEILING, CH_COUNT
};

// ---- WinMain loop locals (src/platform/WinMainF1171.cpp, unoptimized frame)
#define WINMAIN_SCENE_STATE (-0x3c)    // unsigned short activeSceneState
#define WINMAIN_SCENE_OWNER (-0x184)   // SceneBase* currentSceneOwner
enum {
    SCENE_BATTLE = 0, SCENE_LOAD_BATTLE = 1, SCENE_TITLE = 2, SCENE_CHARACTER_SELECT = 3, SCENE_LOGO = 4,
    SCENE_REPLAY_BROWSER = 5, SCENE_BATTLE_RESULT = 6, SCENE_REPLAY_NAME_ENTRY = 7, SCENE_BATTLE_ENDING = 8,
    SCENE_OPTIONS = 9, SCENE_SCORE_NAME_ENTRY = 10, SCENE_CREDITS = 11,
};

// ---- Scenes
#define TITLE_MENU_INDEX 0x38          // src/ui/TitleScene.hpp; 1 Arcade, 3 VS COM
#define SELECT_PLAYER_STATE 0x96       // src/ui/CharacterSelectScene.hpp, signed char [2]
#define SELECT_CHOSEN 0xE0             // signed char [2]
#define SELECT_OPTIONS_OPEN 0xEA       // signed char [2]; Story: the start-stage subselection
#define SELECT_OPTIONS_CURSOR 0xEC     // signed char [2]; Story: start stage - 1
#define G_STORY_CHOICE 0x00671620u     // signed char: Story start stage chosen at select
#define G_STORY_STOCK 0x00671622u      // signed char: Story stock; refills P1's rounds when they run out
#define G_STORY_CONTINUES 0x00671623u  // signed char: continues left
// GameProgress (src/engine/GameProgress.hpp): characters[15].difficulties[4];
// highestStoryStage limits the Story start-stage selection.
#define G_PROGRESS 0x006718F8u
static inline uint32_t progress_highest_story_stage(int character, int difficulty) {
    return G_PROGRESS + character * 0x17F0 + difficulty * 0x5FC + 0x556;
}
#define BATTLE_PHASE_FRAMES 0x0C       // src/battle/BattleScene.hpp
#define BATTLE_PHASE 0x18              // signed char, BattlePhase below
#define BATTLE_FIGHTERS 0x44
#define BATTLE_PAUSE_MENU_OPEN 0xA0       // unsigned char
#define BATTLE_PAUSE_MENU_ROW 0x118       // signed char; after a VS match: 1 leave, 2 save replay

enum {  // src/battle/BattlePhase.hpp
    PHASE_ROUND_INTRO = 0, PHASE_FIGHTING = 1, PHASE_VS_ROUND_KO = 2, PHASE_VS_MATCH_KO = 3,
    PHASE_VS_ROUND_RECOVERY = 4, PHASE_VICTORY_QUOTE = 5, PHASE_LEAVE_BATTLE = 6, PHASE_STORY_DIALOGUE = 7,
    PHASE_STORY_ROUND_RECOVERY = 9,
    PHASE_STORY_CONTINUE_PROMPT = 12,
};

// ---- Actor (src/battle/Actor.hpp); shared by fighters and their objects
#define A_X 0x44
#define A_Y 0x48
#define A_VX 0x50                      // facing-relative: x += facing * vx
#define A_VY 0x54
#define A_ACTION 0x60                  // short action/state id
#define A_ANIM_STAGE 0x62
#define A_ANIM_FRAME 0x64
#define A_FACING 0x66                  // signed char, +1 right
#define A_FRAME_INFO 0x74              // FighterFrameInfo*
#define A_COLLISION 0x7C               // int collisionResult: 1 Hit, 2 Blocked, 7 ConditionalHit (src/battle/Actor.hpp)
#define A_HITS_LEFT 0x80               // short remainingHits
#define A_HITSTOP 0x82
#define A_HIT_INVULN 0x84
#define A_THROW_INVULN 0x86
#define A_GRAZE 0x88
#define A_SAVED_COLLISION 0xA8         // collisionResult as of the last collision pass; an actor hits only while it is 0

// ---- Fighter (src/battle/Fighter.hpp)
#define F_PLAYER_SIDE 0x2CC
#define F_CPU 0x2CD
#define F_OPPONENT 0x2E8
#define F_OWNED_OBJECTS 0x2EC          // EffectManagerLifetimeF161*
#define F_HEALTH 0x324                 // short, 10000 max
#define F_RECOVERABLE 0x326
#define F_BOMBS 0x366                  // signed char, Spirit Strike stock
#define F_SPELL_POWER 0x36C            // float, 100 per stock
#define F_SPELL_EXPIRED 0x39C
#define F_ROUNDS 0x39D                 // signed char, rounds left; 0 = match lost
#define F_SPELL_TIMER 0x3A0            // short, positive while a spell card is declared
#define F_SPIRIT 0x3B0                 // short, guarding drains it, 0 = guard crush
#define F_SPIRIT_COOLDOWN 0x3B6
#define F_FREEZE_TIMER 0x3B8           // pauses the other fighter
#define F_GUARD_COOLDOWN 0x3BC
#define F_COMBO_RATE 0x3C0             // float
#define F_COMBO_COUNT 0x3C4
#define F_COMBO_DAMAGE 0x3C6
#define F_FLASH 0x3C8                  // hit-reaction gauge
#define F_OUTCOME 0x3CE                // nonzero on the side that lost the round
#define F_AI_COMMAND 0x511             // command parsed from inputs (human) or chosen (CPU)

// ---- FighterFrameInfo (src/battle/Actor.hpp)
#define FI_DAMAGE 0x10
#define FI_GUARD_DAMAGE 0x18
#define FI_FLAGS 0x3C                  // FrameFlags (src/battle/FighterFrameFlags.hpp)
#define FI_ATTACK_FLAGS 0x40           // AttackFlags
#define FI_BODY_BOX 0x44               // RECT
#define FI_HURT_BOXES 0x54             // VC7.1 std::vector<RECT>
#define FI_HIT_BOXES 0x64

// VC7.1 std::vector: allocator word, then first/last/end pointers.
#define VEC_FIRST 4
#define VEC_LAST 8
// VC7.1 std::deque (20 bytes): allocator word, map, map size, offset, size.
// Pointer elements are stored four per block.
#define DEQ_MAP 4
#define DEQ_MAPSIZE 8
#define DEQ_OFF 12
#define DEQ_SIZE 16
#define OBJECT_LISTS 0x04              // EffectManagerLifetimeF161: fighter_, then 4 deques

static inline uint32_t fighter(int side) { return RDU32(G_FIGHTERS + 4 * side); }
