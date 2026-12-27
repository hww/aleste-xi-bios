#ifndef DRIVERS_SCREEN_H
#define DRIVERS_SCREEN_H

#include <stdint.h>
#include "drivers/kbd.h"

/* События экрана (поллятся приложением в своём адресном пространстве) */
#define SCR_EVT_ACTIVATED    0x01
#define SCR_EVT_DEACTIVATED  0x02

/* Режимы системного оверлея */
#define SCR_SYS_HIDDEN       0
#define SCR_SYS_OVERLAY      1
#define SCR_SYS_EXCLUSIVE    2

/* Режимы клавиатурного ввода экрана (Spec Section 9.2) */
#define SCR_IN_NONE          0x00
#define SCR_IN_STREAM        0x01
#define SCR_IN_STATE         0x02
#define SCR_IN_BOTH          0x03

/* Доверенные коллбэки только для резидентного кода ядра (NULL для .COM) */
typedef struct {
    void (*activate)(void);
    void (*deactivate)(void);
} scr_ops_t;

uint8_t scr_detect(void);
uint8_t scr_init(void);
uint8_t scr_deinit(void);

/* Открыть экран с заданным режимом CRTC, страницей таблиц P3D и опциональными ops ядра.
   Возвращает ID экрана (0..7) или 0xFF при ошибке. */
uint8_t scr_open(uint8_t mode, uint8_t table_page, const scr_ops_t *kernel_ops) __sdcccall(0);

/* Закрыть экран (если он был активен — фокус автоматически возвращается предыдущему экрану) */
uint8_t scr_close(uint8_t id) __z88dk_fastcall;

/* Установить цвет палитры экрана (пишет в OFF_PAL_SAVE[id] и в железо, если экран активен) */
uint8_t scr_palette(uint8_t id, uint8_t index, uint16_t rgb12) __sdcccall(0);

/* Загрузить диапазон цветов палитры (count записей uint16_t rgb12 начиная с first) */
uint8_t scr_palette_load(uint8_t id, uint8_t first, uint16_t count, const uint16_t *rgb12_arr);

/* Активировать экран: остановка очереди -> BLANK -> смена режима -> палитра -> события -> UNBLANK */
uint8_t scr_activate(uint8_t id) __z88dk_fastcall;

/* Прочитать и сбросить накопившиеся события экрана (SCR_EVT_*) в контексте приложения */
uint8_t scr_poll_events(uint8_t id) __z88dk_fastcall;

/* Получить ID текущего активного экрана (0..7 или 0xFF) */
uint8_t scr_active_id(void);

/* Клавиатурный API Screen Manager (Spec Section 9.3) */
uint8_t scr_key_mode(uint8_t id, uint8_t mode) __sdcccall(0);
uint8_t scr_key_get(uint8_t id, key_event_t *ev) __sdcccall(0);
uint8_t scr_key_wait(uint8_t id, key_event_t *ev) __sdcccall(0);
void    scr_key_poll(uint8_t id) __z88dk_fastcall;
uint8_t scr_key_down(uint8_t id, uint8_t code) __sdcccall(0);
uint8_t scr_key_pressed(uint8_t id, uint8_t code) __sdcccall(0);
uint8_t scr_key_released(uint8_t id, uint8_t code) __sdcccall(0);
uint8_t scr_key_locks(void);


#endif
