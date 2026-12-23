CHECKS += check-pmlibgl
#| what a port that draws with desktop OpenGL gets (`res/portmaster/libgl_ZyperOS.txt`), run in bash in a
#| port's folder with each handheld's own facts (`sd/<image>/portmaster.txt`): a port on its list gets
#| the driver's OpenGL where the handheld has it (`PM_DESKTOP_GL`, held to the images on Mesa) and
#| gl4es elsewhere, any other port gets gl4es everywhere, and the port's own `libs` folder comes either
#| way; the 1.1.2 file, gl4es for every port, fails on the first

check-pmlibgl:
	@sh tools/pmlibgl-check.sh
