#include "ili9341.h"

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/drivers/gpio.h>
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Bus = Zephyr SPI API (SPI1, CS on PA4 handled by the SPI driver through
 * cs-gpios) + Zephyr GPIO API for DC and RESET. Pins come from app.overlay. */
#define LCD_NODE DT_NODELABEL(app_ili9341_lcd)

static const struct spi_dt_spec lcd_spi =
	SPI_DT_SPEC_GET(LCD_NODE, SPI_OP_MODE_MASTER | SPI_WORD_SET(8) | SPI_TRANSFER_MSB);
static const struct gpio_dt_spec lcd_dc  = GPIO_DT_SPEC_GET(LCD_NODE, dc_gpios);
static const struct gpio_dt_spec lcd_rst = GPIO_DT_SPEC_GET(LCD_NODE, reset_gpios);

/* Dashboard cache: draw the fixed layout once, then update only changed fields. */
static bool dashboard_initialized;
static bool dashboard_temp_valid;
static bool dashboard_level_valid;
static int32_t dashboard_last_temp;
static enum temp_level dashboard_last_level;

#define CMD_SWRESET 0x01U
#define CMD_SLPOUT  0x11U
#define CMD_DISPON  0x29U
#define CMD_CASET   0x2AU
#define CMD_PASET   0x2BU
#define CMD_RAMWR   0x2CU
#define CMD_MADCTL  0x36U
#define CMD_PIXFMT  0x3AU

static int lcd_write(bool data_mode, const uint8_t *data, size_t len)
{
	if (len == 0U) {
		return 0;
	}
	int r = gpio_pin_set_dt(&lcd_dc, data_mode ? 1 : 0);

	if (r < 0) {
		return r;
	}
	struct spi_buf buf = { .buf = (void *)data, .len = len };
	struct spi_buf_set set = { .buffers = &buf, .count = 1U };

	return spi_write_dt(&lcd_spi, &set);
}

static int lcd_cmd(uint8_t cmd) { return lcd_write(false, &cmd, 1U); }
static int lcd_data(const uint8_t *data, size_t len) { return lcd_write(true, data, len); }
static int lcd_data8(uint8_t v) { return lcd_data(&v, 1U); }

static int lcd_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    uint8_t b[4]; int r;
    r = lcd_cmd(CMD_CASET); if (r < 0) return r;
    b[0]=(uint8_t)(x0>>8); b[1]=(uint8_t)x0; b[2]=(uint8_t)(x1>>8); b[3]=(uint8_t)x1;
    r=lcd_data(b,4U); if(r<0)return r;
    r=lcd_cmd(CMD_PASET); if(r<0)return r;
    b[0]=(uint8_t)(y0>>8); b[1]=(uint8_t)y0; b[2]=(uint8_t)(y1>>8); b[3]=(uint8_t)y1;
    r=lcd_data(b,4U); if(r<0)return r;
    return lcd_cmd(CMD_RAMWR);
}

static int lcd_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
    uint8_t line[ILI9341_WIDTH * 2U];
    if (x >= ILI9341_WIDTH || y >= ILI9341_HEIGHT || w == 0U || h == 0U) return -EINVAL;
    if ((uint32_t)x + w > ILI9341_WIDTH) w = ILI9341_WIDTH - x;
    if ((uint32_t)y + h > ILI9341_HEIGHT) h = ILI9341_HEIGHT - y;
    for (uint16_t i=0; i<w; ++i) { line[2U*i]=(uint8_t)(color>>8); line[2U*i+1U]=(uint8_t)color; }
    int r=lcd_set_window(x,y,(uint16_t)(x+w-1U),(uint16_t)(y+h-1U)); if(r<0)return r;
    for (uint16_t row=0; row<h; ++row) { r=lcd_data(line,(size_t)w*2U); if(r<0)return r; }
    return 0;
}

