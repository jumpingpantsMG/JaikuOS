#ifndef FB_H
#define FB_H

int fb_init(unsigned int width, unsigned int height);
void fb_draw_pixel(unsigned int x, unsigned int y, unsigned int color);
void fb_blend_pixel(unsigned int x, unsigned int y, unsigned int color, unsigned char alpha);
void fb_draw_rect(unsigned int x, unsigned int y, unsigned int w, unsigned int h, unsigned int color);
void fb_draw_rrect(unsigned int x, unsigned int y, unsigned int w, unsigned int h, unsigned int r, unsigned int color);
void fb_draw_glass(unsigned int x, unsigned int y, unsigned int w, unsigned int h, unsigned int r, unsigned int color, unsigned char alpha);
void fb_draw_gradient(unsigned int x, unsigned int y, unsigned int w, unsigned int h, unsigned int c1, unsigned int c2);
void fb_draw_char(unsigned int x, unsigned int y, char c, unsigned int color, unsigned int scale);
void fb_draw_text(unsigned int x, unsigned int y, const char *str, unsigned int color, unsigned int scale);

#endif
