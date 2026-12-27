# King Slayer 3D: contexto para retomar el proyecto

El README explica cómo se juega, cómo se compila y qué hay en cada archivo. Acá va lo que no se ve en el código.

## Forma de trabajo

- Conversación, README y comentarios en español; textos del juego en inglés, como el original.
- Commits, push y versiones públicas: solo cuando el dueño del proyecto lo pide. Suele probar el juego antes de publicar.
- `bin/saves.txt` es su partida real. No borrarla ni escribirla en pruebas; `script_runner` usa su propia carpeta.
- Solo bibliotecas de Windows (GDI, GDI+, WinMM) y enlace estático: el juego tiene que abrir sin instalar nada.

## Decisiones y su porqué

- **Combate por intenciones.** Con las reglas originales casi todo moría de un golpe y la partida duraba minutos. El enemigo anuncia su turno para que elegir importe más que la suerte.
- **Llave del castillo.** La lleva el Gran Lobo, para que el Bosque no se pueda saltear. Vale también para partidas viejas.
- **Perder no reinicia.** Se vuelve al pueblo con la mitad del oro. El veneno nunca mata.
- **Fogata** una vez por viaje y **minijuego secreto** una vez por victoria: sin límite, daban vida u oro infinitos.
- **Los premios de misiones son sobre todo reliquias, con poco oro.** Con más oro, hacer misiones acortaba la partida a la mitad.
- **La armadura es solo visual.** Fue un pedido explícito.
- **Personajes en 3D convertidos a sprites** (`tools/actors.cpp`): los dibujados a mano no alcanzaban la calidad pedida.
- **Música y efectos** fueron aprobados: no cambiar los temas existentes sin que lo pida.

## Al cambiar algo

- **Balance:** mirar antes y después `build/test_balance`. Números de referencia de la 0.3, jugando atento: 38 peleas sin explorar, 26 con misiones y cofres; el Rey se vence 80% de las veces con espada y nivel 5, y casi siempre con todas las reliquias.
- **Guardado:** los campos nuevos van al final de los números y las líneas viejas deben seguir cargando. `test_logic` tiene ejemplos de la 0.1 y la 0.2.
- **Guiones de `tests/*.txt`:** dependen de distancias y del orden de los botones. Si se mueve un lugar o un botón, hay que ajustarlos. Las capturas quedan en `build/shots*`: mirarlas, porque los guiones no detectan errores visuales.
- **Bosque:** cada objeto está ubicado detrás de un enemigo (`FOREST_X`, `FOREST_CHEST`, `CAP_X` en `game.cpp`), con al menos 45 píxeles entre cosas para que no se pisen los carteles.
- **Windows:** no llamar `near` ni `far` a una variable, porque son macros de `windows.h`.

## Publicar una versión

1. Compilar y pasar todas las pruebas (`ctest --test-dir build -j 6`).
2. ZIP en `dist/KingSlayer-X.Y.zip` con una carpeta `KingSlayer`: el ejecutable, `assets` sin `relief` y `LEEME.txt`. Nunca `saves.txt`.
3. Commit en `main`, push y `gh release create vX.Y` con el ZIP y notas en español.
4. Descargar el ZIP publicado y compararlo con el local.

## Pendiente

- **Las Criptas:** tercera zona, con enemigos, música y el Nigromante.
- **Las Murallas** y el **Rey en dos fases.**
- Ideas sin decidir: mazmorra infinita y niveles de dificultad.
- Falta medir: duración real en minutos con personas (solo hay simulaciones).
