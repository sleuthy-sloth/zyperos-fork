# What a kernel built outside Buildroot was built from, sourced after
# flavor.sh by the scripts that build one and by those that put one in an
# image. Such a kernel stays in the build volume from one image to the next,
# and nothing in Buildroot sees that its patches, its config or its device
# tree changed since. So its build writes the sum of its inputs beside it
# (images/inputs.sum), and an image build takes the sum again and stops when
# it is another, or when there is none.
#
# The inputs are the flavor's KERNEL_INPUTS (flavor.sh): every file under
# them, by its contents and its path. Never by its time, which each checkout
# sets anew.

# kernel_inputs_sum FLAVOR_FILE: the sum of its kernel's inputs as they are now
kernel_inputs_sum() (
	paths=$(flavor_get "$1" KERNEL_INPUTS)
	[ -n "$paths" ] || { echo "kernel-inputs: $1 has no KERNEL_INPUTS" >&2; exit 1; }
	cd "${PLASTRON_BOARDS%/buildroot/board}" || exit 1
	# shellcheck disable=SC2086 # paths, each a word
	files=$(find $paths -type f ! -name '.*' -exec sha256sum {} +) ||
		{ echo "kernel-inputs: not every path of $1's KERNEL_INPUTS can be read" >&2; exit 1; }
	printf '%s\n' "$files" | LC_ALL=C sort -k 2 | sha256sum | cut -d' ' -f1
)

# kernel_inputs_check FLAVOR_FILE: whether the kernel in the volume was built
# from the inputs as they are now; when not, one sentence and a failure
kernel_inputs_check() {
	_ki_kernel=$(flavor_get "$1" KERNEL)
	_ki_now=$(kernel_inputs_sum "$1") || return 1
	_ki_was=$(cat "/work/$_ki_kernel/images/inputs.sum" 2>/dev/null) || _ki_was=
	[ "$_ki_now" != "$_ki_was" ] || return 0
	echo "plastron: the $(flavor_get "$1" NAME)'s kernel in the build volume was not built from this source: build it again with make -C plastron $_ki_kernel" >&2
	return 1
}
