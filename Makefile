all:
	@meson setup builddir
	meson compile -C builddir && ./builddir/app