/* Compact 5x7 font. Each byte represents one vertical column, LSB is top pixel. */
static const uint8_t *glyph(char c)
{
    static const uint8_t blank[5]={0,0,0,0,0};
    static const uint8_t digits[10][5]={
        {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00},
        {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31},
        {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39},
        {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
        {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E}
    };
    static const uint8_t A[5]={0x7E,0x11,0x11,0x11,0x7E};
    static const uint8_t B[5]={0x7F,0x49,0x49,0x49,0x36};
    static const uint8_t C[5]={0x3E,0x41,0x41,0x41,0x22};
    static const uint8_t D[5]={0x7F,0x41,0x41,0x22,0x1C};
    static const uint8_t E[5]={0x7F,0x49,0x49,0x49,0x41};
    static const uint8_t F[5]={0x7F,0x09,0x09,0x09,0x01};
    static const uint8_t G[5]={0x3E,0x41,0x49,0x49,0x7A};
    static const uint8_t H[5]={0x7F,0x08,0x08,0x08,0x7F};
    static const uint8_t I[5]={0x00,0x41,0x7F,0x41,0x00};
    static const uint8_t L[5]={0x7F,0x40,0x40,0x40,0x40};
    static const uint8_t M[5]={0x7F,0x02,0x0C,0x02,0x7F};
    static const uint8_t N[5]={0x7F,0x04,0x08,0x10,0x7F};
    static const uint8_t O[5]={0x3E,0x41,0x41,0x41,0x3E};
    static const uint8_t P[5]={0x7F,0x09,0x09,0x09,0x06};
    static const uint8_t R[5]={0x7F,0x09,0x19,0x29,0x46};
    static const uint8_t S[5]={0x46,0x49,0x49,0x49,0x31};
    static const uint8_t T[5]={0x01,0x01,0x7F,0x01,0x01};
    static const uint8_t U[5]={0x3F,0x40,0x40,0x40,0x3F};
    static const uint8_t V[5]={0x1F,0x20,0x40,0x20,0x1F};
    static const uint8_t W[5]={0x3F,0x40,0x38,0x40,0x3F};
    static const uint8_t Y[5]={0x07,0x08,0x70,0x08,0x07};
    static const uint8_t Z[5]={0x61,0x51,0x49,0x45,0x43};
    static const uint8_t colon[5]={0,0x36,0x36,0,0};
    static const uint8_t dot[5]={0,0x60,0x60,0,0};
    static const uint8_t dash[5]={0x08,0x08,0x08,0x08,0x08};
    static const uint8_t J[5]={0x20,0x40,0x41,0x3F,0x01};
    static const uint8_t K[5]={0x7F,0x08,0x14,0x22,0x41};
    static const uint8_t Q[5]={0x3E,0x41,0x51,0x21,0x5E};
    static const uint8_t X[5]={0x63,0x14,0x08,0x14,0x63};
    /* Columns run left->right, so the tip of '>' is the LAST column (the old
     * table had them reversed and drew '<'). With '-' this gives "->". */
    static const uint8_t right_angle[5]={0x41,0x22,0x14,0x08,0x00};
    static const uint8_t left_angle[5]={0x08,0x14,0x22,0x41,0x00};
    static const uint8_t percent[5]={0x63,0x13,0x08,0x64,0x63};
    if(c>='0'&&c<='9') return digits[c-'0'];
    switch(c) {
    case 'A':return A; case 'B':return B; case 'C':return C; case 'D':return D;
    case 'E':return E; case 'F':return F; case 'G':return G; case 'H':return H;
    case 'I':return I; case 'J':return J; case 'K':return K; case 'L':return L; case 'M':return M; case 'N':return N;
    case 'O':return O; case 'P':return P; case 'Q':return Q; case 'R':return R; case 'S':return S;
    case 'T':return T; case 'U':return U; case 'V':return V; case 'W':return W; case 'X':return X; case 'Y':return Y; case 'Z':return Z;
    case ':':return colon; case '.':return dot; case '-':return dash; case '>':return right_angle; case '<':return left_angle; case '%':return percent;
    default:return blank;
    }
}

static int lcd_char(char c, uint16_t x, uint16_t y, uint16_t scale, uint16_t fg, uint16_t bg)
{
    const uint8_t *g=glyph(c); uint8_t rowbuf[5U*2U*2U];
    if(scale==0U || scale>2U || x+5U*scale>ILI9341_WIDTH || y+7U*scale>ILI9341_HEIGHT) return -EINVAL;
    int r=lcd_set_window(x,y,(uint16_t)(x+5U*scale-1U),(uint16_t)(y+7U*scale-1U)); if(r<0)return r;
    for(uint16_t py=0;py<7U*scale;++py) {
        uint16_t logical_y=py/scale;
        for(uint16_t px=0;px<5U*scale;++px) {
            uint16_t logical_x=px/scale;
            uint16_t col=(g[logical_x]&(1U<<logical_y))?fg:bg;
            rowbuf[2U*px]=(uint8_t)(col>>8); rowbuf[2U*px+1U]=(uint8_t)col;
        }
        r=lcd_data(rowbuf,5U*scale*2U); if(r<0)return r;
    }
    return 0;
}

static int lcd_text(const char *s,uint16_t x,uint16_t y,uint16_t scale,uint16_t fg,uint16_t bg)
{
    while(*s) { int r=lcd_char(*s,x,y,scale,fg,bg); if(r<0)return r; x=(uint16_t)(x+6U*scale); ++s; }
    return 0;
}

int ili9341_clear(uint16_t color) { return lcd_fill_rect(0U,0U,ILI9341_WIDTH,ILI9341_HEIGHT,color); }

int ili9341_init(void)
{
    int r;

    dashboard_initialized = false;
    dashboard_temp_valid = false;
    dashboard_level_valid = false;
    if (!spi_is_ready_dt(&lcd_spi) || !gpio_is_ready_dt(&lcd_dc) || !gpio_is_ready_dt(&lcd_rst)) return -ENODEV;
    r=gpio_pin_configure_dt(&lcd_dc, GPIO_OUTPUT_HIGH); if(r<0)return r;
    r=gpio_pin_configure_dt(&lcd_rst, GPIO_OUTPUT_HIGH); if(r<0)return r;
    gpio_pin_set_dt(&lcd_rst, 0); k_msleep(20);
    gpio_pin_set_dt(&lcd_rst, 1); k_msleep(120);
    r=lcd_cmd(CMD_SWRESET); if(r<0)return r; k_msleep(150);
    r=lcd_cmd(CMD_SLPOUT); if(r<0)return r; k_msleep(120);
    /* Standard ILI9341 power, VCOM, frame-rate and gamma setup. */
    const uint8_t pwr1[]={0x23}; const uint8_t pwr2[]={0x10};
    const uint8_t vcom1[]={0x3E,0x28}; const uint8_t vcom2[]={0x86};
    const uint8_t mem[]={0x48}; const uint8_t pix[]={0x55};
    const uint8_t fr[]={0x00,0x18}; const uint8_t df[]={0x08,0x82,0x27};
    const uint8_t en3[]={0x00};
    r=lcd_cmd(0xC0);if(r<0)return r;r=lcd_data(pwr1,sizeof(pwr1));if(r<0)return r;
    r=lcd_cmd(0xC1);if(r<0)return r;r=lcd_data(pwr2,sizeof(pwr2));if(r<0)return r;
    r=lcd_cmd(0xC5);if(r<0)return r;r=lcd_data(vcom1,sizeof(vcom1));if(r<0)return r;
    r=lcd_cmd(0xC7);if(r<0)return r;r=lcd_data(vcom2,sizeof(vcom2));if(r<0)return r;
    r=lcd_cmd(CMD_MADCTL);if(r<0)return r;r=lcd_data(mem,sizeof(mem));if(r<0)return r;
    r=lcd_cmd(CMD_PIXFMT);if(r<0)return r;r=lcd_data(pix,sizeof(pix));if(r<0)return r;
    r=lcd_cmd(0xB1);if(r<0)return r;r=lcd_data(fr,sizeof(fr));if(r<0)return r;
    r=lcd_cmd(0xB6);if(r<0)return r;r=lcd_data(df,sizeof(df));if(r<0)return r;
    r=lcd_cmd(0xF2);if(r<0)return r;r=lcd_data(en3,sizeof(en3));if(r<0)return r;
    r=lcd_cmd(0x26);if(r<0)return r;r=lcd_data8(0x01);if(r<0)return r;
    const uint8_t gamma_pos[]={0x0F,0x31,0x2B,0x0C,0x0E,0x08,0x4E,0xF1,0x37,0x07,0x10,0x03,0x0E,0x09,0x00};
    const uint8_t gamma_neg[]={0x00,0x0E,0x14,0x03,0x11,0x07,0x31,0xC1,0x48,0x08,0x0F,0x0C,0x31,0x36,0x0F};
    r=lcd_cmd(0xE0);if(r<0)return r;r=lcd_data(gamma_pos,sizeof(gamma_pos));if(r<0)return r;
    r=lcd_cmd(0xE1);if(r<0)return r;r=lcd_data(gamma_neg,sizeof(gamma_neg));if(r<0)return r;
    r=lcd_cmd(CMD_DISPON);if(r<0)return r;k_msleep(100);
    return ili9341_clear(ILI9341_BLACK);
}

int ili9341_draw_dashboard(const struct ili9341_dash *d)
{
    char line[40];
    int whole;
    int frac;
    int r;

    if (d == NULL) {
        return -EINVAL;
    }

    whole = (int)(d->temp_centi_c / 100);
    frac = (int)(d->temp_centi_c % 100);
    if (frac < 0) {
        frac = -frac;
    }

    /*
     * Draw the fixed screen layout only once. Do not clear the full display
     * for every temperature sample.
     */
    if (!dashboard_initialized) {
        r = ili9341_clear(ILI9341_BLACK);
        if (r < 0) {
            return r;
        }

        r = lcd_fill_rect(0U, 0U, ILI9341_WIDTH, 42U, ILI9341_BLUE);
        if (r < 0) {
            return r;
        }

        r = lcd_text("TEMP MONITOR", 18U, 15U, 2U,
                     ILI9341_WHITE, ILI9341_BLUE);
        if (r < 0) {
            return r;
        }

        r = lcd_text("TEMPERATURE", 42U, 76U, 2U,
                     ILI9341_CYAN, ILI9341_BLACK);
        if (r < 0) {
            return r;
        }

        dashboard_initialized = true;
    }

    /* Update only the temperature field when its value changes. */
    if (!dashboard_temp_valid || d->temp_centi_c != dashboard_last_temp) {
        r = lcd_fill_rect(14U, 120U, 212U, 30U, ILI9341_BLACK);
        if (r < 0) {
            return r;
        }

        (void)snprintf(line, sizeof(line), "TEMP: %d.%02d C", whole, frac);
        r = lcd_text(line, 18U, 126U, 2U,
                     ILI9341_YELLOW, ILI9341_BLACK);
        if (r < 0) {
            return r;
        }

        dashboard_last_temp = d->temp_centi_c;
        dashboard_temp_valid = true;
    }

    /* Redraw the status panel only when NORMAL/WARNING/DANGER changes. */
    if (!dashboard_level_valid || d->level != dashboard_last_level) {
        if (d->level == TEMP_DANGER) {
            r = lcd_fill_rect(8U, 205U, 224U, 62U, ILI9341_RED);
            if (r < 0) {
                return r;
            }
            r = lcd_text("DANGER", 78U, 212U, 2U,
                         ILI9341_WHITE, ILI9341_RED);
            if (r < 0) {
                return r;
            }
            r = lcd_text("EXIT ->", 78U, 238U, 2U,
                         ILI9341_WHITE, ILI9341_RED);
            if (r < 0) {
                return r;
            }
        } else if (d->level == TEMP_WARNING) {
            r = lcd_fill_rect(8U, 205U, 224U, 62U, ILI9341_YELLOW);
            if (r < 0) {
                return r;
            }
            r = lcd_text("WARNING", 72U, 225U, 2U,
                         ILI9341_BLACK, ILI9341_YELLOW);
            if (r < 0) {
                return r;
            }
        } else {
            r = lcd_fill_rect(8U, 205U, 224U, 62U, ILI9341_GREEN);
            if (r < 0) {
                return r;
            }
            r = lcd_text("NORMAL", 78U, 225U, 2U,
                         ILI9341_BLACK, ILI9341_GREEN);
            if (r < 0) {
                return r;
            }
        }

        dashboard_last_level = d->level;
        dashboard_level_valid = true;
    }

    return 0;
}
