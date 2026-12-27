cmake_minimum_required(VERSION 3.20)
project(KingSlayer CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra)
add_link_options(-static)
set(ASSETS ${CMAKE_SOURCE_DIR}/assets)

add_library(core STATIC src/image.cpp src/canvas.cpp src/logic.cpp src/sound.cpp src/music.cpp src/render.cpp src/game.cpp)
set_source_files_properties(src/render.cpp PROPERTIES COMPILE_OPTIONS "-O3;-ffast-math;-march=x86-64-v2")
set_source_files_properties(src/music.cpp PROPERTIES COMPILE_OPTIONS "-O3;-ffast-math;-march=x86-64-v2")
target_link_libraries(core PUBLIC gdiplus gdi32 ole32 winmm)

# El juego queda listo para jugar en la carpeta bin/
add_executable(KingSlayer WIN32 src/main.cpp)
target_link_libraries(KingSlayer PRIVATE core)
set_target_properties(KingSlayer PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin)

# Si cambia algun sprite se recalculan sus mapas de luz (assets/maps) y se copia todo a bin/
add_executable(make_maps tools/make_maps.cpp)
target_link_libraries(make_maps PRIVATE core)
file(GLOB SPRITES CONFIGURE_DEPENDS ${ASSETS}/*.png ${ASSETS}/relief/*.png)
add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/maps.stamp
  COMMAND make_maps ${ASSETS}
  COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_BINARY_DIR}/maps.stamp
  DEPENDS make_maps ${SPRITES})
add_custom_target(copy_assets ALL COMMAND ${CMAKE_COMMAND} -E copy_directory ${ASSETS} ${CMAKE_SOURCE_DIR}/bin/assets
  DEPENDS ${CMAKE_BINARY_DIR}/maps.stamp)
add_dependencies(KingSlayer copy_assets)

# Regenera los PNG de assets/ (pisa los cambios hechos a mano): cmake --build build --target sprites
add_executable(make_sprites EXCLUDE_FROM_ALL tools/make_sprites.cpp tools/actors.cpp)
set_source_files_properties(tools/actors.cpp PROPERTIES COMPILE_OPTIONS "-O3;-ffast-math")
target_link_libraries(make_sprites PRIVATE core)
add_custom_target(sprites COMMAND make_sprites ${ASSETS})

enable_testing()
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/shots1 ${CMAKE_BINARY_DIR}/shots2 ${CMAKE_BINARY_DIR}/shots3 ${CMAKE_BINARY_DIR}/shots4 ${CMAKE_BINARY_DIR}/shots5 ${CMAKE_BINARY_DIR}/shots6 ${CMAKE_BINARY_DIR}/shots7 ${CMAKE_BINARY_DIR}/shots8 ${CMAKE_BINARY_DIR}/shots9)
add_executable(test_logic tests/test_logic.cpp)
target_link_libraries(test_logic PRIVATE core)
add_test(NAME reglas COMMAND test_logic)
add_executable(script_runner tests/script_runner.cpp)
target_link_libraries(script_runner PRIVATE core)
add_test(NAME partida COMMAND script_runner ${ASSETS} ${CMAKE_SOURCE_DIR}/tests/partida.txt ${CMAKE_BINARY_DIR}/shots1)
add_test(NAME finales COMMAND script_runner ${ASSETS} ${CMAKE_SOURCE_DIR}/tests/finales.txt ${CMAKE_BINARY_DIR}/shots2)
add_test(NAME vistas COMMAND script_runner ${ASSETS} ${CMAKE_SOURCE_DIR}/tests/vistas.txt ${CMAKE_BINARY_DIR}/shots3)
add_test(NAME armaduras COMMAND script_runner ${ASSETS} ${CMAKE_SOURCE_DIR}/tests/armaduras.txt ${CMAKE_BINARY_DIR}/shots4)
add_test(NAME bosque COMMAND script_runner ${ASSETS} ${CMAKE_SOURCE_DIR}/tests/bosque.txt ${CMAKE_BINARY_DIR}/shots5)
add_test(NAME jefe COMMAND script_runner ${ASSETS} ${CMAKE_SOURCE_DIR}/tests/jefe.txt ${CMAKE_BINARY_DIR}/shots6)
add_test(NAME campamento COMMAND script_runner ${ASSETS} ${CMAKE_SOURCE_DIR}/tests/campamento.txt ${CMAKE_BINARY_DIR}/shots7)
add_test(NAME misiones COMMAND script_runner ${ASSETS} ${CMAKE_SOURCE_DIR}/tests/misiones.txt ${CMAKE_BINARY_DIR}/shots8)
add_test(NAME premios COMMAND script_runner ${ASSETS} ${CMAKE_SOURCE_DIR}/tests/premios.txt ${CMAKE_BINARY_DIR}/shots9)
add_executable(test_balance tests/test_balance.cpp)
target_link_libraries(test_balance PRIVATE core)
add_test(NAME dificultad COMMAND test_balance)
add_executable(test_music tests/test_music.cpp)
target_link_libraries(test_music PRIVATE core)
add_test(NAME musica COMMAND test_music)
