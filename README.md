# Kingslayer 3D

Versión en C++ con sprites de [Kingslayer-Leandro](https://github.com/leotosi07/Kingslayer-Leandro), de Leandro Garcia Tosi.

## Jugar

**[Descargar la última versión](https://github.com/leotosi07/Kingslayer-3D/releases/latest)** (Windows 10 u 11 de 64 bits). Extraé todo el ZIP y abrí `KingSlayer.exe`; no hay que instalar nada.

¿Encontraste un error? Contalo en [Issues](https://github.com/leotosi07/Kingslayer-3D/issues).

| Acción | Control |
|---|---|
| Caminar | A / D, flechas, o clic en el lugar |
| Entrar / pelear / confirmar | E, Enter o Espacio |
| Elegir en menús | flechas, 1-2-3 o mouse |
| Pausa, guardar y cargar | Esc |
| Pantalla completa | F11 |
| Sonido: todo, solo efectos, silencio | M |
| Ver los mapas de luz por separado | F2 |

Las partidas (hasta 9) se guardan en `saves.txt`, al lado del `.exe`.

## Compilar

Necesita CMake, Ninja y g++ (MinGW). El juego queda en `bin/`; para compartirlo hace falta también la carpeta `bin/assets`.

```
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build -j
```

Solo usa bibliotecas incluidas en Windows (GDI, GDI+, WinMM).

## Iluminación

`src/render.*` ilumina cada píxel en el procesador, repartido en hasta 4 hilos. `F2` muestra cada mapa.

| Técnica | Dónde está |
|---|---|
| Ruido procedural | `src/noise.h`: pisos, charcos, niebla, llamas y grano de los materiales |
| Relieve (normal mapping) | `assets/maps/*_n.png`, calculado del dibujo y de `assets/relief/` |
| Rugosidad | `assets/maps/*_m.png`, canal rojo: define brillo y nitidez del reflejo |
| Oclusión ambiental | canal verde, más la unión con el piso y bajo los pies |
| Sombras suaves direccionales | sol en Camelot; en interiores, las antorchas más cercanas |
| Dispersión subsuperficial | canal azul: piel, hueso, tela y hojas |
| Reflejos planos | charcos, mármol y madera |
| Borde de Fresnel | contorno de personajes y árboles del lado de la luz |

Los colores y luces de cada escenario (`Mood`) están en `src/game.cpp`.

## Archivos

- `src/logic.*`: reglas, armas, enemigos y guardado. Acá se cambia el balance.
- `src/game.*`: pantallas y animaciones. `src/canvas.*`: dibujo. `src/main.cpp`: ventana.
- `src/music.*`: instrumentos y partituras. `src/sound.*`: efectos y mezcla.
- `assets/`: sprites PNG editables. Volvé a compilar para copiarlos a `bin`; los mapas de luz de los escenarios se recalculan solos.
- `tools/actors.cpp`: modela los personajes en 3D, los anima y los convierte a pixel art con sus mapas de luz.
  Cada uno tiene una hoja grande (combate y tienda, cuadros de 224x192) y una chica (mundo, 112x96).
- `tools/make_sprites.cpp`: dibuja escenarios e íconos. `cmake --build build --target sprites` regenera todos
  los PNG y **pisa** los cambios hechos a mano.
- `tools/make_maps.cpp`: calcula los mapas de luz de los escenarios cada vez que cambia uno. Los de personajes los crea `actors.cpp`.
- `tests/`: pruebas de reglas y partidas automáticas con capturas.

## Música

No hay archivos de audio: el juego compone y sintetiza los temas al abrir.

| Zona | Tema |
|---|---|
| Título, nombre e historia | Trompa, cuerdas y arpa, lento |
| Camelot | Laúd y flauta |
| Tienda | Danza alegre |
| Mazmorra | Coro grave, campanas y gotas |
| Pelea | Rápido, con bronces y percusión |
| Rey | Coro, timbales y campana |
| Minijuego secreto | Laúd misterioso |
| Victoria / derrota | Celebración / lamento |

Las melodías están escritas en `src/music.cpp` como `nota/duración` (`A4/3`; `-` es silencio).
`test_music <carpeta>` revisa los temas y los exporta en WAV. El volumen de la música se cambia en `mixAudio`, en `src/sound.cpp`.

## Armaduras

Cada arma trae su armadura. Es un cambio visual: no modifica el daño que recibís.

| Arma | Armadura |
|---|---|
| Rod | Túnica de tela, vincha y pañuelo |
| Dagger | Cuero con tachas y capa corta |
| Rusted axe | Coraza de acero, cota de malla y casco |
| Sword | Placas con oro, sobrevesta, yelmo alado y capa larga |

## Diferencias con el original

- Esquivar ahora hace que tu próximo ataque pegue 50% más; antes no tenía ningún efecto.
- El texto "You miss" aparecía cuando en realidad fallaba el enemigo; ahora dice "It misses".
- El primer golpe es del enemigo. Si caés, tu golpe no llega a contar.
