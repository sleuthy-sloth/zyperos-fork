CHECKS += check-kernel-inputs
#@ handhelds
#| a kernel built outside Buildroot (the TrimUI Brick's, Smart Pro's and Smart Pro S's) goes into an
#| image only when it was built from the source as it is: plastron's own `scripts/build.sh`, run on a
#| copy with `make` stood in, goes on when nothing changed or only a file's time did, and stops before
#| its first step, naming the handheld and the command, once the kernel's config, a patch, a device
#| tree, its build script or its container changed, a patch came or went, or the kernel has no record
#| of its source (`plastron/scripts/kernel-inputs.sh`); the kernel's script writes that record last;
#| each path it reads is in its flavor's `KERNEL_INPUTS`; and every released system whose kernel
#| Buildroot does not build names its `KERNEL`. No kernel is built

check-kernel-inputs:
	@sh tools/kernel-inputs-check.sh
