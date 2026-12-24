CHECKS += check-zycap
#| the capture a recording of the whole system is made from (src/zycap/, tools/zycap-check.c), over a
#| source made here (tools/zycap-fake.c): fewer pictures a second for a full GPU and more again after a
#| quiet while, less often tried each time; every frame of the codec's ring once and as it was, whenever
#| it is looked at, and silence for what was missed; the clock with a codec that is slow; no torn picture
#| and no sound out of place for a slow reader, which cannot write; then the program with readers and
#| screens at its door: hidden, and silent, until a screen says it may be seen, from the answer on when
#| it hides, and when it crashes; a picture that stands still once a second; readers that want
#| different things; it leaves with its last reader, and the next one has the place of one that was killed
