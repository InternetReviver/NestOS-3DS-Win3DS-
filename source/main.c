#include <3ds.h>
#include <stdbool.h>
#include <dirent.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "generated_icons.h"
#include "generated_quickapps.h"
#include "w3_ambience_wav.h"

#define TOP_WIDTH 400
#define BOTTOM_WIDTH 320
#define SCREEN_HEIGHT 240

#define NOTES_CAPACITY 2048
#define PAINT_WIDTH 96
#define PAINT_HEIGHT 72
#define PAINT_COLORS 8
#define MINE_ROWS 9
#define MINE_COLS 9
#define MINE_COUNT 10
#define EXPLORER_MAX_ENTRIES 20
#define EXPLORER_NAME_MAX 48
#define QUICKAPPS_MAX_ENTRIES 24
#define QUICKAPP_NAME_MAX 48
#define QUICKAPPS_PAGE_SIZE 5
#define STARTUP_DURATION_MS 3200

typedef struct {
    u8 r;
    u8 g;
    u8 b;
} Color;

typedef struct {
    int x;
    int y;
    int w;
    int h;
} Rect;

typedef enum {
    APP_STARTUP = 0,
    APP_DESKTOP,
    APP_NOTES,
    APP_PAINT,
    APP_MINES,
    APP_EXPLORE,
    APP_QUICKAPPS
} AppId;

typedef struct {
    bool mine;
    bool revealed;
    bool flagged;
    u8 neighborCount;
} MineCell;

typedef struct {
    char name[EXPLORER_NAME_MAX];
    char fullName[256];
    bool isDir;
} ExplorerEntry;

typedef struct {
    char name[QUICKAPP_NAME_MAX];
    char path[320];
} QuickAppEntry;

typedef struct {
    u32 buf[256];
    char *dst;
} QuickArgData;

typedef struct {
    AppId app;
    bool isNew3DS;
    bool capsLock;
    char notes[NOTES_CAPACITY];
    int notesLength;
    char notesPath[320];
    char notesStatus[96];

    u8 paintPixels[PAINT_HEIGHT][PAINT_WIDTH];
    int paintCursorX;
    int paintCursorY;
    int paintColor;
    bool paintEraseMode;
    bool paintTouchActive;
    int paintLastTouchX;
    int paintLastTouchY;
    char paintStatus[96];

    MineCell mines[MINE_ROWS][MINE_COLS];
    bool minesLost;
    bool minesWon;
    u32 minesStartTime;
    int minesCursorRow;
    int minesCursorCol;

    char explorerPath[256];
    char explorerStatus[96];
    ExplorerEntry explorerEntries[EXPLORER_MAX_ENTRIES];
    int explorerCount;
    int explorerSelected;
    int explorerScroll;

    QuickAppEntry quickEntries[QUICKAPPS_MAX_ENTRIES];
    int quickCount;
    int quickAppsSelected;
    char quickStatus[96];
    bool quickLoaderAvailable;
    u32 startupBeganAt;
    char audioStatus[96];

    s16 *audioData;
    u32 audioSamples;
    u32 audioSampleRate;
    bool audioReady;
    ndspWaveBuf audioWaveBuf;
    int audioBackend;

    bool shouldExit;
} Win3DSState;

static const Color COLOR_BLACK = {0, 0, 0};
static const Color COLOR_WHITE = {255, 255, 255};
static const Color COLOR_DESKTOP = {0, 128, 128};
static const Color COLOR_WINDOW = {192, 192, 192};
static const Color COLOR_WINDOW_DARK = {128, 128, 128};
static const Color COLOR_WINDOW_LIGHT = {223, 223, 223};
static const Color COLOR_WINDOW_SHADOW = {96, 96, 96};
static const Color COLOR_TITLE = {0, 0, 168};
static const Color COLOR_TITLE_ALT = {16, 88, 168};
static const Color COLOR_RED = {208, 32, 48};
static const Color COLOR_GREEN = {32, 160, 32};
static const Color COLOR_BLUE = {64, 96, 224};
static const Color COLOR_MENU = {198, 198, 198};
static const Color COLOR_STATUS = {208, 208, 208};

static const Color PAINT_PALETTE[PAINT_COLORS] = {
    {255, 255, 255},
    {0, 0, 0},
    {208, 32, 48},
    {32, 160, 32},
    {64, 96, 224},
    {240, 208, 64},
    {224, 48, 224},
    {40, 200, 216}
};

static const char *KEYBOARD_ROWS[] = {
    "1234567890",
    "QWERTYUIOP",
    "ASDFGHJKL",
    "ZXCVBNM"
};

static const int KEYBOARD_ROW_COUNT = 4;

static const Rect PAINT_CANVAS_RECT = {92, 38, 192, 144};
static const Rect PAINT_PREVIEW_RECT = {56, 16, 288, 216};

static const Rect MINE_BOARD_RECT = {79, 52, 162, 162};

static const u8 FONT8X8[128][8] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},{0x7E,0x81,0xA5,0x81,0xBD,0x99,0x81,0x7E},
    {0x7E,0xFF,0xDB,0xFF,0xC3,0xE7,0xFF,0x7E},{0x6C,0xFE,0xFE,0xFE,0x7C,0x38,0x10,0x00},
    {0x10,0x38,0x7C,0xFE,0x7C,0x38,0x10,0x00},{0x38,0x7C,0x38,0xFE,0xFE,0x92,0x10,0x7C},
    {0x10,0x38,0x7C,0xFE,0xFE,0x7C,0x10,0x38},{0x00,0x00,0x18,0x3C,0x3C,0x18,0x00,0x00},
    {0xFF,0xFF,0xE7,0xC3,0xC3,0xE7,0xFF,0xFF},{0x00,0x3C,0x66,0x42,0x42,0x66,0x3C,0x00},
    {0xFF,0xC3,0x99,0xBD,0xBD,0x99,0xC3,0xFF},{0x0F,0x07,0x0F,0x7D,0xCC,0xCC,0xCC,0x78},
    {0x3C,0x66,0x66,0x66,0x3C,0x18,0x7E,0x18},{0x3F,0x33,0x3F,0x30,0x30,0x70,0xF0,0xE0},
    {0x7F,0x63,0x7F,0x63,0x63,0x67,0xE6,0xC0},{0x99,0x5A,0x3C,0xE7,0xE7,0x3C,0x5A,0x99},
    {0x80,0xE0,0xF8,0xFE,0xF8,0xE0,0x80,0x00},{0x02,0x0E,0x3E,0xFE,0x3E,0x0E,0x02,0x00},
    {0x18,0x3C,0x7E,0x18,0x18,0x7E,0x3C,0x18},{0x66,0x66,0x66,0x66,0x66,0x00,0x66,0x00},
    {0x7F,0xDB,0xDB,0x7B,0x1B,0x1B,0x1B,0x00},{0x3E,0x63,0x38,0x6C,0x6C,0x38,0xCC,0x78},
    {0x00,0x00,0x00,0x00,0x7E,0x7E,0x7E,0x00},{0x18,0x3C,0x7E,0x18,0x7E,0x3C,0x18,0xFF},
    {0x18,0x3C,0x7E,0x18,0x18,0x18,0x18,0x00},{0x18,0x18,0x18,0x18,0x7E,0x3C,0x18,0x00},
    {0x00,0x18,0x0C,0xFE,0x0C,0x18,0x00,0x00},{0x00,0x30,0x60,0xFE,0x60,0x30,0x00,0x00},
    {0x00,0x00,0xC0,0xC0,0xC0,0xFE,0x00,0x00},{0x00,0x24,0x66,0xFF,0x66,0x24,0x00,0x00},
    {0x00,0x18,0x3C,0x7E,0xFF,0xFF,0x00,0x00},{0x00,0xFF,0xFF,0x7E,0x3C,0x18,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},{0x18,0x3C,0x3C,0x18,0x18,0x00,0x18,0x00},
    {0x36,0x36,0x12,0x00,0x00,0x00,0x00,0x00},{0x36,0x36,0x7F,0x36,0x7F,0x36,0x36,0x00},
    {0x0C,0x3E,0x03,0x1E,0x30,0x1F,0x0C,0x00},{0x00,0x63,0x33,0x18,0x0C,0x66,0x63,0x00},
    {0x1C,0x36,0x1C,0x6E,0x3B,0x33,0x6E,0x00},{0x06,0x06,0x03,0x00,0x00,0x00,0x00,0x00},
    {0x18,0x0C,0x06,0x06,0x06,0x0C,0x18,0x00},{0x06,0x0C,0x18,0x18,0x18,0x0C,0x06,0x00},
    {0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00},{0x00,0x0C,0x0C,0x3F,0x0C,0x0C,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x0C,0x0C,0x06,0x00},{0x00,0x00,0x00,0x3F,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x0C,0x0C,0x00,0x00},{0x60,0x30,0x18,0x0C,0x06,0x03,0x01,0x00},
    {0x3E,0x63,0x73,0x7B,0x6F,0x67,0x3E,0x00},{0x0C,0x0E,0x0C,0x0C,0x0C,0x0C,0x3F,0x00},
    {0x1E,0x33,0x30,0x1C,0x06,0x33,0x3F,0x00},{0x1E,0x33,0x30,0x1C,0x30,0x33,0x1E,0x00},
    {0x38,0x3C,0x36,0x33,0x7F,0x30,0x78,0x00},{0x3F,0x03,0x1F,0x30,0x30,0x33,0x1E,0x00},
    {0x1C,0x06,0x03,0x1F,0x33,0x33,0x1E,0x00},{0x3F,0x33,0x30,0x18,0x0C,0x0C,0x0C,0x00},
    {0x1E,0x33,0x33,0x1E,0x33,0x33,0x1E,0x00},{0x1E,0x33,0x33,0x3E,0x30,0x18,0x0E,0x00},
    {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00,0x00},{0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x06,0x00},
    {0x18,0x0C,0x06,0x03,0x06,0x0C,0x18,0x00},{0x00,0x00,0x3F,0x00,0x3F,0x00,0x00,0x00},
    {0x06,0x0C,0x18,0x30,0x18,0x0C,0x06,0x00},{0x1E,0x33,0x30,0x18,0x0C,0x00,0x0C,0x00},
    {0x3E,0x63,0x7B,0x7B,0x7B,0x03,0x1E,0x00},{0x0C,0x1E,0x33,0x33,0x3F,0x33,0x33,0x00},
    {0x3F,0x66,0x66,0x3E,0x66,0x66,0x3F,0x00},{0x3C,0x66,0x03,0x03,0x03,0x66,0x3C,0x00},
    {0x1F,0x36,0x66,0x66,0x66,0x36,0x1F,0x00},{0x7F,0x46,0x16,0x1E,0x16,0x46,0x7F,0x00},
    {0x7F,0x46,0x16,0x1E,0x16,0x06,0x0F,0x00},{0x3C,0x66,0x03,0x03,0x73,0x66,0x7C,0x00},
    {0x33,0x33,0x33,0x3F,0x33,0x33,0x33,0x00},{0x1E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00},
    {0x78,0x30,0x30,0x30,0x33,0x33,0x1E,0x00},{0x67,0x66,0x36,0x1E,0x36,0x66,0x67,0x00},
    {0x0F,0x06,0x06,0x06,0x46,0x66,0x7F,0x00},{0x63,0x77,0x7F,0x7F,0x6B,0x63,0x63,0x00},
    {0x63,0x67,0x6F,0x7B,0x73,0x63,0x63,0x00},{0x1C,0x36,0x63,0x63,0x63,0x36,0x1C,0x00},
    {0x3F,0x66,0x66,0x3E,0x06,0x06,0x0F,0x00},{0x1E,0x33,0x33,0x33,0x3B,0x1E,0x38,0x00},
    {0x3F,0x66,0x66,0x3E,0x36,0x66,0x67,0x00},{0x1E,0x33,0x07,0x0E,0x38,0x33,0x1E,0x00},
    {0x3F,0x2D,0x0C,0x0C,0x0C,0x0C,0x1E,0x00},{0x33,0x33,0x33,0x33,0x33,0x33,0x3F,0x00},
    {0x33,0x33,0x33,0x33,0x33,0x1E,0x0C,0x00},{0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00},
    {0x63,0x63,0x36,0x1C,0x1C,0x36,0x63,0x00},{0x33,0x33,0x33,0x1E,0x0C,0x0C,0x1E,0x00},
    {0x7F,0x63,0x31,0x18,0x4C,0x66,0x7F,0x00},{0x1E,0x06,0x06,0x06,0x06,0x06,0x1E,0x00},
    {0x03,0x06,0x0C,0x18,0x30,0x60,0x40,0x00},{0x1E,0x18,0x18,0x18,0x18,0x18,0x1E,0x00},
    {0x08,0x1C,0x36,0x63,0x00,0x00,0x00,0x00},{0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF},
    {0x0C,0x0C,0x18,0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x1E,0x30,0x3E,0x33,0x6E,0x00},
    {0x07,0x06,0x06,0x3E,0x66,0x66,0x3B,0x00},{0x00,0x00,0x1E,0x33,0x03,0x33,0x1E,0x00},
    {0x38,0x30,0x30,0x3E,0x33,0x33,0x6E,0x00},{0x00,0x00,0x1E,0x33,0x3F,0x03,0x1E,0x00},
    {0x1C,0x36,0x06,0x0F,0x06,0x06,0x0F,0x00},{0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x1F},
    {0x07,0x06,0x36,0x6E,0x66,0x66,0x67,0x00},{0x0C,0x00,0x0E,0x0C,0x0C,0x0C,0x1E,0x00},
    {0x30,0x00,0x30,0x30,0x30,0x33,0x33,0x1E},{0x07,0x06,0x66,0x36,0x1E,0x36,0x67,0x00},
    {0x0E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00},{0x00,0x00,0x33,0x7F,0x7F,0x6B,0x63,0x00},
    {0x00,0x00,0x1F,0x33,0x33,0x33,0x33,0x00},{0x00,0x00,0x1E,0x33,0x33,0x33,0x1E,0x00},
    {0x00,0x00,0x3B,0x66,0x66,0x3E,0x06,0x0F},{0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x78},
    {0x00,0x00,0x3B,0x6E,0x66,0x06,0x0F,0x00},{0x00,0x00,0x3E,0x03,0x1E,0x30,0x1F,0x00},
    {0x08,0x0C,0x3E,0x0C,0x0C,0x2C,0x18,0x00},{0x00,0x00,0x33,0x33,0x33,0x33,0x6E,0x00},
    {0x00,0x00,0x33,0x33,0x33,0x1E,0x0C,0x00},{0x00,0x00,0x63,0x6B,0x7F,0x7F,0x36,0x00},
    {0x00,0x00,0x63,0x36,0x1C,0x36,0x63,0x00},{0x00,0x00,0x33,0x33,0x33,0x3E,0x30,0x1F},
    {0x00,0x00,0x3F,0x19,0x0C,0x26,0x3F,0x00},{0x38,0x0C,0x0C,0x07,0x0C,0x0C,0x38,0x00},
    {0x18,0x18,0x18,0x00,0x18,0x18,0x18,0x00},{0x07,0x0C,0x0C,0x38,0x0C,0x0C,0x07,0x00},
    {0x6E,0x3B,0x00,0x00,0x00,0x00,0x00,0x00},{0x00,0x0C,0x1E,0x33,0x33,0x3F,0x00,0x00}
};

