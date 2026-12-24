CHECKS += check-blog
#@ handhelds
#| zyperos.com's blog, built as Cloudflare Pages builds the site (mk/blog.py): title and
#| description lengths, structured data, every link and picture reaching a file (or a path in
#| `_redirects`, such as `/tip`), every post in the sitemap, llms.txt and llms-full.txt, the landing page's
#| colors, and each handheld page (site/handhelds/) in the sitemap and llms.txt, with its own llms.txt, share card
#| and structured data (SoftwareApplication, HowTo, FAQPage, BreadcrumbList); and the home page, every post and
#| handheld page in each of ZyperOS's languages (site/i18n/, mk/site_i18n.py, mk/blog_i18n.py): each built, in the
#| sitemap, with hreflang links to the others, and every text translated, its marks and links kept
