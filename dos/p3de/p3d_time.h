#ifndef P3D_TIME_H
#define P3D_TIME_H

#include <stdint.h>

static uint16_t mark;

/* 1. Просто читает текущее время с аппаратного таймера (1 тик = 1 мкс) */
uint16_t time_now(void) __naked {
    __asm
        ld a, i
        jp pe, tn_on
        ld a, i
    tn_on:
        di
        push af
        ld c, 0xF4
        in l, (c)
        inc c
        in h, (c)
        pop af
        jp po, tn_di
        ei
    tn_di:
        ret
    __endasm;
}

/* 2. Запоминает стартовую отметку времени */
void time_start(void) {
    mark = time_now();
}

/* 3. Возвращает прошедшее время с момента time_start() в микросекундах */
uint16_t time_get(void) {
    return time_now() - mark;
}

#endif