static void drawText(u8 *fb, int width, int x, int y, const char *text, Color color, int scale);
static void drawRectOutline(u8 *fb, int width, Rect rect, Color color);
static void setAudioStatus(Win3DSState *state, const char *status);
static void renderFrame(Win3DSState *state, u8 *topFb, u8 *bottomFb);

static inline int clampInt(int value, int low, int high) {
    if (value < low) {
        return low;
    }
    if (value > high) {
        return high;
    }
    return value;
}

static u16 readLe16(const u8 *ptr) {
    return (u16)(ptr[0] | (ptr[1] << 8));
}

static u32 readLe32(const u8 *ptr) {
    return (u32)(ptr[0] | (ptr[1] << 8) | (ptr[2] << 16) | (ptr[3] << 24));
}

static bool pointInRect(int x, int y, Rect rect) {
    return x >= rect.x && x < rect.x + rect.w && y >= rect.y && y < rect.y + rect.h;
}

static void putPixel(u8 *fb, int width, int x, int y, Color color) {
    if (!fb || x < 0 || y < 0 || x >= width || y >= SCREEN_HEIGHT) {
        return;
    }

    const int stride = SCREEN_HEIGHT;
    const size_t offset = (size_t)((x * stride) + (SCREEN_HEIGHT - 1 - y)) * 3;
    fb[offset] = color.b;
    fb[offset + 1] = color.g;
    fb[offset + 2] = color.r;
}

static void fillScreen(u8 *fb, int width, Color color) {
    for (int x = 0; x < width; ++x) {
        for (int y = 0; y < SCREEN_HEIGHT; ++y) {
            putPixel(fb, width, x, y, color);
        }
    }
}

static void fillRect(u8 *fb, int width, Rect rect, Color color) {
    int x0 = clampInt(rect.x, 0, width);
    int y0 = clampInt(rect.y, 0, SCREEN_HEIGHT);
    int x1 = clampInt(rect.x + rect.w, 0, width);
    int y1 = clampInt(rect.y + rect.h, 0, SCREEN_HEIGHT);

    for (int x = x0; x < x1; ++x) {
        for (int y = y0; y < y1; ++y) {
            putPixel(fb, width, x, y, color);
        }
    }
}

static void drawRaisedBox(u8 *fb, int width, Rect rect, Color fill) {
    fillRect(fb, width, rect, fill);
    drawRectOutline(fb, width, rect, COLOR_BLACK);
    drawRectOutline(fb, width, (Rect){rect.x + 1, rect.y + 1, rect.w - 2, rect.h - 2}, COLOR_WHITE);
    drawRectOutline(fb, width, (Rect){rect.x + 2, rect.y + 2, rect.w - 4, rect.h - 4}, COLOR_WINDOW_SHADOW);
}

static void drawSunkenBox(u8 *fb, int width, Rect rect, Color fill) {
    fillRect(fb, width, rect, fill);
    drawRectOutline(fb, width, rect, COLOR_BLACK);
    drawRectOutline(fb, width, (Rect){rect.x + 1, rect.y + 1, rect.w - 2, rect.h - 2}, COLOR_WINDOW_SHADOW);
    drawRectOutline(fb, width, (Rect){rect.x + 2, rect.y + 2, rect.w - 4, rect.h - 4}, COLOR_WHITE);
}

static void drawCenteredText(u8 *fb, int width, Rect rect, const char *text, Color color, int scale) {
    int textWidth = (int)strlen(text) * 8 * scale;
    int textHeight = 8 * scale;
    int x = rect.x + ((rect.w - textWidth) / 2);
    int y = rect.y + ((rect.h - textHeight) / 2);
    drawText(fb, width, x, y, text, color, scale);
}

static void drawMenuBar(u8 *fb, int width, Rect rect, const char *labels) {
    fillRect(fb, width, rect, COLOR_MENU);
    drawRectOutline(fb, width, (Rect){rect.x, rect.y + rect.h - 1, rect.w, 1}, COLOR_WINDOW_SHADOW);
    drawText(fb, width, rect.x + 8, rect.y + 4, labels, COLOR_BLACK, 1);
}

static void drawRectOutline(u8 *fb, int width, Rect rect, Color color) {
    for (int x = rect.x; x < rect.x + rect.w; ++x) {
        putPixel(fb, width, x, rect.y, color);
        putPixel(fb, width, x, rect.y + rect.h - 1, color);
    }

    for (int y = rect.y; y < rect.y + rect.h; ++y) {
        putPixel(fb, width, rect.x, y, color);
        putPixel(fb, width, rect.x + rect.w - 1, y, color);
    }
}

static void drawWindowFrame(u8 *fb, int width, Rect rect, const char *title, Color titleColor) {
    drawRaisedBox(fb, width, rect, COLOR_WINDOW);
    fillRect(fb, width, (Rect){rect.x + 4, rect.y + 4, rect.w - 8, 16}, titleColor);
    drawRectOutline(fb, width, (Rect){rect.x + 4, rect.y + 4, rect.w - 8, 16}, COLOR_BLACK);
    if (title) {
        drawText(fb, width, rect.x + 10, rect.y + 8, title, COLOR_WHITE, 1);
    }

    fillRect(fb, width, (Rect){rect.x + rect.w - 24, rect.y + 7, 14, 10}, COLOR_WINDOW);
    drawRectOutline(fb, width, (Rect){rect.x + rect.w - 24, rect.y + 7, 14, 10}, COLOR_BLACK);
    drawRectOutline(fb, width, (Rect){rect.x + rect.w - 23, rect.y + 8, 12, 8}, COLOR_WHITE);
}

static void drawChar(u8 *fb, int width, int x, int y, char c, Color color, int scale) {
    unsigned char glyph = (unsigned char)c;

    for (int row = 0; row < 8; ++row) {
        u8 bits = FONT8X8[glyph][row];
        for (int col = 0; col < 8; ++col) {
            if ((bits >> col) & 0x1) {
                for (int sx = 0; sx < scale; ++sx) {
                    for (int sy = 0; sy < scale; ++sy) {
                        putPixel(fb, width, x + (col * scale) + sx, y + (row * scale) + sy, color);
                    }
                }
            }
        }
    }
}

static void drawText(u8 *fb, int width, int x, int y, const char *text, Color color, int scale) {
    int cursorX = x;
    int cursorY = y;
    const int advance = 8 * scale;

    for (const char *p = text; *p; ++p) {
        if (*p == '\n') {
            cursorX = x;
            cursorY += advance + scale;
            continue;
        }

        drawChar(fb, width, cursorX, cursorY, *p, color, scale);
        cursorX += advance;
    }
}

static void drawWrappedText(u8 *fb, int width, Rect rect, const char *text, Color color, int scale) {
    int cursorX = rect.x;
    int cursorY = rect.y;
    const int advanceX = 8 * scale;
    const int advanceY = 9 * scale;

    for (const char *p = text; *p; ++p) {
        if (*p == '\n') {
            cursorX = rect.x;
            cursorY += advanceY;
            continue;
        }

        if (cursorX + advanceX > rect.x + rect.w) {
            cursorX = rect.x;
            cursorY += advanceY;
        }

        if (cursorY + advanceY > rect.y + rect.h) {
            break;
        }

        drawChar(fb, width, cursorX, cursorY, *p, color, scale);
        cursorX += advanceX;
    }
}

static void drawButton(u8 *fb, int width, Rect rect, const char *label, bool pressed) {
    Color fill = pressed ? COLOR_WINDOW_DARK : COLOR_WINDOW;
    if (pressed) {
        drawSunkenBox(fb, width, rect, fill);
    } else {
        drawRaisedBox(fb, width, rect, fill);
    }
    drawCenteredText(fb, width, rect, label, COLOR_BLACK, 1);
}

static void drawWindowsFlag(u8 *fb, int width, int x, int y) {
    fillRect(fb, width, (Rect){x + 6, y + 4, 6, 40}, COLOR_BLACK);
    fillRect(fb, width, (Rect){x + 14, y, 28, 18}, COLOR_RED);
    fillRect(fb, width, (Rect){x + 46, y + 4, 28, 18}, COLOR_WHITE);
    fillRect(fb, width, (Rect){x + 14, y + 22, 28, 18}, COLOR_BLUE);
    fillRect(fb, width, (Rect){x + 46, y + 26, 28, 18}, COLOR_GREEN);
    drawRectOutline(fb, width, (Rect){x + 14, y, 28, 18}, COLOR_BLACK);
    drawRectOutline(fb, width, (Rect){x + 46, y + 4, 28, 18}, COLOR_BLACK);
    drawRectOutline(fb, width, (Rect){x + 14, y + 22, 28, 18}, COLOR_BLACK);
    drawRectOutline(fb, width, (Rect){x + 46, y + 26, 28, 18}, COLOR_BLACK);
}

static Color colorFromArgb(u32 argb) {
    Color color = {
        (u8)((argb >> 16) & 0xFF),
        (u8)((argb >> 8) & 0xFF),
        (u8)(argb & 0xFF)
    };
    return color;
}

static const u32 *getAppIconPixels(AppId app) {
    switch (app) {
        case APP_NOTES:
            return ICON_NOTEPAD;
        case APP_PAINT:
            return ICON_PAINT;
        case APP_MINES:
            return ICON_MINES;
        case APP_EXPLORE:
            return ICON_EXPLORER;
        case APP_QUICKAPPS:
            return ICON_QUICKAPPS;
        default:
            return NULL;
    }
}

static void drawIconBitmap(u8 *fb, int width, int x, int y, const u32 *iconPixels) {
    if (!iconPixels) {
        return;
    }

    for (int iy = 0; iy < 32; ++iy) {
        for (int ix = 0; ix < 32; ++ix) {
            u32 pixel = iconPixels[(iy * 32) + ix];
            if (((pixel >> 24) & 0xFF) < 0x80 || (pixel & 0x00FFFFFFu) == 0x00FF00FFu) {
                continue;
            }
            putPixel(fb, width, x + ix, y + iy, colorFromArgb(pixel));
        }
    }
}

