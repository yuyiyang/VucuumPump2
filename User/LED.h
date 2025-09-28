#ifndef _DRIVER_LED_H
#define _DRIVER_LED_H

#ifdef __cplusplus
extern "C" {
#endif

void LED_Init(void);

void GREEN_LED_ON(void);
void GREEN_LED_OFF(void);
void GREEN_LED_BREATHING(void);

void YELLOW_LED_ON(void);
void YELLOW_LED_OFF(void);

void RED_LED_ON(void);
void RED_LED_OFF(void);

#ifdef __cplusplus
}
#endif

#endif /* _DRIVER_LED_H */

