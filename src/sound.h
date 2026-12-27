// Musica y efectos: se sintetizan al arrancar (no hay archivos de audio) y se mezclan en un hilo propio.
#pragma once
#include "music.h"
enum class Sfx { Select, Swing, Hit, Hurt, Dodge, Coin, Buy, Deny, Die, Win, Lose, Howl, Block, Heal, Level, Count };

void soundInit();   // sin placa de sonido el juego sigue, en silencio
void soundStop();
void play(Sfx s);
void music(Track t, bool soft = false);  // funde hacia ese tema; soft = mas bajo, con un menu abierto
Track currentMusic();
const char* cycleSound();  // todo -> solo efectos -> silencio; devuelve el texto para mostrar

// Para las pruebas: prepara los sonidos sin abrir la placa y mezcla a mano.
void soundPrepare();
void mixAudio(int16_t* stereo, int frames);
