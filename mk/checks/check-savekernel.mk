CHECKS += check-savekernel
#@ handhelds
#| a handheld's kernel can write a running program to files and make it again from them, as CRIU does
#| for a port's save state: each handheld in config/handhelds whose kernel says `CHECKPOINT_RESTORE`,
#| and each on the A133 whether it says so or not, has all of what CRIU asks (process ids and the
#| other namespaces, control groups, file handles, the sockets' and pages' own lists, and the rest in
#| `tools/savekernel-check.sh`), each set in so many words in the config its kernel is built from
#| (`tools/kernelcfg.sh`) or on where no config says no; no `USER_NS`; and an A133 kernel, older than
#| Linux 4.14, has that version's fix for a program that dies at its first signal after a load
#| (`vdso_mremap`). The same A133 kernels before 0070, 0016 and 0071 fail

check-savekernel:
	@sh tools/savekernel-check.sh
