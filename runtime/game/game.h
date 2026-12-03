#ifndef GAME_H
#define GAME_H

#include <stdbool.h>

/* Registers all game components. Returns false with an error message on failure. */
bool game_register_components(void);

/* Registers the components the GDScript translator wrote (gen/translated.c). */
bool gen_register_components(void);

#endif
