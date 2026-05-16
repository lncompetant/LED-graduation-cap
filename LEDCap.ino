/*
 * ESP32 HUB75 RGB LED Matrix — Animation Controller
 * ===================================================
 * Library: ESP32-HUB75-MatrixPanel-DMA
 *   https://github.com/mrfaptastic/ESP32-HUB75-MatrixPanel-DMA
 *
 * Install via Arduino Library Manager:
 *   "ESP32 HUB75 LED MATRIX PANEL DMA Display"
 *
 * Default wiring (GPIO) — change PINS below if needed:
 *   R1=25  G1=26  B1=27
 *   R2=14  G2=12  B2=13
 *   A=23   B=19   C=5   D=17  E=18   (E is required for 64-row panels!)
 *   LAT=4  OE=15  CLK=16
 *
 * Button wiring (active LOW with internal pull-up):
 *   NEXT_BTN_PIN=34  — cycle to next animation
 *
 * HOW TO ADD YOUR OWN ANIMATION
 * ------------------------------
 * 1. Write a function: void myAnim(MatrixPanel_I2S_DMA* mx, uint32_t t)
 *    - mx   → the display object
 *    - t    → milliseconds since the animation was selected (resets each switch)
 * 2. Draw using: mx->drawPixel(x,y,r,g,b) or mx->fillScreen(color)
 *    You can use mx->color565(r,g,b) to create colors.
 * 3. Add a pointer to the animations[] array at the bottom.
 * 4. Update NUM_ANIMATIONS to match the total count.
 *
 * Each animation is called every FRAME_DELAY_MS milliseconds.
 * t advances with each call so you can drive movement.
 */

#include <Arduino.h>
#include <ESP32-HUB75-MatrixPanel-DMA.h>

// ─── Panel Configuration ──────────────────────────────────────────────────────
#define PANEL_WIDTH   64
#define PANEL_HEIGHT  64
#define CHAIN_LENGTH  1     // number of panels daisy-chained

// ─── Timing ──────────────────────────────────────────────────────────────────
#define FRAME_DELAY_MS  30  // ~33 fps

// ─── Button ──────────────────────────────────────────────────────────────────
#define NEXT_BTN_PIN  34    // GPIO34 is input-only on most ESP32 boards

// ─── Panel object ────────────────────────────────────────────────────────────
HUB75_I2S_CFG mxconfig(PANEL_WIDTH, PANEL_HEIGHT, CHAIN_LENGTH);
MatrixPanel_I2S_DMA *mx = nullptr;

// ─── Animation state ─────────────────────────────────────────────────────────
uint8_t  currentAnim  = 0;
uint32_t animStart    = 0;   // millis() when current anim was selected

// ─────────────────────────────────────────────────────────────────────────────
//  ANIMATION FUNCTIONS
//  Signature: void animName(MatrixPanel_I2S_DMA* mx, uint32_t t)
//  t = milliseconds since this animation was selected
// ─────────────────────────────────────────────────────────────────────────────

// ── 1. Rainbow Plasma ────────────────────────────────────────────────────────
void animPlasma(MatrixPanel_I2S_DMA* mx, uint32_t t) {
    float time = t * 0.001f;
    for (int y = 0; y < PANEL_HEIGHT; y++) {
        for (int x = 0; x < PANEL_WIDTH; x++) {
            float v = sinf(x * 0.3f + time * 2.0f)
                    + sinf(y * 0.3f + time * 1.5f)
                    + sinf((x + y) * 0.2f + time)
                    + sinf(sqrtf((float)(x*x + y*y)) * 0.3f + time * 0.8f);
            v = (v + 4.0f) / 8.0f; // normalise 0..1
            uint8_t r = (uint8_t)(sinf(v * PI * 2.0f)               * 127 + 128);
            uint8_t g = (uint8_t)(sinf(v * PI * 2.0f + PI * 2/3.0f) * 127 + 128);
            uint8_t b = (uint8_t)(sinf(v * PI * 2.0f + PI * 4/3.0f) * 127 + 128);
            mx->drawPixelRGB888(x, y, r, g, b);
        }
    }
}

