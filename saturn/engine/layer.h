/* What the 32X draws and no sprite can: the dots of pictures that fall apart, and the picture behind the round opening at the end of a
   stage. It has a VDP2 layer of its own, and the second SH-2 does all the work. Shown two passes later, like the sprites. */
#include <stdint.h>
struct picture { const volatile uint8_t *texels; int16_t x, y; uint16_t width, wide, high; };    /* wide: bytes for each line */
void layer_start(void);
void layer_show(void);                      /* once a pass, in vertical blank: shows the last work and hands over what was asked for since */
void layer_move(int x, int y);              /* the camera moves */
void layer_scatter(const struct picture *p, int first, int lines, int x, int y, int flags, int fall);     /* lines of a picture become dots */
void layer_open(int radius, const struct picture *half, const struct picture *sign);                       /* for this pass */