static void drawArgbBitmap(u8 *fb, int width, int x, int y, const u32 *pixels, int imageWidth, int imageHeight) {
    if (!pixels) {
        return;
    }

    for (int iy = 0; iy < imageHeight; ++iy) {
        for (int ix = 0; ix < imageWidth; ++ix) {
            u32 pixel = pixels[(iy * imageWidth) + ix];
            if (((pixel >> 24) & 0xFF) < 0x80 || (pixel & 0x00FFFFFFu) == 0x00FF00FFu) {
                continue;
            }
            putPixel(fb, width, x + ix, y + iy, colorFromArgb(pixel));
        }
    }
}

static void appendNoteText(Win3DSState *state, char c) {
    if (state->notesLength >= NOTES_CAPACITY - 1) {
        return;
    }

    state->notes[state->notesLength++] = c;
    state->notes[state->notesLength] = '\0';
}

static void backspaceNoteText(Win3DSState *state) {
    if (state->notesLength <= 0) {
        return;
    }

    state->notesLength--;
    state->notes[state->notesLength] = '\0';
}

static void setNotesStatus(Win3DSState *state, const char *status) {
    snprintf(state->notesStatus, sizeof(state->notesStatus), "%s", status);
}

static bool loadNotesFromFile(Win3DSState *state, const char *path) {
    FILE *in = fopen(path, "rb");
    if (!in) {
        setNotesStatus(state, "Open failed.");
        return false;
    }

    size_t bytesRead = fread(state->notes, 1, NOTES_CAPACITY - 1, in);
    fclose(in);
    state->notes[bytesRead] = '\0';
    state->notesLength = (int)bytesRead;
    snprintf(state->notesPath, sizeof(state->notesPath), "%s", path);
    setNotesStatus(state, "Loaded text file.");
    return true;
}

static bool loadEmbeddedAmbience(Win3DSState *state) {
    const u8 *wav = w3_ambience_wav;
    const size_t wavSize = w3_ambience_wav_size;
    if (wavSize < 44 || memcmp(wav, "RIFF", 4) != 0 || memcmp(wav + 8, "WAVE", 4) != 0) {
        return false;
    }

    size_t offset = 12;
    const u8 *fmtChunk = NULL;
    u32 fmtSize = 0;
    const u8 *dataChunk = NULL;
    u32 dataSize = 0;

    while (offset + 8 <= wavSize) {
        const u8 *chunk = wav + offset;
        u32 chunkSize = readLe32(chunk + 4);
        offset += 8;
        if (offset + chunkSize > wavSize) {
            break;
        }

        if (memcmp(chunk, "fmt ", 4) == 0) {
            fmtChunk = wav + offset;
            fmtSize = chunkSize;
        } else if (memcmp(chunk, "data", 4) == 0) {
            dataChunk = wav + offset;
            dataSize = chunkSize;
        }

        offset += chunkSize + (chunkSize & 1u);
    }

    if (!fmtChunk || !dataChunk || fmtSize < 16) {
        return false;
    }

    u16 audioFormat = readLe16(fmtChunk + 0);
    u16 channels = readLe16(fmtChunk + 2);
    u32 sampleRate = readLe32(fmtChunk + 4);
    u16 bitsPerSample = readLe16(fmtChunk + 14);
    if (audioFormat != 1 || channels != 1 || bitsPerSample != 16 || dataSize < 2) {
        return false;
    }

    state->audioSamples = dataSize / sizeof(s16);
    state->audioSampleRate = sampleRate;
    state->audioData = (s16 *)linearAlloc(dataSize);
    if (!state->audioData) {
        state->audioSamples = 0;
        return false;
    }

    memcpy(state->audioData, dataChunk, dataSize);
    DSP_FlushDataCache(state->audioData, dataSize);

    memset(&state->audioWaveBuf, 0, sizeof(state->audioWaveBuf));
    state->audioWaveBuf.data_pcm16 = state->audioData;
    state->audioWaveBuf.nsamples = state->audioSamples;
    state->audioWaveBuf.looping = true;
    state->audioReady = true;
    return true;
}

static bool initAudio(Win3DSState *state) {
    setAudioStatus(state, "Audio unavailable");
    Result ndspRc = ndspInit();
    if (loadEmbeddedAmbience(state)) {
        if (R_SUCCEEDED(ndspRc)) {
            ndspSetOutputMode(NDSP_OUTPUT_STEREO);
            ndspSetOutputCount(2);
            ndspSetMasterVol(0.9f);
            ndspChnReset(0);
            ndspChnInitParams(0);
            ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
            ndspChnSetFormat(0, NDSP_FORMAT_MONO_PCM16);

            float mix[12] = {0};
            mix[0] = 1.0f;
            mix[1] = 1.0f;
            ndspChnSetMix(0, mix);
            ndspChnSetRate(0, (float)state->audioSampleRate);
            ndspChnWaveBufAdd(0, &state->audioWaveBuf);
            state->audioBackend = 1;
            setAudioStatus(state, "Ambience playing");
            return true;
        }
    } else if (R_SUCCEEDED(ndspRc)) {
        ndspExit();
    }

    if (state->audioData) {
        linearFree(state->audioData);
        state->audioData = NULL;
    }
    state->audioReady = false;
    if (state->audioSamples == 0) {
        setAudioStatus(state, "WAV load failed");
    } else if (R_FAILED(ndspRc) && R_MODULE(ndspRc) == RM_DSP && R_SUMMARY(ndspRc) == RS_NOTFOUND) {
        setAudioStatus(state, "DSP firmware missing");
    } else if (R_FAILED(ndspRc)) {
        setAudioStatus(state, "NDSP unavailable");
    } else {
        setAudioStatus(state, "Audio backend failed");
    }
    return false;
}

static void updateAudio(Win3DSState *state) {
    if (!state->audioReady || state->audioBackend != 1) {
        return;
    }

    if (ndspChnIsPlaying(0)) {
        setAudioStatus(state, "Ambience playing");
        return;
    }

    if (state->audioWaveBuf.status != NDSP_WBUF_QUEUED && state->audioWaveBuf.status != NDSP_WBUF_PLAYING) {
        memset(&state->audioWaveBuf, 0, sizeof(state->audioWaveBuf));
        state->audioWaveBuf.data_pcm16 = state->audioData;
        state->audioWaveBuf.nsamples = state->audioSamples;
        state->audioWaveBuf.looping = true;
        ndspChnWaveBufAdd(0, &state->audioWaveBuf);
        setAudioStatus(state, "Playback retry");
    }
}

static void shutdownAudio(Win3DSState *state) {
    if (state->audioReady) {
        if (state->audioBackend == 1) {
            ndspChnWaveBufClear(0);
            ndspExit();
        } else if (state->audioBackend == 2) {
            csndExit();
        }
        linearFree(state->audioData);
        state->audioData = NULL;
        state->audioReady = false;
        state->audioBackend = 0;
    }
}

static bool saveNotesToFile(Win3DSState *state) {
    char path[320];
    mkdir("sdmc:/3ds", 0777);
    mkdir("sdmc:/3ds/Win3DS", 0777);

    if (state->notesPath[0] != '\0') {
        snprintf(path, sizeof(path), "%s", state->notesPath);
    } else {
        snprintf(path, sizeof(path), "sdmc:/3ds/Win3DS/note-%lu.txt", (unsigned long)osGetTime());
        snprintf(state->notesPath, sizeof(state->notesPath), "%s", path);
    }

    FILE *out = fopen(path, "wb");
    if (!out) {
        setNotesStatus(state, "Save failed.");
        return false;
    }

    fwrite(state->notes, 1, state->notesLength, out);
    fclose(out);
    setNotesStatus(state, "Saved text file.");
    return true;
}

static void clearPaint(Win3DSState *state) {
    memset(state->paintPixels, 0, sizeof(state->paintPixels));
}

static void setPaintStatus(Win3DSState *state, const char *status) {
    snprintf(state->paintStatus, sizeof(state->paintStatus), "%s", status);
}

static void paintAtCanvas(Win3DSState *state, int canvasX, int canvasY, int colorIndex) {
    if (canvasX < 0 || canvasY < 0 || canvasX >= PAINT_WIDTH || canvasY >= PAINT_HEIGHT) {
        return;
    }

    state->paintPixels[canvasY][canvasX] = (u8)clampInt(colorIndex, 0, PAINT_COLORS - 1);
}

static void paintLine(Win3DSState *state, int x0, int y0, int x1, int y1, int colorIndex) {
    int dx = abs(x1 - x0);
    int sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0);
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;

    while (true) {
        paintAtCanvas(state, x0, y0, colorIndex);
        if (x0 == x1 && y0 == y1) {
            break;
        }

        int e2 = err * 2;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

static bool savePaintAsBmp(Win3DSState *state) {
    char path[128];
    const u32 timestamp = (u32)osGetTime();
    const u32 rowSize = (u32)(((PAINT_WIDTH * 3) + 3) & ~3);
    const u32 imageSize = rowSize * PAINT_HEIGHT;
    const u32 fileSize = 54 + imageSize;
    u8 header[54] = {0};
    u8 rowPadding[3] = {0, 0, 0};

    mkdir("sdmc:/3ds", 0777);
    mkdir("sdmc:/3ds/Win3DS", 0777);
    snprintf(path, sizeof(path), "sdmc:/3ds/Win3DS/paint-%lu.bmp", (unsigned long)timestamp);

    FILE *out = fopen(path, "wb");
    if (!out) {
        setPaintStatus(state, "Save failed.");
        return false;
    }

    header[0] = 'B';
    header[1] = 'M';
    header[2] = (u8)(fileSize & 0xFF);
    header[3] = (u8)((fileSize >> 8) & 0xFF);
    header[4] = (u8)((fileSize >> 16) & 0xFF);
    header[5] = (u8)((fileSize >> 24) & 0xFF);
    header[10] = 54;
    header[14] = 40;
    header[18] = (u8)(PAINT_WIDTH & 0xFF);
    header[19] = (u8)((PAINT_WIDTH >> 8) & 0xFF);
    header[22] = (u8)(PAINT_HEIGHT & 0xFF);
    header[23] = (u8)((PAINT_HEIGHT >> 8) & 0xFF);
    header[26] = 1;
    header[28] = 24;
    header[34] = (u8)(imageSize & 0xFF);
    header[35] = (u8)((imageSize >> 8) & 0xFF);
    header[36] = (u8)((imageSize >> 16) & 0xFF);
    header[37] = (u8)((imageSize >> 24) & 0xFF);

    fwrite(header, 1, sizeof(header), out);

    for (int py = PAINT_HEIGHT - 1; py >= 0; --py) {
        for (int px = 0; px < PAINT_WIDTH; ++px) {
            Color color = PAINT_PALETTE[state->paintPixels[py][px]];
            u8 bgr[3] = {color.b, color.g, color.r};
            fwrite(bgr, 1, 3, out);
        }

        if (rowSize > (PAINT_WIDTH * 3)) {
            fwrite(rowPadding, 1, rowSize - (PAINT_WIDTH * 3), out);
        }
    }

    fclose(out);
    setPaintStatus(state, "Saved BMP to /3ds/Win3DS.");
    return true;
}

static bool loadPaintFromBmp(Win3DSState *state, const char *path) {
    FILE *in = fopen(path, "rb");
    if (!in) {
        setPaintStatus(state, "Open failed.");
        return false;
    }

    u8 header[54];
    if (fread(header, 1, sizeof(header), in) != sizeof(header)) {
        fclose(in);
        setPaintStatus(state, "Bad BMP header.");
        return false;
    }

    if (header[0] != 'B' || header[1] != 'M') {
        fclose(in);
        setPaintStatus(state, "Not a BMP file.");
        return false;
    }

    int dataOffset = header[10] | (header[11] << 8) | (header[12] << 16) | (header[13] << 24);
    int bmpWidth = header[18] | (header[19] << 8) | (header[20] << 16) | (header[21] << 24);
    int bmpHeight = header[22] | (header[23] << 8) | (header[24] << 16) | (header[25] << 24);
    int bpp = header[28] | (header[29] << 8);

    if (bmpWidth <= 0 || bmpHeight == 0 || bpp != 24) {
        fclose(in);
        setPaintStatus(state, "Only 24-bit BMP supported.");
        return false;
    }

    int absHeight = bmpHeight > 0 ? bmpHeight : -bmpHeight;
    int rowSize = ((bmpWidth * 3) + 3) & ~3;
    u8 *row = (u8 *)malloc((size_t)rowSize);
    if (!row) {
        fclose(in);
        setPaintStatus(state, "Not enough memory.");
        return false;
    }

    clearPaint(state);
    for (int py = 0; py < PAINT_HEIGHT; ++py) {
        int srcY = (py * absHeight) / PAINT_HEIGHT;
        int fileY = bmpHeight > 0 ? (absHeight - 1 - srcY) : srcY;
        fseek(in, dataOffset + (fileY * rowSize), SEEK_SET);
        if (fread(row, 1, (size_t)rowSize, in) != (size_t)rowSize) {
            free(row);
            fclose(in);
            setPaintStatus(state, "BMP read failed.");
            return false;
        }

        for (int px = 0; px < PAINT_WIDTH; ++px) {
            int srcX = (px * bmpWidth) / PAINT_WIDTH;
            int offset = srcX * 3;
            Color srcColor = {row[offset + 2], row[offset + 1], row[offset]};
            int bestIndex = 0;
            int bestDistance = 1 << 30;
            for (int i = 0; i < PAINT_COLORS; ++i) {
                int dr = (int)srcColor.r - (int)PAINT_PALETTE[i].r;
                int dg = (int)srcColor.g - (int)PAINT_PALETTE[i].g;
                int db = (int)srcColor.b - (int)PAINT_PALETTE[i].b;
                int distance = (dr * dr) + (dg * dg) + (db * db);
                if (distance < bestDistance) {
                    bestDistance = distance;
                    bestIndex = i;
                }
            }
            state->paintPixels[py][px] = (u8)bestIndex;
        }
    }

    free(row);
    fclose(in);
    setPaintStatus(state, "Loaded BMP.");
    return true;
}

static void drawPaintCanvas(u8 *fb, int width, Rect rect, Win3DSState *state, bool drawCursor) {
    const int scaleX = rect.w / PAINT_WIDTH;
    const int scaleY = rect.h / PAINT_HEIGHT;

    fillRect(fb, width, rect, COLOR_WHITE);
    drawRectOutline(fb, width, rect, COLOR_BLACK);

    for (int py = 0; py < PAINT_HEIGHT; ++py) {
        for (int px = 0; px < PAINT_WIDTH; ++px) {
            Rect cell = {
                rect.x + (px * scaleX),
                rect.y + (py * scaleY),
                scaleX,
                scaleY
            };
            fillRect(fb, width, cell, PAINT_PALETTE[state->paintPixels[py][px]]);
        }
    }

    if (drawCursor) {
        Rect cursor = {
            rect.x + (state->paintCursorX * scaleX),
            rect.y + (state->paintCursorY * scaleY),
            scaleX,
            scaleY
        };
        drawRectOutline(fb, width, cursor, COLOR_RED);
    }
}

static void resetMines(Win3DSState *state) {
    memset(state->mines, 0, sizeof(state->mines));
    state->minesLost = false;
    state->minesWon = false;
    state->minesStartTime = (u32)osGetTime();
    state->minesCursorRow = 0;
    state->minesCursorCol = 0;

    int placed = 0;
    while (placed < MINE_COUNT) {
        int row = rand() % MINE_ROWS;
        int col = rand() % MINE_COLS;
        if (state->mines[row][col].mine) {
            continue;
        }
        state->mines[row][col].mine = true;
        placed++;
    }

    for (int row = 0; row < MINE_ROWS; ++row) {
        for (int col = 0; col < MINE_COLS; ++col) {
            if (state->mines[row][col].mine) {
                continue;
            }

            int neighbors = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    if (dx == 0 && dy == 0) {
                        continue;
                    }
                    int nr = row + dy;
                    int nc = col + dx;
                    if (nr >= 0 && nr < MINE_ROWS && nc >= 0 && nc < MINE_COLS && state->mines[nr][nc].mine) {
                        neighbors++;
                    }
                }
            }

            state->mines[row][col].neighborCount = (u8)neighbors;
        }
    }
}

static void floodReveal(Win3DSState *state, int row, int col) {
    if (row < 0 || row >= MINE_ROWS || col < 0 || col >= MINE_COLS) {
        return;
    }

    MineCell *cell = &state->mines[row][col];
    if (cell->revealed || cell->flagged) {
        return;
    }

    cell->revealed = true;
    if (cell->neighborCount != 0 || cell->mine) {
        return;
    }

    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) {
                continue;
            }
            floodReveal(state, row + dy, col + dx);
        }
    }
}

static void revealMineCell(Win3DSState *state, int row, int col) {
    if (row < 0 || row >= MINE_ROWS || col < 0 || col >= MINE_COLS) {
        return;
    }

    MineCell *cell = &state->mines[row][col];
    if (cell->revealed || cell->flagged || state->minesLost || state->minesWon) {
        return;
    }

    cell->revealed = true;
    if (cell->mine) {
        state->minesLost = true;
        for (int r = 0; r < MINE_ROWS; ++r) {
            for (int c = 0; c < MINE_COLS; ++c) {
                if (state->mines[r][c].mine) {
                    state->mines[r][c].revealed = true;
                }
            }
        }
        return;
    }

    if (cell->neighborCount == 0) {
        floodReveal(state, row, col);
    }

    int hiddenSafe = 0;
    for (int r = 0; r < MINE_ROWS; ++r) {
        for (int c = 0; c < MINE_COLS; ++c) {
            if (!state->mines[r][c].mine && !state->mines[r][c].revealed) {
                hiddenSafe++;
            }
        }
    }
    state->minesWon = (hiddenSafe == 0);
}

static void toggleMineFlag(Win3DSState *state, int row, int col) {
    if (row < 0 || row >= MINE_ROWS || col < 0 || col >= MINE_COLS) {
        return;
    }

    MineCell *cell = &state->mines[row][col];
    if (cell->revealed || state->minesLost || state->minesWon) {
        return;
    }

    cell->flagged = !cell->flagged;
}

static int countMineFlags(Win3DSState *state) {
    int flags = 0;
    for (int row = 0; row < MINE_ROWS; ++row) {
        for (int col = 0; col < MINE_COLS; ++col) {
            if (state->mines[row][col].flagged) {
                flags++;
            }
        }
    }
    return flags;
}

static int getDesktopApps(Win3DSState *state, AppId *apps, int maxApps) {
    int count = 0;
    apps[count++] = APP_NOTES;
    if (state->isNew3DS && count < maxApps) {
        apps[count++] = APP_PAINT;
    }
    if (count < maxApps) {
        apps[count++] = APP_MINES;
    }
    if (state->isNew3DS && count < maxApps) {
        apps[count++] = APP_EXPLORE;
    }
    if (count < maxApps) {
        apps[count++] = APP_QUICKAPPS;
    }
    return count;
}

static const char *getAppLabel(AppId app) {
    switch (app) {
        case APP_NOTES: return "Notepad";
        case APP_PAINT: return "Paint";
        case APP_MINES: return "Mines";
        case APP_EXPLORE: return "Files";
        case APP_QUICKAPPS: return "Quick";
        default: return "";
    }
}

static Rect getDesktopIconRect(int index, int count) {
    int firstRowCount = count > 3 ? 3 : count;
    int secondRowCount = count > 3 ? (count - 3) : 0;
    int row = (count > 3 && index >= 3) ? 1 : 0;
    int rowIndex = row == 0 ? index : (index - 3);
    int itemsInRow = row == 0 ? firstRowCount : secondRowCount;
    int spacing = 74;
    int startX = (BOTTOM_WIDTH - (itemsInRow * spacing)) / 2;
    int y = row == 0 ? 60 : 136;
    return (Rect){startX + (rowIndex * spacing), y, 58, 54};
}

static bool isRootPath(const char *path) {
    return strcmp(path, "sdmc:/") == 0;
}

static void shortenExplorerName(char *dst, size_t dstSize, const char *src) {
    size_t len = strlen(src);
    if (len < dstSize) {
        snprintf(dst, dstSize, "%s", src);
        return;
    }

    if (dstSize < 5) {
        if (dstSize > 0) {
            dst[0] = '\0';
        }
        return;
    }

    snprintf(dst, dstSize, "%.12s...", src);
}

static void trimExplorerPath(char *path) {
    size_t len = strlen(path);
    while (len > 6 && path[len - 1] == '/') {
        path[len - 1] = '\0';
        len--;
    }
}

static bool hasExtension(const char *path, const char *ext) {
    size_t pathLen = strlen(path);
    size_t extLen = strlen(ext);
    if (pathLen < extLen) {
        return false;
    }

    for (size_t i = 0; i < extLen; ++i) {
        char a = path[pathLen - extLen + i];
        char b = ext[i];
        if (a >= 'A' && a <= 'Z') {
            a = (char)(a - 'A' + 'a');
        }
        if (b >= 'A' && b <= 'Z') {
            b = (char)(b - 'A' + 'a');
        }
        if (a != b) {
            return false;
        }
    }

    return true;
}

static void trimForLabel(char *dst, size_t dstSize, const char *src, size_t visibleChars) {
    size_t len = strlen(src);
    if (len < dstSize && len <= visibleChars) {
        snprintf(dst, dstSize, "%s", src);
        return;
    }

    if (dstSize < 5 || visibleChars < 4) {
        if (dstSize > 0) {
            dst[0] = '\0';
        }
        return;
    }

    snprintf(dst, dstSize, "%.*s...", (int)(visibleChars - 3), src);
}

static void setQuickStatus(Win3DSState *state, const char *status) {
    snprintf(state->quickStatus, sizeof(state->quickStatus), "%s", status);
}

static void setAudioStatus(Win3DSState *state, const char *status) {
    snprintf(state->audioStatus, sizeof(state->audioStatus), "%s", status);
}

static bool pathExists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

static bool isDirectoryPath(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool isSelfPath(const char *path) {
    const char *name = strrchr(path, '/');
    name = name ? name + 1 : path;
    return strcmp(name, "Win3DS.3dsx") == 0;
}

static void getFileStem(char *dst, size_t dstSize, const char *name) {
    const char *dot = strrchr(name, '.');
    size_t len = dot ? (size_t)(dot - name) : strlen(name);
    if (dstSize == 0) {
        return;
    }
    if (len >= dstSize) {
        len = dstSize - 1;
    }
    memcpy(dst, name, len);
    dst[len] = '\0';
}

static bool quickAppExists(Win3DSState *state, const char *path) {
    for (int i = 0; i < state->quickCount; ++i) {
        if (strcmp(state->quickEntries[i].path, path) == 0) {
            return true;
        }
    }
    return false;
}

static void addQuickAppEntry(Win3DSState *state, const char *displayName, const char *path) {
    if (state->quickCount >= QUICKAPPS_MAX_ENTRIES || isSelfPath(path) || quickAppExists(state, path)) {
        return;
    }

    QuickAppEntry *entry = &state->quickEntries[state->quickCount++];
    trimForLabel(entry->name, sizeof(entry->name), displayName, 18);
    snprintf(entry->path, sizeof(entry->path), "%s", path);
}

static bool joinPath(char *out, size_t outSize, const char *left, const char *right) {
    size_t leftLen = strlen(left);
    size_t rightLen = strlen(right);
    if (leftLen + 1 + rightLen + 1 > outSize) {
        return false;
    }

    memcpy(out, left, leftLen);
    out[leftLen] = '/';
    memcpy(out + leftLen + 1, right, rightLen);
    out[leftLen + 1 + rightLen] = '\0';
    return true;
}

static bool getBundle3dsxPath(char *out, size_t outSize, const char *dirPath, const char *dirName) {
    char candidate[320];
    size_t dirPathLen = strlen(dirPath);
    size_t dirNameLen = strlen(dirName);
    if (dirPathLen + 1 + dirNameLen + 7 <= sizeof(candidate)) {
        memcpy(candidate, dirPath, dirPathLen);
        candidate[dirPathLen] = '/';
        memcpy(candidate + dirPathLen + 1, dirName, dirNameLen);
        strcpy(candidate + dirPathLen + 1 + dirNameLen, ".3dsx");
        if (pathExists(candidate)) {
            snprintf(out, outSize, "%s", candidate);
            return true;
        }
    }

    if (joinPath(candidate, sizeof(candidate), dirPath, "boot.3dsx") && pathExists(candidate)) {
        snprintf(out, outSize, "%s", candidate);
        return true;
    }

    return false;
}

static void sortQuickApps(Win3DSState *state) {
    for (int i = 0; i < state->quickCount - 1; ++i) {
        for (int j = i + 1; j < state->quickCount; ++j) {
            if (strcmp(state->quickEntries[j].name, state->quickEntries[i].name) < 0) {
                QuickAppEntry tmp = state->quickEntries[i];
                state->quickEntries[i] = state->quickEntries[j];
                state->quickEntries[j] = tmp;
            }
        }
    }
}

static void scanQuickAppsDirectory(Win3DSState *state, const char *path, int depth) {
    DIR *dir = opendir(path);
    if (!dir) {
        return;
    }

    struct dirent *entry = NULL;
    while ((entry = readdir(dir)) && state->quickCount < QUICKAPPS_MAX_ENTRIES) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        char fullPath[320];
        if (!joinPath(fullPath, sizeof(fullPath), path, entry->d_name)) {
            continue;
        }

        if (isDirectoryPath(fullPath)) {
            char bundlePath[320];
            if (getBundle3dsxPath(bundlePath, sizeof(bundlePath), fullPath, entry->d_name)) {
                addQuickAppEntry(state, entry->d_name, bundlePath);
            } else if (depth < 2) {
                scanQuickAppsDirectory(state, fullPath, depth + 1);
            }
            continue;
        }

        if (!hasExtension(entry->d_name, ".3dsx")) {
            continue;
        }

        char stem[QUICKAPP_NAME_MAX];
        getFileStem(stem, sizeof(stem), entry->d_name);
        addQuickAppEntry(state, stem, fullPath);
    }

    closedir(dir);
}

