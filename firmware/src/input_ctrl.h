#ifndef INPUT_CTRL_H
#define INPUT_CTRL_H

#include <stdint.h>

void input_init(void);
void input_poll(uint32_t now_ms);
int16_t input_take_enc_delta(void);
uint8_t input_take_edges(void);
uint8_t input_raw_mask(void);
uint32_t input_k7_held_ms(uint32_t now_ms);

#endif /* INPUT_CTRL_H */
