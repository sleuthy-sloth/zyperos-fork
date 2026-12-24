CHECKS += check-docs
#| the developer docs (`mk/docs.py`, docs/nav.txt): every page docs/nav.txt lists is there with a
#| title and a lead and builds; every link from a page to a file leads to a file, and to a part of
#| a page that the page has; in the built pages, every link to an address of the docs (a page, a
#| page's own text, the style, the script) has its file; every repository path and every `make`
#| target a page names in code marks exists; no em dash; site/docs.css's color tokens are site/blog.css's value for value, the
#| ones blog.css lacks are design/tools/designdef.py's, and no color stands outside the two token
#| blocks

check-docs:
	@python3 mk/docs.py --check