static bool quickLoaderAvailable(void) {
    Handle hbldrHandle = 0;
    Result rc = svcConnectToPort(&hbldrHandle, "hb:ldr");
    if (R_SUCCEEDED(rc)) {
        svcCloseHandle(hbldrHandle);
        return true;
    }
    return false;
}

static void refreshQuickApps(Win3DSState *state) {
    int previousSelection = state->quickAppsSelected;
    state->quickCount = 0;
    state->quickAppsSelected = 0;
    state->quickLoaderAvailable = quickLoaderAvailable();

    scanQuickAppsDirectory(state, "sdmc:/3ds", 0);
    sortQuickApps(state);

    if (state->quickCount > 0) {
        state->quickAppsSelected = clampInt(previousSelection, 0, state->quickCount - 1);
    }

    if (state->quickCount <= 0) {
        setQuickStatus(state, "No .3dsx apps found in /3ds.");
    } else if (state->quickLoaderAvailable) {
        setQuickStatus(state, "A/touch launch  Y refresh");
    } else {
        setQuickStatus(state, "Rosalina hb:ldr not available.");
    }
}

static Result hbldrSetTarget(Handle hbldrHandle, const char *path) {
    u32 pathLen = (u32)strlen(path) + 1;
    u32 *cmdbuf = getThreadCommandBuffer();
    cmdbuf[0] = IPC_MakeHeader(2, 0, 2);
    cmdbuf[1] = IPC_Desc_StaticBuffer(pathLen, 0);
    cmdbuf[2] = (u32)path;

    Result rc = svcSendSyncRequest(hbldrHandle);
    if (R_SUCCEEDED(rc)) {
        rc = cmdbuf[1];
    }
    return rc;
}

static Result hbldrSetArgv(Handle hbldrHandle, const void *buffer, u32 size) {
    u32 *cmdbuf = getThreadCommandBuffer();
    cmdbuf[0] = IPC_MakeHeader(3, 0, 2);
    cmdbuf[1] = IPC_Desc_StaticBuffer(size, 1);
    cmdbuf[2] = (u32)buffer;

    Result rc = svcSendSyncRequest(hbldrHandle);
    if (R_SUCCEEDED(rc)) {
        rc = cmdbuf[1];
    }
    return rc;
}

static bool quickArgAdd(QuickArgData *args, const char *arg) {
    char *base = (char *)&args->buf[1];
    size_t used = (size_t)(args->dst - base);
    size_t capacity = sizeof(args->buf) - sizeof(u32);
    size_t argLen = strlen(arg) + 1;
    if (used + argLen > capacity) {
        return false;
    }

    memcpy(args->dst, arg, argLen);
    args->dst += argLen;
    args->buf[0]++;
    return true;
}

static bool launchQuickAppSelected(Win3DSState *state) {
    if (state->quickCount <= 0) {
        setQuickStatus(state, "No apps to launch.");
        return false;
    }

    if (!state->quickLoaderAvailable) {
        setQuickStatus(state, "Rosalina hb:ldr not available.");
        return false;
    }

    Handle hbldrHandle = 0;
    Result rc = svcConnectToPort(&hbldrHandle, "hb:ldr");
    if (R_FAILED(rc)) {
        setQuickStatus(state, "Could not reach hb:ldr.");
        return false;
    }

    QuickArgData args;
    memset(&args, 0, sizeof(args));
    args.dst = (char *)&args.buf[1];

    const char *path = state->quickEntries[state->quickAppsSelected].path;
    if (!quickArgAdd(&args, path)) {
        svcCloseHandle(hbldrHandle);
        setQuickStatus(state, "App path too long.");
        return false;
    }

    const char *targetPath = path;
    if (strncmp(targetPath, "sdmc:/", 6) == 0) {
        targetPath += 5;
    }

    rc = hbldrSetTarget(hbldrHandle, targetPath);
    if (R_SUCCEEDED(rc)) {
        rc = hbldrSetArgv(hbldrHandle, args.buf, (u32)sizeof(args.buf));
    }
    svcCloseHandle(hbldrHandle);

    if (R_FAILED(rc)) {
        setQuickStatus(state, "Launch failed.");
        return false;
    }

    state->shouldExit = true;
    return true;
}

static bool loadExplorerDirectory(Win3DSState *state, const char *path) {
    DIR *dir = opendir(path);
    if (!dir) {
        snprintf(state->explorerStatus, sizeof(state->explorerStatus), "Cannot open folder.");
        return false;
    }

    snprintf(state->explorerPath, sizeof(state->explorerPath), "%s", path);
    state->explorerCount = 0;
    state->explorerSelected = 0;
    state->explorerScroll = 0;

    if (!isRootPath(path) && state->explorerCount < EXPLORER_MAX_ENTRIES) {
        snprintf(state->explorerEntries[state->explorerCount].name, EXPLORER_NAME_MAX, "..");
        snprintf(state->explorerEntries[state->explorerCount].fullName, sizeof(state->explorerEntries[state->explorerCount].fullName), "..");
        state->explorerEntries[state->explorerCount].isDir = true;
        state->explorerCount++;
    }

    struct dirent *entry = NULL;
    while ((entry = readdir(dir)) && state->explorerCount < EXPLORER_MAX_ENTRIES) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        ExplorerEntry *dest = &state->explorerEntries[state->explorerCount];
        snprintf(dest->fullName, sizeof(dest->fullName), "%s", entry->d_name);
        shortenExplorerName(dest->name, sizeof(dest->name), entry->d_name);

        char fullPath[320];
        if (isRootPath(path)) {
            snprintf(fullPath, sizeof(fullPath), "%s%s", path, entry->d_name);
        } else {
            snprintf(fullPath, sizeof(fullPath), "%s/%s", path, entry->d_name);
        }

        struct stat st;
        dest->isDir = (stat(fullPath, &st) == 0) ? S_ISDIR(st.st_mode) : false;
        state->explorerCount++;
    }

    closedir(dir);
    snprintf(state->explorerStatus, sizeof(state->explorerStatus), "%s", state->explorerCount > 0 ? "A open  B up  X main" : "Folder empty");
    return true;
}

static void explorerGoParent(Win3DSState *state) {
    if (isRootPath(state->explorerPath)) {
        return;
    }

    char parent[256];
    snprintf(parent, sizeof(parent), "%s", state->explorerPath);
    trimExplorerPath(parent);
    char *slash = strrchr(parent, '/');
    if (!slash || slash < parent + 5) {
        snprintf(parent, sizeof(parent), "sdmc:/");
    } else {
        slash[0] = '\0';
    }
    loadExplorerDirectory(state, parent);
}

static void explorerOpenSelected(Win3DSState *state) {
    if (state->explorerCount <= 0) {
        return;
    }

    ExplorerEntry *entry = &state->explorerEntries[state->explorerSelected];
    if (strcmp(entry->name, "..") == 0) {
        explorerGoParent(state);
        return;
    }

    if (!entry->isDir) {
        char fullPath[320];
        if (isRootPath(state->explorerPath)) {
            snprintf(fullPath, sizeof(fullPath), "%s%s", state->explorerPath, entry->fullName);
        } else {
            snprintf(fullPath, sizeof(fullPath), "%s/%s", state->explorerPath, entry->fullName);
        }

        if (hasExtension(entry->fullName, ".txt")) {
            if (loadNotesFromFile(state, fullPath)) {
                state->app = APP_NOTES;
            }
            return;
        }

        if (hasExtension(entry->fullName, ".bmp")) {
            if (state->isNew3DS && loadPaintFromBmp(state, fullPath)) {
                state->app = APP_PAINT;
            } else if (!state->isNew3DS) {
                snprintf(state->explorerStatus, sizeof(state->explorerStatus), "BMP needs New 3DS Paint.");
            }
            return;
        }

        snprintf(state->explorerStatus, sizeof(state->explorerStatus), "Unsupported file.");
        return;
    }

    char fullPath[320];
    if (isRootPath(state->explorerPath)) {
        snprintf(fullPath, sizeof(fullPath), "%s%s", state->explorerPath, entry->fullName);
    } else {
        snprintf(fullPath, sizeof(fullPath), "%s/%s", state->explorerPath, entry->fullName);
    }
    loadExplorerDirectory(state, fullPath);
}

static void initState(Win3DSState *state) {
    memset(state, 0, sizeof(*state));
    state->app = APP_STARTUP;
    state->paintCursorX = PAINT_WIDTH / 2;
    state->paintCursorY = PAINT_HEIGHT / 2;
    state->paintColor = 1;
    state->paintEraseMode = false;
    state->quickAppsSelected = 0;
    clearPaint(state);
    setPaintStatus(state, "Touch draws. SELECT saves.");
    setNotesStatus(state, "R saves text.");
    resetMines(state);
    snprintf(state->explorerPath, sizeof(state->explorerPath), "sdmc:/");
    snprintf(state->explorerStatus, sizeof(state->explorerStatus), "Old 3DS mode.");
    setQuickStatus(state, "Scanning /3ds...");
    setAudioStatus(state, "Audio unavailable");
}

static Rect getPaintSwatchRect(int index) {
    return (Rect){92 + (index * 24), 196, 18, 18};
}

static Rect getPaintPenRect(void) {
    return (Rect){24, 58, 40, 24};
}

static Rect getPaintEraserRect(void) {
    return (Rect){24, 88, 40, 24};
}

static Rect getPaintClearRect(void) {
    return (Rect){24, 118, 40, 24};
}

static Rect getPaintSaveRect(void) {
    return (Rect){24, 148, 40, 24};
}

static Rect getQuickAppsTileRect(int index, int count) {
    int spacing = 48;
    int startX = 39 + ((QUICKAPPS_PAGE_SIZE - count) * (spacing / 2));
    return (Rect){startX + (index * spacing), 174, 36, 36};
}

static int getMineCellSize(void) {
    return MINE_BOARD_RECT.w / MINE_COLS;
}

static Color getMineNumberColor(u8 value) {
    switch (value) {
        case 1: return COLOR_BLUE;
        case 2: return COLOR_GREEN;
        case 3: return COLOR_RED;
        case 4: return COLOR_TITLE;
        case 5: return (Color){128, 0, 0};
        case 6: return (Color){0, 128, 128};
        case 7: return COLOR_BLACK;
        case 8: return COLOR_WINDOW_SHADOW;
        default: return COLOR_BLACK;
    }
}

static void drawDesktopIcon(u8 *fb, Rect rect, const char *label, AppId app) {
    drawIconBitmap(fb, BOTTOM_WIDTH, rect.x + 13, rect.y, getAppIconPixels(app));
    drawCenteredText(fb, BOTTOM_WIDTH, (Rect){rect.x - 8, rect.y + 34, rect.w + 16, 16}, label, COLOR_WHITE, 1);
}

static void getDesktopClockStrings(char *dateBuf, size_t dateBufSize, char *timeBuf, size_t timeBufSize) {
    time_t now = time(NULL);
    struct tm *localNow = localtime(&now);

    if (!localNow) {
        snprintf(dateBuf, dateBufSize, "Date unavailable");
        snprintf(timeBuf, timeBufSize, "Time unavailable");
        return;
    }

    strftime(dateBuf, dateBufSize, "%Y-%m-%d", localNow);
    strftime(timeBuf, timeBufSize, "%I:%M %p", localNow);
}

static void drawStartupTop(u8 *fb, Win3DSState *state) {
    int elapsed = clampInt((int)(osGetTime() - state->startupBeganAt), 0, STARTUP_DURATION_MS);
    int blocks = (elapsed * 12) / STARTUP_DURATION_MS;

    fillScreen(fb, TOP_WIDTH, COLOR_BLACK);
    fillRect(fb, TOP_WIDTH, (Rect){0, 0, TOP_WIDTH, SCREEN_HEIGHT}, COLOR_BLACK);
    drawWindowsFlag(fb, TOP_WIDTH, 120, 54);
    drawText(fb, TOP_WIDTH, 116, 116, "Microsoft", COLOR_WHITE, 1);
    drawText(fb, TOP_WIDTH, 108, 134, "Win3DS", COLOR_WHITE, 2);
    drawText(fb, TOP_WIDTH, 126, 170, "Version 1.0", COLOR_WHITE, 1);
    drawSunkenBox(fb, TOP_WIDTH, (Rect){116, 190, 168, 16}, COLOR_WINDOW_DARK);
    for (int i = 0; i < blocks; ++i) {
        fillRect(fb, TOP_WIDTH, (Rect){120 + (i * 12), 194, 8, 8}, COLOR_MENU);
    }
}

