require 'fileutils'

# doxygen >= 1.13 writes CSS relative colors, e.g.
#   hsl(from var(--note-color-bg) h s calc(l + var(--fragment-highlight-filter)))
#   hsl(from #f8d1cc h s calc(l + -3))
# which the libsass compiler used by doxysphinx cannot parse ("Function hsl is
# missing argument $saturation"), so `make doxysphinx` aborts. Replace them by
# the base color (only the hover highlight of admonition fragments is lost).
['./doxygen/html/doxygen.css'].each do |css|
  next unless File.exist?(css)
  txt = File.read(css)
  # with HTML_COLORSTYLE = LIGHT the colors are literals: hsl(from #f8d1cc h s calc(l + -3))
  fix = txt.gsub(/hsl\(from (var\(--[\w-]+\)|#\h+) h s calc\(l \+ (?:var\(--[\w-]+\)|-?[\d.]+)\)\)/, '\\1')
  if fix != txt
    File.write(css, fix)
    puts "filter: patched CSS relative colors in #{css}"
  end
end

# doxygen adds a hidden link to doxygen_crawl.html (a page for web crawlers)
# that doxysphinx does not publish: drop it to avoid a broken link
['./doxygen/html/index.html'].each do |page|
  next unless File.exist?(page)
  txt = File.read(page)
  fix = txt.gsub('<a href="doxygen_crawl.html"></a>', '')
  File.write(page, fix) if fix != txt
end