// ── 2. Bouncing Ball ────────────────────────────────────────────────────────
struct Ball {
    float x, y, vx, vy;
    uint8_t r, g, b;
};
static Ball balls[5] = {
    {10, 8,  0.9f,  0.7f, 255,  60,  60},
    {30, 15, -0.8f, 0.9f,  60, 255,  60},
    {50, 5,  0.6f, -0.8f,  60,  60, 255},
    {20, 25, -0.7f,-0.6f, 255, 255,   0},
    {40, 20, 0.5f,  0.8f, 255,   0, 255},
};

void animBalls(MatrixPanel_I2S_DMA* mx, uint32_t t) {
    mx->fillScreen(0);
    for (int i = 0; i < 5; i++) {
        balls[i].x += balls[i].vx;
        balls[i].y += balls[i].vy;
        if (balls[i].x < 0 || balls[i].x >= PANEL_WIDTH)  balls[i].vx *= -1;
        if (balls[i].y < 0 || balls[i].y >= PANEL_HEIGHT) balls[i].vy *= -1;
        balls[i].x = constrain(balls[i].x, 0, PANEL_WIDTH  - 1);
        balls[i].y = constrain(balls[i].y, 0, PANEL_HEIGHT - 1);
        mx->drawPixelRGB888((int)balls[i].x, (int)balls[i].y,
                            balls[i].r, balls[i].g, balls[i].b);
        // draw a cross halo for visibility
        int ix = (int)balls[i].x, iy = (int)balls[i].y;
        if (ix>0)              mx->drawPixelRGB888(ix-1,iy, balls[i].r/2, balls[i].g/2, balls[i].b/2);
        if (ix<PANEL_WIDTH-1)  mx->drawPixelRGB888(ix+1,iy, balls[i].r/2, balls[i].g/2, balls[i].b/2);
        if (iy>0)              mx->drawPixelRGB888(ix,iy-1, balls[i].r/2, balls[i].g/2, balls[i].b/2);
        if (iy<PANEL_HEIGHT-1) mx->drawPixelRGB888(ix,iy+1, balls[i].r/2, balls[i].g/2, balls[i].b/2);
    }
}

// ── 3. Matrix Rain ──────────────────────────────────────────────────────────
static uint8_t  rainHead[PANEL_WIDTH];   // y position of the bright head
static uint8_t  rainLen [PANEL_WIDTH];   // length of each trail
static uint8_t  rainSpd [PANEL_WIDTH];   // speed counter (lower = faster)
static uint8_t  rainCnt [PANEL_WIDTH];   // countdown to next step
static bool     rainInit = false;

void animMatrixRain(MatrixPanel_I2S_DMA* mx, uint32_t t) {
    if (!rainInit) {
        rainInit = true;
        for (int x = 0; x < PANEL_WIDTH; x++) {
            rainHead[x] = random(PANEL_HEIGHT);
            rainLen [x] = random(6, PANEL_HEIGHT);
            rainSpd [x] = random(1, 4);
            rainCnt [x] = random(rainSpd[x]);
        }
    }
    // Dim the whole screen slightly each frame (persistence effect)
    // We redraw from a fade buffer by blending; simpler: just overdraw faded
    // For a simple approach: clear & redraw trails each frame
    mx->fillScreen(0);
    for (int x = 0; x < PANEL_WIDTH; x++) {
        rainCnt[x]--;
        if (rainCnt[x] == 0) {
            rainCnt[x] = rainSpd[x];
            rainHead[x] = (rainHead[x] + 1) % PANEL_HEIGHT;
        }
        int head = rainHead[x];
        // Draw trail (fading green)
        for (int i = 0; i < rainLen[x]; i++) {
            int y = ((head - i) + PANEL_HEIGHT * 2) % PANEL_HEIGHT;
            float brightness = 1.0f - (float)i / rainLen[x];
            uint8_t g = (uint8_t)(brightness * brightness * 220);
            if (i == 0) {
                mx->drawPixelRGB888(x, y, 200, 255, 200); // bright white head
            } else {
                mx->drawPixelRGB888(x, y, 0, g, 0);
            }
        }
    }
}

// ── 4. Fire Effect ──────────────────────────────────────────────────────────
static uint8_t fireGrid[PANEL_HEIGHT + 2][PANEL_WIDTH];

