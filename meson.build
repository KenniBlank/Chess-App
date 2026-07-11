project(
	'sdldemo',
	['c', 'cpp'],
	default_options: [
		'c_std=c99',
		'cpp_std=c++20',
		'warning_level=3',
		'default_library=static'
	]
)

python = import('python').find_installation('python3')
run_command(
	python, '-c',
	'import shutil, sys; shutil.copytree(sys.argv[1], sys.argv[2], dirs_exist_ok=True)',
	meson.current_source_dir() / 'resources',
	meson.current_build_dir() / 'resources',
	check: true
)

incs = include_directories('include', is_system: true)
deps = [
	dependency('sdl3', required: true),
	dependency('sdl3-ttf', required: true),
	dependency('sdl3-image', required: true)
]

sources = files(
	'src/ChessEngine/private/GenerateMoves.cpp',
	'src/ChessEngine/private/Other.cpp',
	'src/ChessEngine/Public.cpp',
	'src/main.cpp' # 'src/clay_renderer_SDL3.c' is included in this itself
)

add_project_arguments(
	'-DASSET_PATH="resources/"',
	language: 'cpp'
)

cc = meson.get_compiler('cpp')
if cc.get_id() == 'gcc' or cc.get_id() == 'clang'
	add_project_arguments(
	'-Wno-missing-field-initializers',
	'-Wno-sign-compare',
	'-Wno-narrowing',
	'-Wno-pedantic', # Silences the "ISO C++ forbids compound-literals" warning
	language: 'cpp'
)
endif

executable(
	'app',
	sources,
	include_directories: incs,
	dependencies: deps,
	win_subsystem: 'windows',
	install: true,
)