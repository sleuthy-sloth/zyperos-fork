CHECKS += check-refused-start
#| a start U-Boot refuses, on every handheld and QEMU: each board's whole `boot.scr` run with U-Boot's
#| commands stubbed over a made-up boot partition. A good slot starts at once with nothing
#| written; a slot with no kernel, no device tree, a damaged one, or one the panel's overlay cannot go
#| on is tried twice, then the other slot starts, with its own files, root and slot, and `bootstate.txt`
#| says which one fell; with no other system, or none that starts, it asks for the power-off, once
