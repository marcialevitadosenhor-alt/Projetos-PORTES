cmake_minimum_required(VERSION 3.25)
project(gabs C)
add_executable(gabs src/main.c)
# sem isto o jogo saia sem otimizacao nenhuma (-O0) e as notas travavam
target_compile_options(gabs PRIVATE -O2 -fno-strict-aliasing)
set_target_properties(gabs PROPERTIES C_STANDARD 17 C_EXTENSIONS ON)
xsdk_add_shaders(gabs src/world.vert src/world.frag src/composite.vert src/composite.frag)
xsdk_add_xex(gabs)