static void drawStartupBottom(u8 *fb, Win3DSState *state) {
    fillScreen(fb, BOTTOM_WIDTH, COLOR_BLACK);
    fillRect(fb, BOTTOM_WIDTH, (Rect){0, 0, BOTTOM_WIDTH, SCREEN_HEIGHT}, COLOR_BLACK);
    drawText(fb, BOTTOM_WIDTH, 72, 74, "Starting Win3DS...", COLOR_WHITE, 1);
    drawText(fb, BOTTOM_WIDTH, 40, 102, "Microsoft Win3DS V1.0", COLOR_WINDOW_LIGHT, 1);
    drawText(fb, BOTTOM_WIDTH, 48, 150, state->audioStatus, COLOR_WINDOW_LIGHT, 1);
    drawText(fb, BOTTOM_WIDTH, 94, 194, "A skips", COLOR_WHITE, 1);
}

static void drawDesktopTop(u8 *fb, Win3DSState *state) {
    char dateText[32];
    char timeText[32];
    const char *modelText = state->isNew3DS ? "New Nintendo 3DS" : "Nintendo 3DS";
    const char *profileText = state->isNew3DS ? "Enhanced profile" : "Standard profile";

    fillScreen(fb, TOP_WIDTH, COLOR_DESKTOP);
    drawWindowFrame(fb, TOP_WIDTH, (Rect){34, 24, 332, 190}, "About Win3DS", COLOR_TITLE);
    drawSunkenBox(fb, TOP_WIDTH, (Rect){54, 56, 292, 128}, COLOR_WINDOW_LIGHT);

    getDesktopClockStrings(dateText, sizeof(dateText), timeText, sizeof(timeText));

    drawText(fb, TOP_WIDTH, 72, 72, "Microsoft Win3DS", COLOR_BLACK, 1);
    drawText(fb, TOP_WIDTH, 72, 94, "Version 1.0.0", COLOR_BLACK, 1);
    drawText(fb, TOP_WIDTH, 72, 118, modelText, COLOR_BLACK, 1);
    drawText(fb, TOP_WIDTH, 72, 140, profileText, COLOR_BLACK, 1);
    drawText(fb, TOP_WIDTH, 72, 164, dateText, COLOR_BLACK, 1);
    drawText(fb, TOP_WIDTH, 224, 164, timeText, COLOR_BLACK, 1);
}

static void drawDesktopBottom(u8 *fb, Win3DSState *state) {
    AppId apps[5];
    int appCount = getDesktopApps(state, apps, 5);

    fillScreen(fb, BOTTOM_WIDTH, COLOR_DESKTOP);
    drawWindowFrame(fb, BOTTOM_WIDTH, (Rect){14, 18, 292, 204}, "Desktop", COLOR_TITLE);
    for (int i = 0; i < appCount; ++i) {
        Rect rect = getDesktopIconRect(i, appCount);
        drawDesktopIcon(fb, rect, getAppLabel(apps[i]), apps[i]);
    }
    fillRect(fb, BOTTOM_WIDTH, (Rect){20, 202, 280, 14}, COLOR_STATUS);
    drawRectOutline(fb, BOTTOM_WIDTH, (Rect){20, 202, 280, 14}, COLOR_WINDOW_SHADOW);
    drawText(fb, BOTTOM_WIDTH, 26, 205, "Win3DS Desktop", COLOR_BLACK, 1);
}

static void drawNotesTop(u8 *fb, Win3DSState *state) {
    fillScreen(fb, TOP_WIDTH, COLOR_DESKTOP);
    drawWindowFrame(fb, TOP_WIDTH, (Rect){18, 12, 364, 214}, "Notepad", COLOR_TITLE);
    drawMenuBar(fb, TOP_WIDTH, (Rect){24, 32, 352, 18}, "File   Edit   Search   Help");
    drawSunkenBox(fb, TOP_WIDTH, (Rect){30, 54, 340, 142}, COLOR_WHITE);
    drawWrappedText(fb, TOP_WIDTH, (Rect){38, 62, 324, 126}, state->notes, COLOR_BLACK, 1);
    fillRect(fb, TOP_WIDTH, (Rect){24, 202, 352, 18}, COLOR_STATUS);
    drawRectOutline(fb, TOP_WIDTH, (Rect){24, 202, 352, 18}, COLOR_WINDOW_SHADOW);
    drawText(fb, TOP_WIDTH, 30, 207, "B Bksp  R Save  SEL Caps  X Main", COLOR_BLACK, 1);
}

static void drawNotesBottom(u8 *fb, Win3DSState *state) {
    fillScreen(fb, BOTTOM_WIDTH, COLOR_DESKTOP);
    drawWindowFrame(fb, BOTTOM_WIDTH, (Rect){8, 8, 304, 224}, "Keyboard", COLOR_TITLE_ALT);
    fillRect(fb, BOTTOM_WIDTH, (Rect){14, 28, 292, 18}, COLOR_STATUS);
    drawRectOutline(fb, BOTTOM_WIDTH, (Rect){14, 28, 292, 18}, COLOR_WINDOW_SHADOW);
    drawText(fb, BOTTOM_WIDTH, 20, 33, state->notesStatus[0] ? state->notesStatus : (state->capsLock ? "CAPS LOCK ON" : "Touch keys to type"), COLOR_BLACK, 1);

    const int keyWidth = 26;
    const int keyHeight = 34;
    const int startX = 18;
    const int startY = 54;

    for (int row = 0; row < KEYBOARD_ROW_COUNT; ++row) {
        int len = (int)strlen(KEYBOARD_ROWS[row]);
        int xOffset = startX + ((10 - len) * (keyWidth / 2));
        for (int col = 0; col < len; ++col) {
            Rect keyRect = {xOffset + (col * keyWidth), startY + (row * (keyHeight + 4)), keyWidth - 2, keyHeight};
            char label[2] = {KEYBOARD_ROWS[row][col], '\0'};
            drawButton(fb, BOTTOM_WIDTH, keyRect, label, false);
        }
    }

    drawButton(fb, BOTTOM_WIDTH, (Rect){14, 196, 44, 24}, "Caps", state->capsLock);
    drawButton(fb, BOTTOM_WIDTH, (Rect){62, 196, 44, 24}, "Save", false);
    drawButton(fb, BOTTOM_WIDTH, (Rect){110, 196, 64, 24}, "Space", false);
    drawButton(fb, BOTTOM_WIDTH, (Rect){178, 196, 50, 24}, "Bksp", false);
    drawButton(fb, BOTTOM_WIDTH, (Rect){232, 196, 34, 24}, "NL", false);
    drawButton(fb, BOTTOM_WIDTH, (Rect){270, 196, 34, 24}, "Clr", false);
}

static void drawPaintTop(u8 *fb, Win3DSState *state) {
    fillScreen(fb, TOP_WIDTH, COLOR_DESKTOP);
    drawWindowFrame(fb, TOP_WIDTH, (Rect){24, 8, 352, 224}, "Paint", COLOR_TITLE);
    drawMenuBar(fb, TOP_WIDTH, (Rect){30, 28, 340, 18}, "File   Edit   View   Image   Colors   Help");
    drawPaintCanvas(fb, TOP_WIDTH, PAINT_PREVIEW_RECT, state, true);

    char label[64];
    snprintf(label, sizeof(label), "%s  Color %d", state->paintEraseMode ? "Eraser" : "Pen", state->paintColor + 1);
    fillRect(fb, TOP_WIDTH, (Rect){30, 206, 340, 18}, COLOR_STATUS);
    drawRectOutline(fb, TOP_WIDTH, (Rect){30, 206, 340, 18}, COLOR_WINDOW_SHADOW);
    drawText(fb, TOP_WIDTH, 36, 211, "A draw  B erase  L/R color  SELECT save", COLOR_BLACK, 1);
}

static void drawPaintBottom(u8 *fb, Win3DSState *state) {
    fillScreen(fb, BOTTOM_WIDTH, COLOR_DESKTOP);
    drawWindowFrame(fb, BOTTOM_WIDTH, (Rect){8, 8, 304, 224}, "Paint", COLOR_TITLE);
    drawMenuBar(fb, BOTTOM_WIDTH, (Rect){14, 28, 292, 16}, "File  Edit  View");
    drawSunkenBox(fb, BOTTOM_WIDTH, (Rect){18, 50, 54, 140}, COLOR_WINDOW);
    drawButton(fb, BOTTOM_WIDTH, getPaintPenRect(), "Pen", !state->paintEraseMode);
    drawButton(fb, BOTTOM_WIDTH, getPaintEraserRect(), "Eras", state->paintEraseMode);
    drawButton(fb, BOTTOM_WIDTH, getPaintClearRect(), "Clr", false);
    drawButton(fb, BOTTOM_WIDTH, getPaintSaveRect(), "Save", false);
    drawPaintCanvas(fb, BOTTOM_WIDTH, PAINT_CANVAS_RECT, state, false);

    for (int i = 0; i < PAINT_COLORS; ++i) {
        Rect swatch = getPaintSwatchRect(i);
        fillRect(fb, BOTTOM_WIDTH, swatch, PAINT_PALETTE[i]);
        drawRectOutline(fb, BOTTOM_WIDTH, swatch, (i == state->paintColor) ? COLOR_RED : COLOR_BLACK);
    }

    fillRect(fb, BOTTOM_WIDTH, (Rect){14, 216, 292, 12}, COLOR_STATUS);
    drawRectOutline(fb, BOTTOM_WIDTH, (Rect){14, 216, 292, 12}, COLOR_WINDOW_SHADOW);
    drawText(fb, BOTTOM_WIDTH, 18, 218, state->paintStatus, COLOR_BLACK, 1);
}

static void drawMineCell(u8 *fb, int row, int col, MineCell *cell, bool selected) {
    const int cellSize = getMineCellSize();
    Rect rect = {
        MINE_BOARD_RECT.x + (col * cellSize),
        MINE_BOARD_RECT.y + (row * cellSize),
        cellSize,
        cellSize
    };

    if (cell->revealed) {
        drawSunkenBox(fb, BOTTOM_WIDTH, rect, COLOR_WINDOW_LIGHT);

        if (cell->mine) {
            fillRect(fb, BOTTOM_WIDTH, (Rect){rect.x + 6, rect.y + 6, rect.w - 12, rect.h - 12}, COLOR_RED);
        } else if (cell->neighborCount > 0) {
            char digit[2] = {(char)('0' + cell->neighborCount), '\0'};
            drawCenteredText(fb, BOTTOM_WIDTH, rect, digit, getMineNumberColor(cell->neighborCount), 1);
        }
    } else {
        drawRaisedBox(fb, BOTTOM_WIDTH, rect, COLOR_WINDOW);
        if (cell->flagged) {
            drawCenteredText(fb, BOTTOM_WIDTH, rect, "F", COLOR_RED, 1);
        }
    }

    if (selected) {
        drawRectOutline(fb, BOTTOM_WIDTH, rect, COLOR_BLUE);
        drawRectOutline(fb, BOTTOM_WIDTH, (Rect){rect.x + 1, rect.y + 1, rect.w - 2, rect.h - 2}, COLOR_BLUE);
    }
}

static void drawMinesTop(u8 *fb, Win3DSState *state) {
    fillScreen(fb, TOP_WIDTH, COLOR_DESKTOP);
    drawWindowFrame(fb, TOP_WIDTH, (Rect){34, 22, 332, 194}, "Minesweeper", COLOR_TITLE);
    drawMenuBar(fb, TOP_WIDTH, (Rect){40, 42, 320, 18}, "Game   Help");

    char status[80];
    if (state->minesLost) {
        snprintf(status, sizeof(status), "Boom. Press Y for a new board.");
    } else if (state->minesWon) {
        snprintf(status, sizeof(status), "Field cleared. Press Y to play again.");
    } else {
        snprintf(status, sizeof(status), "Flags %d / %d", countMineFlags(state), MINE_COUNT);
    }

    drawSunkenBox(fb, TOP_WIDTH, (Rect){56, 76, 288, 78}, COLOR_WINDOW_LIGHT);
    drawText(fb, TOP_WIDTH, 68, 88, status, COLOR_BLACK, 1);
    drawText(fb, TOP_WIDTH, 68, 108, "Touch a cell to reveal.", COLOR_BLACK, 1);
    drawText(fb, TOP_WIDTH, 68, 126, "A reveal  B flag", COLOR_BLACK, 1);
    drawText(fb, TOP_WIDTH, 68, 144, "X = Main", COLOR_BLACK, 1);
    fillRect(fb, TOP_WIDTH, (Rect){40, 192, 320, 16}, COLOR_STATUS);
    drawRectOutline(fb, TOP_WIDTH, (Rect){40, 192, 320, 16}, COLOR_WINDOW_SHADOW);
    drawText(fb, TOP_WIDTH, 46, 196, "Y starts a fresh board.", COLOR_BLACK, 1);
}

static void drawMinesBottom(u8 *fb, Win3DSState *state) {
    char minesLeft[16];
    char timerText[16];
    int remainingMines = clampInt(MINE_COUNT - countMineFlags(state), -99, 999);
    int elapsed = clampInt((int)((osGetTime() - state->minesStartTime) / 1000), 0, 999);

    fillScreen(fb, BOTTOM_WIDTH, COLOR_DESKTOP);
    drawWindowFrame(fb, BOTTOM_WIDTH, (Rect){20, 8, 280, 224}, "Minesweeper", COLOR_TITLE);
    drawSunkenBox(fb, BOTTOM_WIDTH, (Rect){34, 26, 70, 16}, COLOR_BLACK);
    drawButton(fb, BOTTOM_WIDTH, (Rect){143, 24, 34, 20}, state->minesLost ? ":(" : (state->minesWon ? "B)" : ":)"), false);
    drawSunkenBox(fb, BOTTOM_WIDTH, (Rect){216, 26, 70, 16}, COLOR_BLACK);
    snprintf(minesLeft, sizeof(minesLeft), "%03d", remainingMines);
    snprintf(timerText, sizeof(timerText), "%03d", elapsed);
    drawText(fb, BOTTOM_WIDTH, 46, 30, minesLeft, COLOR_RED, 1);
    drawText(fb, BOTTOM_WIDTH, 228, 30, timerText, COLOR_RED, 1);
    drawSunkenBox(fb, BOTTOM_WIDTH, (Rect){MINE_BOARD_RECT.x - 4, MINE_BOARD_RECT.y - 4, MINE_BOARD_RECT.w + 8, MINE_BOARD_RECT.h + 8}, COLOR_WINDOW);
    for (int row = 0; row < MINE_ROWS; ++row) {
        for (int col = 0; col < MINE_COLS; ++col) {
            drawMineCell(fb, row, col, &state->mines[row][col], row == state->minesCursorRow && col == state->minesCursorCol);
        }
    }
}

static void drawExplorerTop(u8 *fb, Win3DSState *state) {
    fillScreen(fb, TOP_WIDTH, COLOR_DESKTOP);
    drawWindowFrame(fb, TOP_WIDTH, (Rect){18, 12, 364, 214}, "File Manager", COLOR_TITLE);
    drawMenuBar(fb, TOP_WIDTH, (Rect){24, 32, 352, 18}, "File   Disk   Tree   View   Options   Help");
    drawSunkenBox(fb, TOP_WIDTH, (Rect){30, 56, 340, 118}, COLOR_WHITE);
    drawText(fb, TOP_WIDTH, 40, 66, "Path", COLOR_BLACK, 1);
    drawWrappedText(fb, TOP_WIDTH, (Rect){40, 82, 320, 28}, state->explorerPath, COLOR_BLACK, 1);
    drawText(fb, TOP_WIDTH, 40, 122, "Selected", COLOR_BLACK, 1);
    if (state->explorerCount > 0) {
        drawText(fb, TOP_WIDTH, 40, 138, state->explorerEntries[state->explorerSelected].name, COLOR_BLACK, 1);
    } else {
        drawText(fb, TOP_WIDTH, 40, 138, "(empty)", COLOR_BLACK, 1);
    }
    fillRect(fb, TOP_WIDTH, (Rect){24, 184, 352, 18}, COLOR_STATUS);
    drawRectOutline(fb, TOP_WIDTH, (Rect){24, 184, 352, 18}, COLOR_WINDOW_SHADOW);
    drawText(fb, TOP_WIDTH, 30, 189, "A open  B up  X main", COLOR_BLACK, 1);
    fillRect(fb, TOP_WIDTH, (Rect){24, 204, 352, 18}, COLOR_STATUS);
    drawRectOutline(fb, TOP_WIDTH, (Rect){24, 204, 352, 18}, COLOR_WINDOW_SHADOW);
    drawText(fb, TOP_WIDTH, 30, 209, state->explorerStatus, COLOR_BLACK, 1);
}

static void drawExplorerBottom(u8 *fb, Win3DSState *state) {
    fillScreen(fb, BOTTOM_WIDTH, COLOR_DESKTOP);
    drawWindowFrame(fb, BOTTOM_WIDTH, (Rect){12, 8, 296, 224}, "File Manager", COLOR_TITLE);
    drawMenuBar(fb, BOTTOM_WIDTH, (Rect){18, 28, 284, 16}, "File  Disk  View");
    drawSunkenBox(fb, BOTTOM_WIDTH, (Rect){20, 48, 280, 166}, COLOR_WHITE);

    int visibleRows = 8;
    for (int i = 0; i < visibleRows; ++i) {
        int entryIndex = state->explorerScroll + i;
        if (entryIndex >= state->explorerCount) {
            break;
        }

        Rect rowRect = {24, 54 + (i * 18), 272, 16};
        if (entryIndex == state->explorerSelected) {
            fillRect(fb, BOTTOM_WIDTH, rowRect, COLOR_TITLE_ALT);
        }

        ExplorerEntry *entry = &state->explorerEntries[entryIndex];
        drawText(fb, BOTTOM_WIDTH, rowRect.x + 4, rowRect.y + 4, entry->isDir ? "[DIR]" : " FILE", entryIndex == state->explorerSelected ? COLOR_WHITE : COLOR_BLACK, 1);
        drawText(fb, BOTTOM_WIDTH, rowRect.x + 52, rowRect.y + 4, entry->name, entryIndex == state->explorerSelected ? COLOR_WHITE : COLOR_BLACK, 1);
    }

    fillRect(fb, BOTTOM_WIDTH, (Rect){20, 216, 280, 10}, COLOR_STATUS);
    drawRectOutline(fb, BOTTOM_WIDTH, (Rect){20, 216, 280, 10}, COLOR_WINDOW_SHADOW);
    drawText(fb, BOTTOM_WIDTH, 24, 217, "Touch or press A", COLOR_BLACK, 1);
}

static void drawQuickAppsTop(u8 *fb, Win3DSState *state) {
    fillScreen(fb, TOP_WIDTH, COLOR_DESKTOP);
    drawWindowFrame(fb, TOP_WIDTH, (Rect){24, 16, 352, 208}, "Win3DS QuickApps", COLOR_TITLE);
    drawMenuBar(fb, TOP_WIDTH, (Rect){30, 36, 340, 18}, "File   Refresh   Help");
    drawText(fb, TOP_WIDTH, 42, 66, state->quickLoaderAvailable ? "Homebrew launcher" : "App browser only", COLOR_BLACK, 1);
    drawText(fb, TOP_WIDTH, 42, 92, state->quickCount > 0 ? state->quickEntries[state->quickAppsSelected].name : "(no apps found)", COLOR_BLACK, 1);
    if (state->quickCount > 0) {
        drawWrappedText(fb, TOP_WIDTH, (Rect){42, 116, 252, 34}, state->quickEntries[state->quickAppsSelected].path, COLOR_BLACK, 1);
    }
    drawText(fb, TOP_WIDTH, 42, 162, "A launch  Y refresh", COLOR_BLACK, 1);
    drawText(fb, TOP_WIDTH, 42, 180, "D-pad browse  X home", COLOR_BLACK, 1);
    drawIconBitmap(fb, TOP_WIDTH, 304, 82, ICON_QUICKAPPS);
    fillRect(fb, TOP_WIDTH, (Rect){30, 202, 340, 14}, COLOR_STATUS);
    drawRectOutline(fb, TOP_WIDTH, (Rect){30, 202, 340, 14}, COLOR_WINDOW_SHADOW);
    drawText(fb, TOP_WIDTH, 36, 205, state->quickStatus, COLOR_BLACK, 1);
}

static void drawQuickAppsBottom(u8 *fb, Win3DSState *state) {
    int page = state->quickAppsSelected / QUICKAPPS_PAGE_SIZE;
    int start = page * QUICKAPPS_PAGE_SIZE;
    int appCount = state->quickCount - start;
    if (appCount > QUICKAPPS_PAGE_SIZE) {
        appCount = QUICKAPPS_PAGE_SIZE;
    }

    fillScreen(fb, BOTTOM_WIDTH, COLOR_BLACK);
    drawArgbBitmap(fb, BOTTOM_WIDTH, 32, 24, QUICKAPPS_BG_PIXELS, QUICKAPPS_BG_WIDTH, QUICKAPPS_BG_HEIGHT);

    for (int i = 0; i < appCount; ++i) {
        Rect tile = getQuickAppsTileRect(i, appCount);
        drawIconBitmap(fb, BOTTOM_WIDTH, tile.x + 2, tile.y + 2, ICON_QUICKAPPS);
        if (start + i == state->quickAppsSelected) {
            drawRectOutline(fb, BOTTOM_WIDTH, tile, COLOR_RED);
            drawRectOutline(fb, BOTTOM_WIDTH, (Rect){tile.x + 1, tile.y + 1, tile.w - 2, tile.h - 2}, COLOR_WHITE);
        }
    }

    if (state->quickCount > 0) {
        char pageText[24];
        snprintf(pageText, sizeof(pageText), "%d/%d", page + 1, (state->quickCount + QUICKAPPS_PAGE_SIZE - 1) / QUICKAPPS_PAGE_SIZE);
        drawText(fb, BOTTOM_WIDTH, 138, 212, pageText, COLOR_WHITE, 1);
    }
}

static void handleDesktopTouch(Win3DSState *state, touchPosition *touch) {
    AppId apps[5];
    int appCount = getDesktopApps(state, apps, 5);

    for (int i = 0; i < appCount; ++i) {
        if (pointInRect(touch->px, touch->py, getDesktopIconRect(i, appCount))) {
            state->app = apps[i];
            if (state->app == APP_QUICKAPPS) {
                refreshQuickApps(state);
            }
            return;
        }
    }
}

static void handleNotesTouch(Win3DSState *state, touchPosition *touch) {
    const int keyWidth = 26;
    const int keyHeight = 34;
    const int startX = 18;
    const int startY = 54;

    for (int row = 0; row < KEYBOARD_ROW_COUNT; ++row) {
        int len = (int)strlen(KEYBOARD_ROWS[row]);
        int xOffset = startX + ((10 - len) * (keyWidth / 2));
        for (int col = 0; col < len; ++col) {
            Rect keyRect = {xOffset + (col * keyWidth), startY + (row * (keyHeight + 4)), keyWidth - 2, keyHeight};
            if (pointInRect(touch->px, touch->py, keyRect)) {
                char ch = KEYBOARD_ROWS[row][col];
                if (!state->capsLock && ch >= 'A' && ch <= 'Z') {
                    ch = (char)(ch - 'A' + 'a');
                }
                appendNoteText(state, ch);
                return;
            }
        }
    }

    if (pointInRect(touch->px, touch->py, (Rect){14, 196, 44, 24})) {
        state->capsLock = !state->capsLock;
        setNotesStatus(state, state->capsLock ? "CAPS LOCK ON" : "caps off");
    } else if (pointInRect(touch->px, touch->py, (Rect){62, 196, 44, 24})) {
        saveNotesToFile(state);
    } else if (pointInRect(touch->px, touch->py, (Rect){110, 196, 64, 24})) {
        appendNoteText(state, ' ');
    } else if (pointInRect(touch->px, touch->py, (Rect){178, 196, 50, 24})) {
        backspaceNoteText(state);
    } else if (pointInRect(touch->px, touch->py, (Rect){232, 196, 34, 24})) {
        appendNoteText(state, '\n');
    } else if (pointInRect(touch->px, touch->py, (Rect){270, 196, 34, 24})) {
        state->notesLength = 0;
        state->notes[0] = '\0';
        setNotesStatus(state, "Note cleared.");
    }
}