void animFire(MatrixPanel_I2S_DMA* mx, uint32_t t) {
    // Seed bottom row
    for (int x = 0; x < PANEL_WIDTH; x++) {
        fireGrid[PANEL_HEIGHT][x]   = random(160, 255);
        fireGrid[PANEL_HEIGHT+1][x] = 255;
    }
    // Spread upward
    for (int y = 0; y < PANEL_HEIGHT; y++) {
        for (int x = 0; x < PANEL_WIDTH; x++) {
            int sum = fireGrid[y+1][(x-1+PANEL_WIDTH) % PANEL_WIDTH]
                    + fireGrid[y+1][x]
                    + fireGrid[y+1][(x+1) % PANEL_WIDTH]
                    + fireGrid[y+2][x];
            fireGrid[y][x] = (uint8_t)max(0, (sum / 4) - random(0, 12));
        }
    }
    // Draw
    for (int y = 0; y < PANEL_HEIGHT; y++) {
        for (int x = 0; x < PANEL_WIDTH; x++) {
            uint8_t v = fireGrid[y][x];
            uint8_t r, g, b;
            if (v > 200)      { r=255; g=255;    b=v-200; }
            else if (v > 128) { r=255; g=(v-128)*2; b=0; }
            else              { r=v*2; g=0;       b=0; }
            mx->drawPixelRGB888(x, y, r, g, b);
        }
    }
}

// ── 5. Starfield ────────────────────────────────────────────────────────────
struct Star { float x, y, z; };
static Star stars[80];
static bool starsInit = false;

void animStarfield(MatrixPanel_I2S_DMA* mx, uint32_t t) {
    if (!starsInit) {
        starsInit = true;
        for (int i = 0; i < 80; i++) {
            stars[i] = { (float)random(-32,32), (float)random(-16,16), (float)random(1,64) };
        }
    }
    mx->fillScreen(0);
    float speed = 0.4f;
    for (int i = 0; i < 80; i++) {
        stars[i].z -= speed;
        if (stars[i].z <= 0) {
            stars[i] = { (float)random(-32,32), (float)random(-16,16), 64.0f };
        }
        float sx = (stars[i].x / stars[i].z) * PANEL_WIDTH  + PANEL_WIDTH/2;
        float sy = (stars[i].y / stars[i].z) * PANEL_HEIGHT + PANEL_HEIGHT/2;
        if (sx < 0 || sx >= PANEL_WIDTH || sy < 0 || sy >= PANEL_HEIGHT) {
            stars[i].z = 64.0f;
            continue;
        }
        uint8_t bright = (uint8_t)((1.0f - stars[i].z/64.0f) * 255);
        mx->drawPixelRGB888((int)sx, (int)sy, bright, bright, bright);
    }
}

// ── 6. Scrolling Rainbow Sine ────────────────────────────────────────────────
void animRainbowSine(MatrixPanel_I2S_DMA* mx, uint32_t t) {
    mx->fillScreen(0);
    float phase = t * 0.003f;
    for (int x = 0; x < PANEL_WIDTH; x++) {
        float hue = fmod((float)x / PANEL_WIDTH + phase, 1.0f);
        // HSV → RGB (S=1, V=1)
        int h6 = (int)(hue * 6);
        float f  = hue * 6 - h6;
        uint8_t q = (uint8_t)((1-f)*255);
        uint8_t t8= (uint8_t)(f*255);
        uint8_t r,g,b;
        switch (h6 % 6) {
            case 0: r=255; g=t8;  b=0;   break;
            case 1: r=q;   g=255; b=0;   break;
            case 2: r=0;   g=255; b=t8;  break;
            case 3: r=0;   g=q;   b=255; break;
            case 4: r=t8;  g=0;   b=255; break;
            default:r=255; g=0;   b=q;   break;
        }
        int midY = PANEL_HEIGHT/2;
        int amplitude = PANEL_HEIGHT/2 - 1;
        int yOffset = (int)(sinf(x * 0.25f + phase * 3.0f) * amplitude);
        for (int w = -1; w <= 1; w++) {
            int py = midY + yOffset + w;
            if (py >= 0 && py < PANEL_HEIGHT) {
                mx->drawPixelRGB888(x, py, r, g, b);
            }
        }
    }
}

