/* Private, emulator-only interfaces. No Boot 0.1.0 ABI changes. */
#ifndef BI_HEALTH_H
#define BI_HEALTH_H
#if BI_FLOW_LAB
#include <stdint.h>
void bi_health_start(void);
void bi_health_begin_tune(void);
int bi_health_feedback(uint32_t hz, uint32_t word, uint32_t lo);
void bi_health_sample(void);
int bi_health_poll(uint32_t loop_ms, int ui_ok);
void bi_health_result(int result, uint32_t loop_ms);
#endif
#endif
