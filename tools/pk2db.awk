# pk2db.awk - turns the C array that lx-gpu-rtl's asm prints with -c into
# z80asm "db" lines (each 16-bit word -> low byte, high byte).
# Used by the Makefile for build/p3de_fw.inc; awk only, so no python3 needed.
!f && /\{/ { f = 1; $0 = substr($0, index($0, "{") + 1) }
f { n = split($0, a, /[^0-9A-Fa-fx]+/)
    for (i = 1; i <= n; i++) if (a[i] ~ /^0[xX][0-9A-Fa-f]+$/) {
        h = toupper(substr(a[i], 3)); while (length(h) < 4) h = "0" h
        printf "    db 0x%s, 0x%s\n", substr(h, length(h) - 1, 2), substr(h, length(h) - 3, 2) } }