void animDisplayImage(MatrixPanel_I2S_DMA* mx, uint32_t t) {
    switch(selectedImage) {
        case 0:  // Stevens Logo 
            for (int y = 0; y < PANEL_HEIGHT; y++) {
                for (int x = 0; x < PANEL_WIDTH; x++) {
                    int index = y * PANEL_WIDTH + x;
                    
                    uint16_t color = pgm_read_word(&(StevensLogo[index]));
                    
                    // Extract individual R, G, B channels from RGB565 format
                    uint8_t r = ((color >> 11) & 0x1F) << 3;
                    uint8_t g = ((color >> 5)  & 0x3F) << 2;
                    uint8_t b = (color         & 0x1F) << 3;
                    
                    mx->drawPixelRGB888(x, y, r, g, b);
                } 
            } 
            break;
        case 1:
            break;
        default:
            mx->fillScreen(0);
            break;
    }
}

// ── 8. YOUR ANIMATION TEMPLATE ───────────────────────────────────────────────
/*
void animMyCustom(MatrixPanel_I2S_DMA* mx, uint32_t t) {
    // t is milliseconds since this animation was activated
    // Use t to drive time-based movement and color changes.

    mx->fillScreen(0);   // clear

    // Example: single moving pixel
    int x = (t / 50) % PANEL_WIDTH;
    int y = PANEL_HEIGHT / 2;
    mx->drawPixelRGB888(x, y, 255, 128, 0);
}
*/

// ── 8. Shoutout Marquee ──────────────────────────────────────────────────────
// Scrolls "Shout out to my Friends  Gabbi  Rushali  Tegan  Juliet" across the
// panel. Each name is drawn in its own rainbow color. Uses the built-in Adafruit
// GFX 5×7 font (1 pixel spacing), so each character is 6px wide × 8px tall.
// The text scrolls right-to-left at SHOUT_SCROLL_SPEED pixels per second.

#define SHOUT_SCROLL_SPEED  30   // pixels per second — increase to scroll faster
#define SHOUT_CHAR_W         6   // 5px glyph + 1px gap (default GFX font)
#define SHOUT_CHAR_H         8

// Segments: { text, R, G, B }
struct ShoutSeg { const char* text; uint8_t r, g, b; };
static const ShoutSeg shoutSegs[] = {
    { "Shout out to my Friends  ", 255, 255, 255 },
    { "Gabbi  ",   255,  80, 180 },   // pink
    { "Rushali  ", 255, 160,   0 },   // orange
    { "Tegan  ",    80, 220, 120 },   // green
    { "Juliet",   120, 180, 255 },    // sky blue
};
static const uint8_t NUM_SEGS = sizeof(shoutSegs) / sizeof(shoutSegs[0]);

// Pre-compute total pixel width of the full message
static int shoutTotalW = -1;
static void shoutComputeWidth() {
    if (shoutTotalW >= 0) return;
    shoutTotalW = 0;
    for (uint8_t s = 0; s < NUM_SEGS; s++)
        shoutTotalW += strlen(shoutSegs[s].text) * SHOUT_CHAR_W;
}

// Tiny 5×7 pixel font — uppercase + space only (enough for our message).
// Each entry is 5 bytes, one per column, LSB = top row.
static const uint8_t font5x7[][5] PROGMEM = {
/*SP*/  {0x00,0x00,0x00,0x00,0x00},
/*!*/   {0x00,0x00,0x5F,0x00,0x00},
/*A*/   {0x7E,0x11,0x11,0x11,0x7E},
/*B*/   {0x7F,0x49,0x49,0x49,0x36},
/*C*/   {0x3E,0x41,0x41,0x41,0x22},
/*D*/   {0x7F,0x41,0x41,0x41,0x3E},
/*E*/   {0x7F,0x49,0x49,0x49,0x41},
/*F*/   {0x7F,0x09,0x09,0x09,0x01},
/*G*/   {0x3E,0x41,0x49,0x49,0x7A},
/*H*/   {0x7F,0x08,0x08,0x08,0x7F},
/*I*/   {0x00,0x41,0x7F,0x41,0x00},
/*J*/   {0x20,0x40,0x41,0x3F,0x01},
/*K*/   {0x7F,0x08,0x14,0x22,0x41},
/*L*/   {0x7F,0x40,0x40,0x40,0x40},
/*M*/   {0x7F,0x02,0x04,0x02,0x7F},
/*N*/   {0x7F,0x04,0x08,0x10,0x7F},
/*O*/   {0x3E,0x41,0x41,0x41,0x3E},
/*P*/   {0x7F,0x09,0x09,0x09,0x06},
/*Q*/   {0x3E,0x41,0x51,0x21,0x5E},
/*R*/   {0x7F,0x09,0x19,0x29,0x46},
/*S*/   {0x46,0x49,0x49,0x49,0x31},
/*T*/   {0x01,0x01,0x7F,0x01,0x01},
/*U*/   {0x3F,0x40,0x40,0x40,0x3F},
/*V*/   {0x1F,0x20,0x40,0x20,0x1F},
/*W*/   {0x3F,0x40,0x38,0x40,0x3F},
/*X*/   {0x63,0x14,0x08,0x14,0x63},
/*Y*/   {0x03,0x04,0x78,0x04,0x03},
/*Z*/   {0x61,0x51,0x49,0x45,0x43},
};

