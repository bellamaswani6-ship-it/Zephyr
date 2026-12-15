#ifndef ILI9341_H
#define ILI9341_H

#include <stdbool.h>
#include <stdint.h>
#include "temp_logic.h"

#define ILI9341_WIDTH  240U
#define ILI9341_HEIGHT 320U
#define ILI9341_BLACK  0x0000U
#define ILI9341_WHITE  0xFFFFU
#define ILI9341_RED    0xF800U
#define ILI9341_GREEN  0x07E0U
#define ILI9341_BLUE   0x001FU
#define ILI9341_CYAN   0x07FFU
#define ILI9341_YELLOW 0xFFE0U

/* The LCD shows only: NORMAL or DANGER, and the temperature. */
struct ili9341_dash {
	int32_t temp_centi_c;
	enum temp_level level;  /* NORMAL / WARNING / DANGER */
};

int ili9341_init(void);
int ili9341_clear(uint16_t color);
int ili9341_draw_dashboard(const struct ili9341_dash *d);

#endif
