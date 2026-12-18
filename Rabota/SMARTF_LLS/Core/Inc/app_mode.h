/* app_mode.h — DIAG (сниффер+эмулятор) или WORK (мост ESP32 -> LLS) */
#ifndef APP_MODE_H
#define APP_MODE_H

#include <stdint.h>

typedef enum {
    APP_MODE_DIAG = 0,   /* ручное управление, печать в лог */
    APP_MODE_WORK = 1,   /* данные из USART3 уходят в шину */
} app_mode_t;

void        app_mode_init(void);
void        app_mode_set(app_mode_t m);
app_mode_t  app_mode_get(void);
const char *app_mode_name(void);
uint8_t     app_mode_is_diag(void);

/* печать строк обмена — отдельно от режима */
void    app_mode_log_set(uint8_t on);
uint8_t app_mode_log_get(void);

#endif /* APP_MODE_H */