// Map a character to its font index
static int8_t charToIdx(char c) {
    if (c == ' ') return 0;
    if (c == '!') return 1;
    c = toupper(c);
    if (c >= 'A' && c <= 'Z') return c - 'A' + 2;
    return 0; // unknown → space
}

// Draw one character column at panel x position
static void drawCharCol(MatrixPanel_I2S_DMA* mx, int px, int col,
                        uint8_t idx, uint8_t r, uint8_t g, uint8_t b) {
    if (px < 0 || px >= PANEL_WIDTH) return;
    uint8_t colBits = pgm_read_byte(&font5x7[idx][col]);
    int yStart = (PANEL_HEIGHT - SHOUT_CHAR_H) / 2; // vertically centered
    for (int bit = 0; bit < 7; bit++) {
        if (colBits & (1 << bit))
            mx->drawPixelRGB888(px, yStart + bit, r, g, b);
    }
}

void animShoutout(MatrixPanel_I2S_DMA* mx, uint32_t t) {
    shoutComputeWidth();

    mx->fillScreen(0);

    // How far we've scrolled (pixels). Start off-screen right, loop when gone.
    int scrollPx = (int)(t * SHOUT_SCROLL_SPEED / 1000) % (shoutTotalW + PANEL_WIDTH);
    // x pixel where the message starts (moves left over time)
    int msgX = PANEL_WIDTH - scrollPx;

    int curX = msgX;
    for (uint8_t s = 0; s < NUM_SEGS; s++) {
        const char* str = shoutSegs[s].text;
        uint8_t r = shoutSegs[s].r, g = shoutSegs[s].g, b = shoutSegs[s].b;

        // Subtle sparkle: pulse brightness with time
        float pulse = 0.75f + 0.25f * sinf(t * 0.003f + s * 1.1f);
        r = (uint8_t)(r * pulse);
        g = (uint8_t)(g * pulse);
        b = (uint8_t)(b * pulse);

        for (int ci = 0; str[ci]; ci++) {
            int8_t idx = charToIdx(str[ci]);
            for (int col = 0; col < 5; col++) {
                drawCharCol(mx, curX + col, col, idx, r, g, b);
            }
            curX += SHOUT_CHAR_W;
        }
    }
}

// ── 9. Spinning Star — "Class of 2026" ───────────────────────────────────────
// Draws a filled, spinning 5-point star that cycles through gold/yellow hues,
// then overlays "Class of" on row 1 and "2026" on row 2 in white using the
// shared 5×7 font. The star is sized to nearly fill the 64×64 panel.

// Draw a line between two pixel coords (Bresenham)
static void starLine(MatrixPanel_I2S_DMA* mx, int x0,int y0,int x1,int y1,uint8_t r,uint8_t g,uint8_t b){
    int dx=abs(x1-x0), dy=abs(y1-y0);
    int sx=x0<x1?1:-1, sy=y0<y1?1:-1;
    int err=dx-dy;
    while(true){
        mx->drawPixelRGB888(x0,y0,r,g,b);
        if(x0==x1&&y0==y1) break;
        int e2=2*err;
        if(e2>-dy){err-=dy;x0+=sx;}
        if(e2< dx){err+=dx;y0+=sy;}
    }
}

