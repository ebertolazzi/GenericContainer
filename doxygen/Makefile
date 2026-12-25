# Build the GenericContainer HTML manual.
#   make html     -> ./docs/html
#   make install  -> copies ./docs/html into ../docs (published site)
#   make clean    -> removes ./docs

DOXYFILE = doxyfile_GC

.PHONY: all html install clean

all: html

html:
	@doxygen $(DOXYFILE)

install: html
	@rm -rf ../docs
	@mkdir -p ../docs
	@cp -R docs/html/. ../docs/
	@touch ../docs/.nojekyll

clean:
	@rm -rf docs
