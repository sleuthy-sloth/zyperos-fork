CHECKS += check-site-paths
#| the website's build reads no path that `mk/site-paths.txt` lacks (`tools/site-paths-check.py`):
#| the site built from a copy with only the listed paths is the whole tree's, file for file, and
#| every line names a file and none is a whole folder that most changes touch. Cloudflare Pages
#| builds the site only for a change to one of its build watch paths, which are kept equal to
#| that list by hand

check-site-paths:
	@python3 tools/site-paths-check.py
