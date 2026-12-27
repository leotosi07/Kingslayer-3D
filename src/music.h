// Temas musicales: se componen y sintetizan por codigo al abrir el juego (no hay archivos de audio).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

enum class Track { None, Title, Town, Store, Dungeon, Battle, King, Secret, Win, Lose, Forest, Beast, Count };
inline constexpr int AUDIO_RATE = 32000;

// Devuelve el tema en estereo intercalado; el final enlaza con el principio.
// problems (opcional) recibe errores de partitura, como un compas incompleto.
std::vector<int16_t> composeTrack(Track t, std::string* problems = nullptr);
const char* trackName(Track t);

enum class Instrument { Lute, Harp, Flute, Strings, Choir, Brass, Bass, Bell, Count };
std::vector<float> testNote(Instrument i, float freq, float seconds);  // una nota sola, para medir la afinacion
