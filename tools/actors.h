// Personajes modelados en 3D (formas suaves) y convertidos a pixel art con sus mapas de luz.
#pragma once
#include "../src/image.h"
#include <string>

bool makeActors(const std::string& dir);  // hojas grandes (combate y tienda) y chicas (mundo)
Image weaponIcon(int weapon);             // 32x32
