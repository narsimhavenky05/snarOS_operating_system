#include "console64.h"
#include "serial64.h"
/* Original 5x7 bitmap glyphs for all 95 printable ASCII characters. */
static const uint8_t glyphs[95][7]={
    {0,0,0,0,0,0,0}, /* ASCII 32 */
    {4,4,4,4,4,0,4}, /* ASCII 33 */
    {10,10,10,0,0,0,0}, /* ASCII 34 */
    {10,10,31,10,31,10,10}, /* ASCII 35 */
    {4,15,20,14,5,30,4}, /* ASCII 36 */
    {17,2,4,8,16,0,17}, /* ASCII 37 */
    {12,18,20,8,21,18,13}, /* ASCII 38 */
    {4,4,8,0,0,0,0}, /* ASCII 39 */
    {2,4,8,8,8,4,2}, /* ASCII 40 */
    {8,4,2,2,2,4,8}, /* ASCII 41 */
    {0,21,14,31,14,21,0}, /* ASCII 42 */
    {0,4,4,31,4,4,0}, /* ASCII 43 */
    {0,0,0,0,4,4,8}, /* ASCII 44 */
    {0,0,0,14,0,0,0}, /* ASCII 45 */
    {0,0,0,0,0,4,4}, /* ASCII 46 */
    {1,1,2,4,8,16,16}, /* ASCII 47 */
    {14,17,19,21,25,17,14}, /* ASCII 48 */
    {4,12,4,4,4,4,14}, /* ASCII 49 */
    {14,17,1,2,4,8,31}, /* ASCII 50 */
    {30,1,1,14,1,1,30}, /* ASCII 51 */
    {2,6,10,18,31,2,2}, /* ASCII 52 */
    {31,16,16,30,1,1,30}, /* ASCII 53 */
    {14,16,16,30,17,17,14}, /* ASCII 54 */
    {31,1,2,4,8,8,8}, /* ASCII 55 */
    {14,17,17,14,17,17,14}, /* ASCII 56 */
    {14,17,17,15,1,1,14}, /* ASCII 57 */
    {0,4,4,0,4,4,0}, /* ASCII 58 */
    {0,4,4,0,4,4,8}, /* ASCII 59 */
    {1,2,4,8,4,2,1}, /* ASCII 60 */
    {0,0,31,0,31,0,0}, /* ASCII 61 */
    {16,8,4,2,4,8,16}, /* ASCII 62 */
    {14,17,1,2,4,0,4}, /* ASCII 63 */
    {14,17,23,21,23,16,14}, /* ASCII 64 */
    {14,17,17,31,17,17,17}, /* ASCII 65 */
    {30,17,17,30,17,17,30}, /* ASCII 66 */
    {14,17,16,16,16,17,14}, /* ASCII 67 */
    {30,17,17,17,17,17,30}, /* ASCII 68 */
    {31,16,16,30,16,16,31}, /* ASCII 69 */
    {31,16,16,30,16,16,16}, /* ASCII 70 */
    {14,17,16,23,17,17,14}, /* ASCII 71 */
    {17,17,17,31,17,17,17}, /* ASCII 72 */
    {14,4,4,4,4,4,14}, /* ASCII 73 */
    {7,2,2,2,18,18,12}, /* ASCII 74 */
    {17,18,20,24,20,18,17}, /* ASCII 75 */
    {16,16,16,16,16,16,31}, /* ASCII 76 */
    {17,27,21,21,17,17,17}, /* ASCII 77 */
    {17,25,21,19,17,17,17}, /* ASCII 78 */
    {14,17,17,17,17,17,14}, /* ASCII 79 */
    {30,17,17,30,16,16,16}, /* ASCII 80 */
    {14,17,17,17,21,18,13}, /* ASCII 81 */
    {30,17,17,30,20,18,17}, /* ASCII 82 */
    {15,16,16,14,1,1,30}, /* ASCII 83 */
    {31,4,4,4,4,4,4}, /* ASCII 84 */
    {17,17,17,17,17,17,14}, /* ASCII 85 */
    {17,17,17,17,17,10,4}, /* ASCII 86 */
    {17,17,17,21,21,27,17}, /* ASCII 87 */
    {17,17,10,4,10,17,17}, /* ASCII 88 */
    {17,17,10,4,4,4,4}, /* ASCII 89 */
    {31,1,2,4,8,16,31}, /* ASCII 90 */
    {14,8,8,8,8,8,14}, /* ASCII 91 */
    {16,16,8,4,2,1,1}, /* ASCII 92 */
    {14,2,2,2,2,2,14}, /* ASCII 93 */
    {4,10,17,0,0,0,0}, /* ASCII 94 */
    {0,0,0,0,0,0,31}, /* ASCII 95 */
    {8,4,0,0,0,0,0}, /* ASCII 96 */
    {0,0,14,1,15,17,15}, /* ASCII 97 */
    {16,16,30,17,17,17,30}, /* ASCII 98 */
    {0,0,14,17,16,17,14}, /* ASCII 99 */
    {1,1,15,17,17,17,15}, /* ASCII 100 */
    {0,0,14,17,31,16,14}, /* ASCII 101 */
    {6,9,8,28,8,8,8}, /* ASCII 102 */
    {0,0,15,17,15,1,14}, /* ASCII 103 */
    {16,16,30,17,17,17,17}, /* ASCII 104 */
    {4,0,12,4,4,4,14}, /* ASCII 105 */
    {2,0,6,2,2,18,12}, /* ASCII 106 */
    {16,16,18,20,24,20,18}, /* ASCII 107 */
    {12,4,4,4,4,4,14}, /* ASCII 108 */
    {0,0,26,21,21,21,21}, /* ASCII 109 */
    {0,0,30,17,17,17,17}, /* ASCII 110 */
    {0,0,14,17,17,17,14}, /* ASCII 111 */
    {0,0,30,17,30,16,16}, /* ASCII 112 */
    {0,0,15,17,15,1,1}, /* ASCII 113 */
    {0,0,22,25,16,16,16}, /* ASCII 114 */
    {0,0,15,16,14,1,30}, /* ASCII 115 */
    {8,8,28,8,8,9,6}, /* ASCII 116 */
    {0,0,17,17,17,19,13}, /* ASCII 117 */
    {0,0,17,17,17,10,4}, /* ASCII 118 */
    {0,0,17,17,21,21,10}, /* ASCII 119 */
    {0,0,17,10,4,10,17}, /* ASCII 120 */
    {0,0,17,17,15,1,14}, /* ASCII 121 */
    {0,0,31,2,4,8,31}, /* ASCII 122 */
    {3,4,4,8,4,4,3}, /* ASCII 123 */
    {4,4,4,4,4,4,4}, /* ASCII 124 */
    {24,4,4,2,4,4,24}, /* ASCII 125 */
    {0,0,9,22,0,0,0}, /* ASCII 126 */
};
static const struct boot64 *boot;
static unsigned cols,rows,x,y;
static char cells[40][100];
static uint32_t rgb(unsigned r,unsigned g,unsigned b)
{return boot->pixel_format==BOOT64_RGBX?r|(g<<8)|(b<<16):b|(g<<8)|(r<<16);}
static uint8_t glyph(char c,unsigned r)
{
    unsigned code=(unsigned char)c;
    if(code<32||code>126)code='?';
    return glyphs[code-32][r];
}
static void cell(unsigned col,unsigned row,char c)
{
    if(!cols||col>=cols||row>=rows)return;
    cells[row][col]=c;volatile uint32_t *fb=(void *)(uintptr_t)boot->fb_base;
    uint32_t bg=rgb(12,22,38),fg=rgb(197,242,222);
    for(unsigned dy=0;dy<16;dy++)for(unsigned dx=0;dx<12;dx++){
        unsigned xx=8+col*12+dx,yy=8+row*16+dy;
        uint32_t p=dy<14&&dx<10&&(glyph(c,dy/2)&(16u>>(dx/2)))?fg:bg;
        fb[(uint64_t)yy*boot->stride+xx]=p;
    }
}
/* Cursor is a two-pixel underline. Redraw the cell to remove the old
   cursor; the backing text grid never contains the cursor itself. */
