# Unring — Dietcoke audio

Suppresseur de résonances pour le mixage et le mastering : il baisse une fréquence seulement pendant qu'elle dépasse de ses voisines.

- **Étroit** : résonances fines (sifflement, ring, note qui perce). Une fréquence n'est baissée que si elle dépasse à la fois de la moyenne autour
  d'elle et des pics voisins : les harmoniques d'une note seule restent en place. Seules les fréquences qui ressortent le plus sont traitées, trois au maximum.
- **Large** : une seule cloche dynamique, posée sur la bosse du timbre qui ressort le plus (dureté, nasal, caisse).
- **Sensibilité** : à partir de quand une fréquence est jugée gênante. **Ring** : temps laissé à l'attaque.
  **Release** : temps de relâchement, plus long dans le grave, plus court dans l'aigu. La détection est plus sévère là où l'oreille est la plus sensible (2,5 à 4 kHz), et le seuil s'adapte au son : sur un son plein de résonances, seul ce qui sort de l'ordinaire est traité. **Profondeur** : réduction maximale.
- **Couper / diffuser** : l'excès est baissé, ou réinjecté avec une phase aléatoire.

La réduction descend du haut du spectre avec son échelle en dB ; un panneau donne la valeur à l'instant, sa fréquence et le maximum.
Rien n'est réduit sous −60 dBFS RMS. Deux moteurs : **direct** (cloches dynamiques, aucune latence) et **spectral** (2048 échantillons de latence, 4096 au-delà de 64 kHz, compensée par le DAW), obligatoire pour Diffuser.

![Interface](docs/interface.png)

## Télécharger

Dernière version vérifiée (liens fixes) : [Unring Windows](https://github.com/V1ancy/Unring/releases/latest/download/Unring-Windows.zip), [Unring Mac](https://github.com/V1ancy/Unring/releases/latest/download/Unring-Mac.zip), [manuel](https://github.com/V1ancy/Unring/releases/latest/download/Unring_Manuel.pdf).

## Build

Build local : `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`
Tests du moteur : `c++ -O2 -std=c++17 -ISource tests/engine_test.cpp -o engine_test && ./engine_test`
Capture de l'interface : `cmake -B build -DUNRING_TESTS=ON && cmake --build build --target UnringSnapshot`

`jsfx/Unring.jsfx` est le prototype de la version 1, avec l'ancienne détection.
