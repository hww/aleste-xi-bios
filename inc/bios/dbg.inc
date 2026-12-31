; dbg.inc - Точка останова LD B,B (порт 0xE4 и 0xE5 объявлены в ports_aleste.inc)
MACRO DBG_BREAK
    ld b, b
ENDM