static void cursor_hide(void)
{
    if(cols)cell(x,y,cells[y][x]);
}
static void cursor_show(void)
{
    if(!cols)return;
    volatile uint32_t *fb=(void *)(uintptr_t)boot->fb_base;
    for(unsigned dy=14;dy<16;dy++)for(unsigned dx=0;dx<10;dx++)
        fb[(uint64_t)(8+y*16+dy)*boot->stride+8+x*12+dx]=rgb(197,242,222);
}
void console64_cursor(int visible){if(visible)cursor_show();else cursor_hide();}
static void advance(void)
{
    x=0;if(++y<rows)return;
    y=rows-1;
    for(unsigned row=0;row+1<rows;row++)for(unsigned col=0;col<cols;col++)cell(col,row,cells[row+1][col]);
    for(unsigned col=0;col<cols;col++)cell(col,y,' ');
}
void console64_clear(void)
{
    x=y=0;
    if(!cols)return;
    volatile uint32_t *fb=(void *)(uintptr_t)boot->fb_base;
    for(unsigned row=0;row<boot->height;row++)for(unsigned col=0;col<boot->width;col++)fb[(uint64_t)row*boot->stride+col]=rgb(12,22,38);
    for(unsigned row=0;row<rows;row++)for(unsigned col=0;col<cols;col++)cells[row][col]=' ';
    cursor_show();
}
void console64_init(const struct boot64 *b)
{
    boot=b;cols=rows=0;
    if(b&&(b->flags&BOOT64_FRAMEBUFFER)&&b->width>=160&&b->height>=80){
        cols=(b->width-16)/12;rows=(b->height-16)/16;
        if(cols>100)cols=100;
        if(rows>40)rows=40;
    }
    console64_clear();
}
void console64_char(char c)
{
    if(c=='\n'){
        serial64_char('\r');serial64_char('\n');
        if(cols){cursor_hide();advance();cursor_show();}
        return;
    }
    if(c=='\b'){
        serial64_write("\b \b");
        if(cols&&(x||y)){
            cursor_hide();
            if(!x){y--;x=cols;}
            cell(--x,y,' ');cursor_show();
        }
        return;
    }
    serial64_char(c);if(!cols)return;
    cursor_hide();cell(x,y,c);if(++x==cols)advance();cursor_show();
}
void console64_write(const char *s){while(*s)console64_char(*s++);}
void console64_number(uint64_t n)
{
    char digits[20];unsigned i=0;do{digits[i++]=(char)('0'+n%10);n/=10;}while(n);
    while(i)console64_char(digits[--i]);
}

void console64_move(int delta)
{
    if(!cols)return;
    int pos=(int)(y*cols+x)+delta;
    if(pos<0||pos>=(int)(rows*cols))return;
    cursor_hide();
    x=(unsigned)pos%cols;
    y=(unsigned)pos/cols;
    cursor_show();
}
