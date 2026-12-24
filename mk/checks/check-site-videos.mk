CHECKS += check-site-videos
#| the home page's YouTube videos are the ones of `site/videos.json` (`tools/site-videos-check.py`):
#| the site is built, and in every language the four quotes, their order, their translations,
#| the second each video starts at and the list are what the data says; made-up channels then try
#| the rule at the top of `mk/site_videos.py`, which says who stands there

check-site-videos:
	@python3 tools/site-videos-check.py
