CHECKS += check-appkernel
#@ handhelds
#| the kernel of each handheld in config/handhelds on the A133 (its image's flavor says `SOC=a133`: the
#| TrimUI Brick, Brick Pro and Smart Pro) can hold an app in its box and mount its pack: the system
#| call filter (`SECCOMP`, `SECCOMP_FILTER`), loop devices, squashfs with xz, tmpfs, and the pids
#| controller an app's process limit is (`CGROUPS`, `CGROUP_PIDS`), each set in so many words in the
#| config its kernel is built from (`tools/kernelcfg.sh`), and Android's rule on who makes an internet
#| socket (`ANDROID_PARANOID_NETWORK`) said to be off, whether its system starts apps yet or not; and
#| the same kernels before the filter (the Brick's patches before 0067, the Smart Pro's own before
#| 0014) fail on all of these but loop devices, squashfs and tmpfs, before 0068 and 0015 on Android's
#| rule and the pids controller, and before 0070 and 0016 on the pids controller alone

check-appkernel:
	@sh tools/appkernel-check.sh
