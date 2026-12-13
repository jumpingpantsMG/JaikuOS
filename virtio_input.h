#ifndef VIRTIO_INPUT_H
#define VIRTIO_INPUT_H

void input_init(void);
void input_poll(void);
char input_get_char(void);
int input_mouse_x(void);
int input_mouse_y(void);
int input_mouse_clicked(void);
void input_clear_click(void);
unsigned long input_idle_ms(void);
void input_reset_idle(void);

#endif
int input_consume_scroll(void);
