# Unring — Dietcoke audio

Suppresseur de résonances qui ne rend pas le son sans vie : au lieu d'écraser tout pic qui dépasse, Unring juge les
résonances à leur durée et ne garde la main que sur ce qui n'est pas musical. Trois détecteurs, une plage réglable à la
souris sur le spectre, mid/side.

- **Ring** : un pic étroit peut sonner librement sur l'attaque, puis il perd 20 dB par durée Ring s'il traîne
  (modes de pièce, sifflements de micro, ring de caisse claire). Le caractère bref (baffle, caisse) reste.
- **De-ess** : énergie de la plage comparée au reste du spectre, réduction large bande jusqu'au seuil.
- **Tame** : correction lente des bosses larges du timbre (honk, harshness) par rapport à la propre courbe de la
  source lissée sur 1,5 octave, à la manière du Stabilizer d'Ozone mais sans courbe cible générique.

Source (pour Ring et les zones rouges) : Mix compare chaque fréquence à la moyenne de sa bande ; Solo compare chaque pic
aux pics voisins, pour qu'une voix ou un instrument seul ne voie pas ses harmoniques traitées comme des résonances.
Les fréquences vides (au-dessus de la coupure d'un MP3 ou d'un sample filtré) sont exclues des comparaisons, et rien
n'est réduit sous −60 dBFS RMS.

Depth plafonne toujours la réduction (dB). Cut / Diffuse : l'excès est atténué ou réinjecté avec une phase aléatoire.
Zones rouges : fréquences qui résonnent souvent au-delà du temps Ring (moyenne 3 s) ; double-clic pour y caler la plage.

Latence : 2048 échantillons (4096 au-delà de 64 kHz), compensée par le DAW.

VST3 (Windows, macOS) et AU (macOS), compilés par GitHub Actions : onglet Actions, dernier build, artefacts.
Le prototype JSFX d'origine est dans `jsfx/Unring.jsfx`.

Build local : `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`
Tests du moteur : `c++ -O2 -std=c++17 -ISource tests/engine_test.cpp -o engine_test && ./engine_test`
Capture de l'interface : `cmake -B build -DUNRING_TESTS=ON && cmake --build build --target UnringSnapshot`

![Interface](docs/interface.png)
