CHECKS += check-deskcalls
#| no call into the Mac's stand-in handheld (src/device/desk*.h's functions) from a shared file outside
#| `#ifdef ZYPEROS_DESK`: the host build links such a call and no handheld does, and the gate compiles the
#| device files without linking them

check-deskcalls:
	@python3 tools/deskcalls-check.py
