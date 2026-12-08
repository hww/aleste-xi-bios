; envsys_b.asm - envsys_u.bin (the user-mode half of ENVSYS) inside ENVSYS.COM
SECTION rodata_user
PUBLIC _upay, _upay_end
_upay:
    BINARY "envsys_u.bin"
_upay_end:
