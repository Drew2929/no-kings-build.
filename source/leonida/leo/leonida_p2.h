/* Shared between the Leonida Unleashed menu (Cheat Menu mod), the mod SDK host and the
   second-player script (second_player.asi). One small block of named shared memory in the
   game's process: the menu asks (wanted), the script answers (state, beat), the host reads both
   to keep controller 2 away from the game while the second player has it. 2026-12-15. */
#ifndef LEONIDA_P2_H
#define LEONIDA_P2_H
#include <stdint.h>

#define LEONIDA_P2_MAP_NAME L"Local\\LeonidaUnleashed.SecondPlayer.v1"
#define LEONIDA_P2_MAGIC 0x3250554Cu /* "LUP2" */

enum leonida_p2_state {
    LEONIDA_P2_OFF = 0,          /* not asked for */
    LEONIDA_P2_ACTIVE = 1,       /* controller 2 drives the second character */
    LEONIDA_P2_NO_CHARACTER = 2, /* asked for, but the game has no second character ped right now */
    LEONIDA_P2_NO_PLAYER = 3,    /* asked for, but there is no player ped yet (menus, loading) */
    LEONIDA_P2_NO_PAD = 4,       /* asked for and the character is ready, but controller 2 is not connected */
    LEONIDA_P2_NO_NATIVES = 5,   /* the script hook did not bind the game functions the script needs */
    LEONIDA_P2_SPAWNING = 6,     /* asked for; the character is being made */
};

enum leonida_p2_character {
    LEONIDA_P2_LUCIA = 0,
    LEONIDA_P2_JASON = 1,
    LEONIDA_P2_NEARBY = 2, /* a copy of a random person standing near player 1 */
    LEONIDA_P2_CHARACTER_COUNT = 3,
};

typedef struct leonida_p2_shared {
    uint32_t magic;            /* LEONIDA_P2_MAGIC once any side has set the block up */
    uint32_t version;          /* 1 */
    volatile int32_t wanted;   /* menu: 1 = second player asked for */
    volatile int32_t state;    /* script: leonida_p2_state */
    volatile uint32_t beat;    /* script: goes up every frame it runs (the menu sees the script is alive) */
    volatile float distance;   /* script: metres between the two characters */
    volatile int32_t in_vehicle; /* script: the second character sits in a vehicle */
    volatile int32_t character;  /* menu: who player 2 plays: leonida_p2_character */
    uint32_t reserved[8];
} leonida_p2_shared;

#endif
