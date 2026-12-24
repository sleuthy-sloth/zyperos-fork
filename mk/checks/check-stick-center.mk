CHECKS += check-stick-center
#| a stick held while the handheld starts (`tools/stick-center-check.sh`): the joypad driver's own
#| `joypad_open` and poll, out of its kernel patches laid on each other in the build's order, over
#| the readings of a stick with the ADC's noise. Held one way, into a corner, half way or to the end
#| that reads 0, it gets no center while it is held, and is at rest half a second after it is let
#| go; one at rest, one that is moved about near the middle and one that rests far from it keep the
#| center they had
