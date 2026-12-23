#ifndef SETE_PLATFORM_H
#define SETE_PLATFORM_H
#include "engine/engine.h"
bool platform_init(Platform *p, int width, int height);
void platform_poll(Platform *p, InputState *in);
void platform_present(Platform *p, const uint32_t *pixels, int width, int height);
double platform_time(void);
void platform_shutdown(Platform *p);
#ifdef SETE_XENON
void platform_reboot(void);
bool platform_has_pad(void);
void platform_idle(void);
void platform_power_off(void);
#endif
#endif
