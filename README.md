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
| Tomar una poción fuera de una pelea | P |
| Diario: misiones y reliquias | J |
| Pausa, guardar y cargar | Esc |
| Pantalla completa | F11 |
| Sonido: todo, solo efectos, silencio | M |
| Ver los mapas de luz por separado | F2 |

Las partidas (hasta 9) se guardan en `saves.txt`, al lado del `.exe`.

## Cómo se juega

La puerta del castillo está cerrada: la llave la lleva el Gran Lobo, al fondo del bosque. Juntá oro en la mazmorra, mejorá tu arma y cruzá el bosque hasta su guarida.

En cada turno el enemigo **anuncia lo que va a hacer** y vos respondés:

| Acción | Energía | Qué hace |
|---|---|---|
| Attack | +1 | Golpe normal |
| Block | +1 | Recibís un tercio del daño, sin veneno ni robo |
| Dodge | -1 | Evitás el golpe y tu próximo ataque pega 50% más |
| Habilidad del arma | -2 | Rod: aturde. Dagger: envenena. Axe: rompe la guardia. Sword: doble daño y te cura |
| Potion | 0 | Recuperás la mitad de la vida antes de que el enemigo actúe |

| El enemigo anuncia | Qué conviene |
|---|---|
| Strike | Responder, o esquivar para contraatacar |
| Heavy blow | Esquivar o bloquear: pega el doble |
| Guard | Curarte o romperla con el hacha: tus golpes hacen un tercio |
| Venom | Esquivar o bloquear, o te envenena 3 turnos |
| Howl | Atacar: ese turno no pega, pero después pega más fuerte |
| Steal | Esquivar o bloquear; lo robado vuelve si ganás |

Al subir de nivel elegís fuerza, vida o energía. En el bosque hay seis peleas y un jefe; lo que vencés queda vencido, y a mitad de camino hay una fogata para descansar una vez por viaje.
Si caés, despertás en el pueblo con la mitad del oro y conservás tu avance.

### Misiones, cofres y reliquias

Los vecinos con un **!** encima tienen un pedido; con un **?**, ya podés cobrarlo.

| Quién | Qué pide | Premio |
|---|---|---|
| Elda, la curandera | 5 hongos dorados del bosque | Healer's Herbs: las pociones curan 75% |
| Tom | Su caballito de madera | Lucky Coin: 12% de golpes críticos |
| Bram, el veterano | Dar descanso a 5 soldados de la mazmorra | Veteran's Shield: bloquear frena el doble |
| El tendero | Su caja fuerte robada | 10% de descuento para siempre |

Hay siete cofres: dos en el pueblo (uno se abre con la llave del castillo) y cinco en el bosque, contando la caja del tendero. Dos guardan reliquias: Silk Cloak (inmune al veneno) y Wolf Fang (tus golpes te curan un poco).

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

- `src/logic.*`: reglas, armas, enemigos y guardado. El balance está en las tablas del principio de `logic.h`.
- `src/game.*`: pantallas y animaciones. `src/canvas.*`: dibujo. `src/main.cpp`: ventana.
- `src/music.*`: instrumentos y partituras. `src/sound.*`: efectos y mezcla.
- `assets/`: sprites PNG editables. Volvé a compilar para copiarlos a `bin`; los mapas de luz de los escenarios se recalculan solos.
- `tools/actors.cpp`: modela los personajes en 3D, los anima y los convierte a pixel art con sus mapas de luz.
  Cada uno tiene una hoja grande (combate y tienda, cuadros de 224x192) y una chica (mundo, 112x96).
- `tools/make_sprites.cpp`: dibuja escenarios e íconos. `cmake --build build --target sprites` regenera todos
  los PNG y **pisa** los cambios hechos a mano. `make_sprites assets wolf` rehace un solo personaje y `make_sprites assets vecinos`, los vecinos, cofres y reliquias.
- `tools/make_maps.cpp`: calcula los mapas de luz de los escenarios cada vez que cambia uno. Los de personajes los crea `actors.cpp`.
- `tests/`: pruebas de reglas y partidas automáticas con capturas. `test_balance` juega cientos de partidas y muestra qué tan difícil es cada enemigo.

## Música

No hay archivos de audio: el juego compone y sintetiza los temas al abrir.

| Zona | Tema |
|---|---|
| Título, nombre e historia | Trompa, cuerdas y arpa, lento |
| Camelot | Laúd y flauta |
| Tienda | Danza alegre |
| Bosque | Arpa y flauta, lento |
| Mazmorra | Coro grave, campanas y gotas |
| Pelea | Rápido, con bronces y percusión |
| Gran Lobo | Tambores y metales, muy rápido |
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

- El combate es por turnos con intenciones, energía, bloqueo, habilidades, pociones y niveles; en el original solo se atacaba o esquivaba.
- El bosque y sus enemigos son nuevos, y el Rey queda detrás de una puerta con llave. Armas, vida, oro y daño tienen otros números.
- La vida tiene un máximo. Al perder se vuelve al pueblo en lugar de empezar de cero.
- El minijuego secreto se juega una vez por victoria.
- El primer golpe es del enemigo. Si caés, tu golpe no llega a contar.

Las partidas guardadas con las versiones 0.1 y 0.2 siguen funcionando. Las de la 0.1 conservan arma, oro, vida y experiencia (que se convierte en niveles al ganar la próxima pelea), pero tienen que conseguir la llave.