static void handlePaintTouch(Win3DSState *state, touchPosition *touch) {
    if (pointInRect(touch->px, touch->py, getPaintPenRect())) {
        state->paintEraseMode = false;
        setPaintStatus(state, "Pen selected.");
        state->paintTouchActive = false;
        return;
    }

    if (pointInRect(touch->px, touch->py, getPaintEraserRect())) {
        state->paintEraseMode = true;
        setPaintStatus(state, "Eraser selected.");
        state->paintTouchActive = false;
        return;
    }

    if (pointInRect(touch->px, touch->py, getPaintClearRect())) {
        clearPaint(state);
        setPaintStatus(state, "Canvas cleared.");
        state->paintTouchActive = false;
        return;
    }

    if (pointInRect(touch->px, touch->py, getPaintSaveRect())) {
        savePaintAsBmp(state);
        state->paintTouchActive = false;
        return;
    }

    for (int i = 0; i < PAINT_COLORS; ++i) {
        Rect swatch = getPaintSwatchRect(i);
        if (pointInRect(touch->px, touch->py, swatch)) {
            state->paintColor = i;
            state->paintEraseMode = false;
            setPaintStatus(state, "Color selected.");
            state->paintTouchActive = false;
            return;
        }
    }

    if (pointInRect(touch->px, touch->py, PAINT_CANVAS_RECT)) {
        int canvasX = (touch->px - PAINT_CANVAS_RECT.x) / (PAINT_CANVAS_RECT.w / PAINT_WIDTH);
        int canvasY = (touch->py - PAINT_CANVAS_RECT.y) / (PAINT_CANVAS_RECT.h / PAINT_HEIGHT);
        int colorIndex = state->paintEraseMode ? 0 : state->paintColor;
        if (state->paintTouchActive) {
            paintLine(state, state->paintLastTouchX, state->paintLastTouchY, canvasX, canvasY, colorIndex);
        } else {
            paintAtCanvas(state, canvasX, canvasY, colorIndex);
        }
        state->paintTouchActive = true;
        state->paintLastTouchX = canvasX;
        state->paintLastTouchY = canvasY;
        setPaintStatus(state, state->paintEraseMode ? "Erasing..." : "Drawing...");
        return;
    }

    state->paintTouchActive = false;
}

static void handleMinesTouch(Win3DSState *state, touchPosition *touch) {
    if (!pointInRect(touch->px, touch->py, MINE_BOARD_RECT)) {
        return;
    }

    const int cellSize = getMineCellSize();
    int col = (touch->px - MINE_BOARD_RECT.x) / cellSize;
    int row = (touch->py - MINE_BOARD_RECT.y) / cellSize;
    state->minesCursorRow = clampInt(row, 0, MINE_ROWS - 1);
    state->minesCursorCol = clampInt(col, 0, MINE_COLS - 1);
    revealMineCell(state, state->minesCursorRow, state->minesCursorCol);
}

static void handleExplorerTouch(Win3DSState *state, touchPosition *touch) {
    Rect listRect = {20, 48, 280, 166};
    if (!pointInRect(touch->px, touch->py, listRect)) {
        return;
    }

    int row = (touch->py - 54) / 18;
    int entryIndex = state->explorerScroll + row;
    if (row < 0 || entryIndex < 0 || entryIndex >= state->explorerCount) {
        return;
    }

    state->explorerSelected = entryIndex;
    explorerOpenSelected(state);
}

static void handleQuickAppsTouch(Win3DSState *state, touchPosition *touch) {
    int page = state->quickAppsSelected / QUICKAPPS_PAGE_SIZE;
    int start = page * QUICKAPPS_PAGE_SIZE;
    int appCount = state->quickCount - start;
    if (appCount > QUICKAPPS_PAGE_SIZE) {
        appCount = QUICKAPPS_PAGE_SIZE;
    }

    for (int i = 0; i < appCount; ++i) {
        if (pointInRect(touch->px, touch->py, getQuickAppsTileRect(i, appCount))) {
            state->quickAppsSelected = start + i;
            launchQuickAppSelected(state);
            return;
        }
    }
}

static bool runStartupSequence(Win3DSState *state) {
    state->app = APP_STARTUP;
    state->startupBeganAt = (u32)osGetTime();

    while (aptMainLoop()) {
        hidScanInput();

        u32 downKeys = hidKeysDown();
        if (downKeys & KEY_START) {
            state->app = APP_DESKTOP;
            return false;
        }

        updateAudio(state);

        u32 elapsed = (u32)(osGetTime() - state->startupBeganAt);
        bool canSkip = elapsed > 700;
        bool finished = elapsed >= STARTUP_DURATION_MS;
        if (finished || (canSkip && (downKeys & KEY_A))) {
            state->app = APP_DESKTOP;
            return true;
        }

        u8 *topFb = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
        u8 *bottomFb = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
        drawStartupTop(topFb, state);
        drawStartupBottom(bottomFb, state);

        gfxFlushBuffers();
        gfxSwapBuffers();
        gspWaitForVBlank();
    }

    return false;
}

static void handleAppControls(Win3DSState *state, u32 keysDown, u32 keysHeld, bool touchPressed, bool touchHeld, touchPosition *touch) {
    if (state->app == APP_STARTUP) {
        bool skip = (keysDown & KEY_A) || (keysDown & KEY_B) || touchPressed;
        bool finished = (osGetTime() - state->startupBeganAt) >= STARTUP_DURATION_MS;
        if (skip || finished) {
            state->app = APP_DESKTOP;
        }
        return;
    }

    if (keysDown & KEY_X) {
        state->paintTouchActive = false;
        state->app = APP_DESKTOP;
        return;
    }

    switch (state->app) {
        case APP_STARTUP:
            break;

        case APP_DESKTOP:
            if (touchPressed) {
                handleDesktopTouch(state, touch);
            }
            break;

        case APP_NOTES:
            if (keysDown & KEY_B) {
                backspaceNoteText(state);
            }
            if (keysDown & KEY_R) {
                saveNotesToFile(state);
            }
            if (keysDown & KEY_Y) {
                state->notesLength = 0;
                state->notes[0] = '\0';
                setNotesStatus(state, "Note cleared.");
            }
            if (keysDown & KEY_SELECT) {
                state->capsLock = !state->capsLock;
                setNotesStatus(state, state->capsLock ? "CAPS LOCK ON" : "caps off");
            }
            if (touchPressed) {
                handleNotesTouch(state, touch);
            }
            break;

        case APP_PAINT:
            if (keysHeld & KEY_DUP) {
                state->paintCursorY = clampInt(state->paintCursorY - 1, 0, PAINT_HEIGHT - 1);
            }
            if (keysHeld & KEY_DDOWN) {
                state->paintCursorY = clampInt(state->paintCursorY + 1, 0, PAINT_HEIGHT - 1);
            }
            if (keysHeld & KEY_DLEFT) {
                state->paintCursorX = clampInt(state->paintCursorX - 1, 0, PAINT_WIDTH - 1);
            }
            if (keysHeld & KEY_DRIGHT) {
                state->paintCursorX = clampInt(state->paintCursorX + 1, 0, PAINT_WIDTH - 1);
            }
            if (keysDown & KEY_A) {
                paintAtCanvas(state, state->paintCursorX, state->paintCursorY, state->paintColor);
            }
            if (keysDown & KEY_B) {
                paintAtCanvas(state, state->paintCursorX, state->paintCursorY, 0);
            }
            if (keysDown & KEY_L) {
                state->paintColor = (state->paintColor + PAINT_COLORS - 1) % PAINT_COLORS;
                state->paintEraseMode = false;
                setPaintStatus(state, "Color changed.");
            }
            if (keysDown & KEY_R) {
                state->paintColor = (state->paintColor + 1) % PAINT_COLORS;
                state->paintEraseMode = false;
                setPaintStatus(state, "Color changed.");
            }
            if (keysDown & KEY_Y) {
                clearPaint(state);
                setPaintStatus(state, "Canvas cleared.");
            }
            if (keysDown & KEY_SELECT) {
                savePaintAsBmp(state);
            }
            if (touchPressed || touchHeld) {
                handlePaintTouch(state, touch);
            } else {
                state->paintTouchActive = false;
            }
            break;

        case APP_MINES:
            if (keysDown & KEY_DUP) {
                state->minesCursorRow = clampInt(state->minesCursorRow - 1, 0, MINE_ROWS - 1);
            }
            if (keysDown & KEY_DDOWN) {
                state->minesCursorRow = clampInt(state->minesCursorRow + 1, 0, MINE_ROWS - 1);
            }
            if (keysDown & KEY_DLEFT) {
                state->minesCursorCol = clampInt(state->minesCursorCol - 1, 0, MINE_COLS - 1);
            }
            if (keysDown & KEY_DRIGHT) {
                state->minesCursorCol = clampInt(state->minesCursorCol + 1, 0, MINE_COLS - 1);
            }
            if (keysDown & KEY_A) {
                revealMineCell(state, state->minesCursorRow, state->minesCursorCol);
            }
            if (keysDown & KEY_B) {
                toggleMineFlag(state, state->minesCursorRow, state->minesCursorCol);
            }
            if (keysDown & KEY_Y) {
                resetMines(state);
            }
            if (touchPressed) {
                handleMinesTouch(state, touch);
            }
            break;

        case APP_EXPLORE:
            if (state->explorerCount > 0) {
                if (keysDown & KEY_DUP) {
                    state->explorerSelected = clampInt(state->explorerSelected - 1, 0, state->explorerCount - 1);
                }
                if (keysDown & KEY_DDOWN) {
                    state->explorerSelected = clampInt(state->explorerSelected + 1, 0, state->explorerCount - 1);
                }
                if (state->explorerSelected < state->explorerScroll) {
                    state->explorerScroll = state->explorerSelected;
                }
                if (state->explorerSelected >= state->explorerScroll + 8) {
                    state->explorerScroll = state->explorerSelected - 7;
                }
                if (keysDown & KEY_A) {
                    explorerOpenSelected(state);
                }
            }
            if (keysDown & KEY_B) {
                explorerGoParent(state);
            }
            if (touchPressed) {
                handleExplorerTouch(state, touch);
            }
            break;

        case APP_QUICKAPPS: {
            if (state->quickCount > 0) {
                if (keysDown & KEY_DLEFT) {
                    state->quickAppsSelected = clampInt(state->quickAppsSelected - 1, 0, state->quickCount - 1);
                }
                if (keysDown & KEY_DRIGHT) {
                    state->quickAppsSelected = clampInt(state->quickAppsSelected + 1, 0, state->quickCount - 1);
                }
                if (keysDown & KEY_DUP) {
                    state->quickAppsSelected = clampInt(state->quickAppsSelected - QUICKAPPS_PAGE_SIZE, 0, state->quickCount - 1);
                }
                if (keysDown & KEY_DDOWN) {
                    state->quickAppsSelected = clampInt(state->quickAppsSelected + QUICKAPPS_PAGE_SIZE, 0, state->quickCount - 1);
                }
                if (keysDown & KEY_A) {
                    launchQuickAppSelected(state);
                }
            }
            if (keysDown & KEY_Y) {
                refreshQuickApps(state);
            }
            if (touchPressed) {
                handleQuickAppsTouch(state, touch);
            }
            break;
        }
    }
}

static void renderFrame(Win3DSState *state, u8 *topFb, u8 *bottomFb) {
    switch (state->app) {
        case APP_STARTUP:
            drawStartupTop(topFb, state);
            drawStartupBottom(bottomFb, state);
            break;
        case APP_DESKTOP:
            drawDesktopTop(topFb, state);
            drawDesktopBottom(bottomFb, state);
            break;
        case APP_NOTES:
            drawNotesTop(topFb, state);
            drawNotesBottom(bottomFb, state);
            break;
        case APP_PAINT:
            drawPaintTop(topFb, state);
            drawPaintBottom(bottomFb, state);
            break;
        case APP_MINES:
            drawMinesTop(topFb, state);
            drawMinesBottom(bottomFb, state);
            break;
        case APP_EXPLORE:
            drawExplorerTop(topFb, state);
            drawExplorerBottom(bottomFb, state);
            break;
        case APP_QUICKAPPS:
            drawQuickAppsTop(topFb, state);
            drawQuickAppsBottom(bottomFb, state);
            break;
    }
}

int main(void) {
    gfxInitDefault();

    srand((unsigned int)osGetTime());

    Win3DSState state;
    initState(&state);
    initAudio(&state);
    APT_CheckNew3DS(&state.isNew3DS);
    refreshQuickApps(&state);
    if (state.isNew3DS) {
        loadExplorerDirectory(&state, "sdmc:/");
    } else {
        snprintf(state.explorerStatus, sizeof(state.explorerStatus), "%s", "File Manager requires New 3DS.");
    }
    if (!runStartupSequence(&state)) {
        shutdownAudio(&state);
        gfxExit();
        return 0;
    }

    while (aptMainLoop()) {
        hidScanInput();

        u32 downKeys = hidKeysDown();
        u32 heldKeys = hidKeysHeld();

        if (downKeys & KEY_START) {
            break;
        }

        touchPosition touch;
        memset(&touch, 0, sizeof(touch));
        bool touchPressed = (downKeys & KEY_TOUCH) != 0;
        bool touchHeld = (heldKeys & KEY_TOUCH) != 0;
        if (touchPressed || touchHeld) {
            hidTouchRead(&touch);
        }

        updateAudio(&state);
        handleAppControls(&state, downKeys, heldKeys, touchPressed, touchHeld, &touch);
        if (state.shouldExit) {
            break;
        }

        u8 *topFb = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
        u8 *bottomFb = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
        renderFrame(&state, topFb, bottomFb);

        gfxFlushBuffers();
        gfxSwapBuffers();
        gspWaitForVBlank();
    }

    shutdownAudio(&state);
    gfxExit();
    return 0;
}
