cmake_minimum_required(VERSION 3.25)
project(gabs C)
add_executable(gabs src/main.c)
# Sem isto o CMake compila em -O0 (nenhum tipo de build definido) e o jogo, que desenha
# 1280x720 na CPU e decodifica OGG, cai para 9-17 quadros por segundo.
target_compile_options(gabs PRIVATE -O2 -fno-strict-aliasing)
set_target_properties(gabs PROPERTIES C_STANDARD 17 C_EXTENSIONS ON)
xsdk_add_shaders(gabs src/world.vert src/world.frag src/composite.vert src/composite.frag)
xsdk_add_xex(gabs)
