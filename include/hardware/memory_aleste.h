#ifndef MEMORY_ALESTE_H
#define MEMORY_ALESTE_H

#include <stdint.h>
#include "hardware/memory_aleste_defs.h"

#ifdef __cplusplus
extern "C" {
#endif

// ==============================================================================
// ТИПЫ И СТРУКТУРЫ
// ==============================================================================

// Структура состояния маппера (64 байта)
#pragma pack(push, 1)
typedef struct {
    uint8_t supervisor_slot;
    uint8_t user_slot;
    uint8_t supervisor_banks[4];  // Для слота supervisor
    uint8_t user_banks[4];        // Для слота user
    uint8_t mmio_page;
    uint8_t reserved[53];         // Для будущего расширения
} MmuState;
#pragma pack(pop)

// ==============================================================================
// ИНЛАЙН-ФУНКЦИИ
// ==============================================================================

// Получить текущий режим
static inline uint8_t get_current_mode(void) {
    uint8_t mode;
    __asm
        in a, (PORT_GLOBAL_CTRL)
        ld l, a
    __endasm;
    return mode;
}

// Проверить, находимся ли мы в Supervisor режиме
static inline int is_supervisor_mode(void) {
    uint8_t mode = get_current_mode();
    return (mode & (1 << GLOBAL_SUPERVISOR)) != 0;
}

// Проверить, находимся ли мы в Native режиме
static inline int is_native_mode(void) {
    uint8_t mode = get_current_mode();
    return (mode & (1 << GLOBAL_NATIVE)) != 0;
}

// Проверить, разблокирован ли доступ к MMIO
static inline int is_mmio_unlocked(void) {
    if (is_supervisor_mode()) {
        return 1;  // В Supervisor всегда разрешено
    }
    uint8_t mode = get_current_mode();
    return (mode & (1 << GLOBAL_MMIO_UNLOCK)) != 0;
}

// Получить текущий активный слот
static inline uint8_t get_current_slot(void) {
    if (is_supervisor_mode()) {
        uint8_t slot;
        __asm
            in a, (PORT_SUPER_SLOT)
            ld l, a
        __endasm;
        return slot;
    } else {
        uint8_t slot;
        __asm
            in a, (PORT_USER_SLOT)
            ld l, a
        __endasm;
        return slot;
    }
}

// Переключить банк в окне
static inline void switch_bank(uint8_t window, uint8_t bank) {
    switch (window) {
        case 0:
            __asm
                ld a, %[bank]
                out (PORT_BANK_0), a
            __endasm;
            break;
        case 1:
            __asm
                ld a, %[bank]
                out (PORT_BANK_1), a
            __endasm;
            break;
        case 2:
            __asm
                ld a, %[bank]
                out (PORT_BANK_2), a
            __endasm;
            break;
        case 3:
            __asm
                ld a, %[bank]
                out (PORT_BANK_3), a
            __endasm;
            break;
    }
}

// Системный вызов
static inline void syscall(uint8_t code) {
    __asm
        ld a, %[code]
        out (PORT_SYSCALL), a
    __endasm;
}

// Legacy системный вызов
static inline void syscall_legacy(uint8_t code) {
    __asm
        ld a, %[code]
        out (PORT_LEGACY_SYSCALL), a
    __endasm;
}

// Войти в Supervisor Mode (только из Supervisor!)
static inline void enter_supervisor(uint8_t enable_trap) {
    uint8_t value = GLOBAL_DEFAULT;
    if (enable_trap) {
        value |= (1 << GLOBAL_TRAP_ENABLE);
    }
    __asm
        ld a, %[value]
        out (PORT_GLOBAL_CTRL), a
    __endasm;
}

// Выйти из Supervisor Mode
static inline void exit_supervisor(uint8_t native_mode) {
    uint8_t value = 0;
    if (native_mode) {
        value = (1 << GLOBAL_NATIVE);
    }
    __asm
        ld a, %[value]
        out (PORT_GLOBAL_CTRL), a
    __endasm;
}

// Установить страницу MMIO
static inline void set_mmio_page(uint8_t page) {
    __asm
        ld a, %[page]
        out (PORT_MMIO_PAGE), a
    __endasm;
}

// Записать в регистр MMIO
static inline void write_mmio(uint8_t page, uint8_t offset, uint8_t value) {
    set_mmio_page(page);
    __asm
        ld a, %[value]
        out (%[offset]), a
    __endasm;
}

// Прочитать из регистра MMIO
static inline uint8_t read_mmio(uint8_t page, uint8_t offset) {
    set_mmio_page(page);
    uint8_t value;
    __asm
        in a, (%[offset])
        ld l, a
    __endasm;
    return value;
}

// Запрос доступа к MMIO (системный вызов)
static inline uint8_t request_mmio_access(void) {
    uint8_t result;
    __asm
        ; Подготовка аргументов
        ld a, SYS_MMIO_ACCESS_REQUEST
        ld bc, 0x0001  ; флаг запроса на MMIO
        
        ; Вызов syscall через обертку
        out (PORT_SYSCALL), a
        
        ; Результат в A
        ld l, a
    __endasm;
    return result;
}

// ==============================================================================
// ВСПОМОГАТЕЛЬНЫЕ ФУНКЦИИ
// ==============================================================================

// Проверить, находится ли адрес в оконной памяти
static inline int is_window_memory(uint32_t addr) {
    return (addr >= WB_MEMORY_BEGIN && addr <= WB_MEMORY_END);
}

// Проверить, находится ли адрес в MMIO пространстве
static inline int is_mmio_space(uint32_t addr) {
    return (addr >= MMIO_BEGIN && addr <= MMIO_END);
}

// Проверить, находится ли адрес в MMIO_LO
static inline int is_mmio_lo(uint32_t addr) {
    return (addr >= MMIO_LO_BEGIN && addr <= MMIO_LO_END);
}

// Проверить, находится ли адрес в MMIO_HI
static inline int is_mmio_hi(uint32_t addr) {
    return (addr >= MMIO_HI_BEGIN && addr <= MMIO_HI_END);
}

// Получить номер банка для логического адреса
static inline uint8_t get_bank_for_address(uint32_t logical_addr) {
    // Банк зависит от активного слота и окна
    uint8_t slot = get_current_slot();
    uint8_t window = (logical_addr >> 14) & 0x03;  // Определяем окно по адресу
    
    // Здесь должна быть логика получения текущего банка для slot/window
    // Это зависит от внутреннего состояния MMU
    return 0;  // Заглушка
}

#ifdef __cplusplus
}
#endif

#endif // MEMORY_ALESTE_H