// Fill a triangle (flat scanline)
static void fillTri(MatrixPanel_I2S_DMA* mx,
                    float ax,float ay,float bx,float by,float cx,float cy,
                    uint8_t r,uint8_t g,uint8_t b){
    // Sort by y
    if(ay>by){float tx=ax;ax=bx;bx=tx;float ty=ay;ay=by;by=ty;}
    if(ay>cy){float tx=ax;ax=cx;cx=tx;float ty=ay;ay=cy;cy=ty;}
    if(by>cy){float tx=bx;bx=cx;cx=tx;float ty=by;by=cy;cy=ty;}
    int y0=(int)ay, y1=(int)by, y2=(int)cy;
    for(int y=y0;y<=y2;y++){
        float t1=(y2>y0)?(float)(y-y0)/(y2-y0):0;
        float xa=ax+(cx-ax)*t1;
        float xb;
        if(y<=y1){
            float t2=(y1>y0)?(float)(y-y0)/(y1-y0):0;
            xb=ax+(bx-ax)*t2;
        } else {
            float t2=(y2>y1)?(float)(y-y1)/(y2-y1):0;
            xb=bx+(cx-bx)*t2;
        }
        int xL=(int)min(xa,xb), xR=(int)max(xa,xb);
        for(int x=xL;x<=xR;x++) mx->drawPixelRGB888(x,y,r,g,b);
    }
}

#define STAR_CHAR_W  7   // //pixel gap inbetween characters 

// Draw a single glyph column with offset — used by bold renderer below
static void drawGlyphCol(MatrixPanel_I2S_DMA* mx, int8_t idx, int col,
                         int px, int startY, int dx, int dy,
                         uint8_t r, uint8_t g, uint8_t b){
    int x = px + col + dx;
    if(x < 0 || x >= PANEL_WIDTH) return;
    uint8_t bits = pgm_read_byte(&font5x7[idx][col]);
    for(int bit=0; bit<7; bit++){
        if(bits & (1<<bit)){
            int y = startY + bit + dy;
            if(y >= 0 && y < PANEL_HEIGHT)
                mx->drawPixelRGB888(x, y, r, g, b);
        }
    }
}

// Bold + drop-shadow centred string:
//   1. Dark shadow 1px down+right for contrast against gold star
//   2. Glyph drawn at x AND x+1 — doubles stroke width for readability
static void drawCentredStr(MatrixPanel_I2S_DMA* mx, const char* str,
                           int cy, uint8_t r, uint8_t g, uint8_t b){
    int len    = strlen(str);
    int totalW = len * STAR_CHAR_W - 1;
    int startX = (PANEL_WIDTH - totalW) / 2;
    int startY = cy - 3;  // 7px tall -> centres on cy

    for(int ci=0; ci<len; ci++){
        int8_t idx = charToIdx(str[ci]);
        int px = startX + ci * STAR_CHAR_W;
        for(int col=0; col<5; col++){
            // Shadow pass (offset +1,+1 in dark)
            drawGlyphCol(mx, idx, col, px, startY,  1,  1,  0,  0,  0);
            // Bold main: draw at col and col+1 to thicken horizontal stroke
            drawGlyphCol(mx, idx, col, px, startY,  0,  0,  r,  g,  b);
            drawGlyphCol(mx, idx, col, px, startY,  1,  0,  r,  g,  b);
        }
    }
}

void animSpinningStar(MatrixPanel_I2S_DMA* mx, uint32_t t) {
    mx->fillScreen(0);

    const float cx = PANEL_WIDTH  / 2.0f - 0.5f;
    const float cy = PANEL_HEIGHT / 2.0f - 0.5f;
    const float outerR = PANEL_HEIGHT * 0.46f;   // just inside the panel edges
    const float innerR = outerR * 0.38f;          // inner pentagram radius

    float angle = t * 0.0012f; // rotation speed (rad/ms·s)

    // Compute the 10 vertices (5 outer tips, 5 inner notches)
    float vx[10], vy[10];
    for(int i=0;i<10;i++){
        float a = angle + i * PI / 5.0f - PI/2.0f;
        float R = (i%2==0) ? outerR : innerR;
        vx[i] = cx + cosf(a)*R;
        vy[i] = cy + sinf(a)*R;
    }

    // Gold hue cycling
    float hue = fmod(t * 0.0004f, 1.0f); // slow hue drift
    // Stay in gold/amber band (hue 0.08–0.18)
    float h = 0.10f + 0.04f*sinf(t*0.002f);
    uint8_t sr = 255;
    uint8_t sg = (uint8_t)(h * 6.0f * 255 * 0.65f); // orange-gold green channel
    uint8_t sb = 0;
    // Bright outer tip colour
    uint8_t tr = 255, tg = 220, tb = 40;

    // Fill the star as 5 triangles from centre to each outer edge
    for(int i=0;i<5;i++){
        int a=i*2, b=(i*2+1)%10, c=(i*2+2)%10;
        // Triangle: centre → outer[a] → inner[b]
        fillTri(mx, cx,cy, vx[a],vy[a], vx[b],vy[b], sr,sg,sb);
        // Triangle: centre → inner[b] → outer[c]
        fillTri(mx, cx,cy, vx[b],vy[b], vx[c],vy[c], sr,sg,sb);
    }
    // Outline the star edges for crispness
    for(int i=0;i<10;i++){
        int j=(i+1)%10;
        starLine(mx,(int)vx[i],(int)vy[i],(int)vx[j],(int)vy[j], tr,tg,tb);
    }

    // Text — two lines centred inside the star
    // Row 1: "Class of"  ~11px above centre
    // Row 2: "2026"       ~5px below centre
    // White text with slight yellow tint so it pops on the gold star
    drawCentredStr(mx, "CLASS OF", (int)(cy) - 7, 255, 255, 255);
    drawCentredStr(mx, "2026",     (int)(cy) + 7, 255, 255, 255);
}

