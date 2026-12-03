/* What the Xbox system layer (xbox_system.c) needs from the graphics layer (xbox_gl.c),
 * which also implements the rr_gfx_* functions of rr_platform.h. */
#ifndef XBOX_GFX_H
#define XBOX_GFX_H

#include <stdbool.h>

bool xbox_gfx_init(void);
void xbox_gfx_shutdown(void);

/* In xbox_system.c: a frame is through, the pads are read again for the next one. */
void xbox_frame_done(void);

#endif