// ─────────────────────────────────────────────────────────────────────────────
//  ANIMATION TABLE
//  Add your function pointers here. Order = cycling order.
// ─────────────────────────────────────────────────────────────────────────────
typedef void (*AnimFunc)(MatrixPanel_I2S_DMA*, uint32_t);

AnimFunc animations[] = {
    animPlasma,       // 0
    animBalls,        // 1
    animMatrixRain,   // 2
    animFire,         // 3
    animStarfield,    // 4
    animRainbowSine,  // 5
    animDisplayImage,   // 6
    animShoutout,      // 7  ← Gabbi, Rushali, Tegan, Juliet!
    animSpinningStar,  // 8  ← Class of 2026
    // animMyCustom,  // ← uncomment after writing your own
};

const uint8_t NUM_ANIMATIONS = sizeof(animations) / sizeof(animations[0]);

// ─────────────────────────────────────────────────────────────────────────────
//  SETUP & LOOP
// ─────────────────────────────────────────────────────────────────────────────
void nextAnimation() {
    currentAnim = (currentAnim + 1) % NUM_ANIMATIONS;
    animStart   = millis();
    mx->fillScreen(0);
    // Reset per-animation state that needs it
    rainInit   = false;
    starsInit  = false;
    memset(fireGrid, 0, sizeof(fireGrid));
    Serial.printf("Switched to animation %d\n", currentAnim);
}

void setup() {
    Serial.begin(115200);

    // Optional: customise pin mapping before init
    // mxconfig.gpio.r1 = 25; mxconfig.gpio.g1 = 26; ...

    // 64-row panels need the E address line — set before begin()
    mxconfig.gpio.e = 18;

    mx = new MatrixPanel_I2S_DMA(mxconfig);
    mx->begin();
    mx->setBrightness8(128); // 0-255
    mx->fillScreen(0);

    pinMode(NEXT_BTN_PIN, INPUT_PULLUP);
    animStart = millis();
    Serial.printf("HUB75 ready. %d animations loaded.\n", NUM_ANIMATIONS);
}

void loop() {
    static uint32_t lastFrame = 0;
    static bool     btnWasLow = false;

    // Button debounce (50 ms)
    bool btnLow = (digitalRead(NEXT_BTN_PIN) == LOW);
    if (btnLow && !btnWasLow) {
        nextAnimation();
    }
    btnWasLow = btnLow;

    // Serial command: send 'n' to cycle, '0'-'6' to jump to animation
    if (Serial.available()) {
        char c = Serial.read();
        if (c == 'n') nextAnimation();
        else if (c >= '0' && c < '0' + NUM_ANIMATIONS) {
            currentAnim = c - '0';
            animStart   = millis();
            mx->fillScreen(0);
            rainInit = starsInit = false;
            memset(fireGrid, 0, sizeof(fireGrid));
        }
    }

    // Frame timing
    uint32_t now = millis();
    if (now - lastFrame >= FRAME_DELAY_MS) {
        lastFrame = now;
        animations[currentAnim](mx, now - animStart);
    }
}
