# PLEXIS Z-Drive

Pédale d'overdrive VST3 / Standalone par **PLEXIS Labs**, modélisation « white-box » d'une pédale D-style (schéma ZenDrive fourni).
Même architecture que FlexStrip : JUCE 8, C++20, CMake, GitHub Actions (Windows).

## Chaîne de signal (double précision interne, lissage 20 ms, aucune allocation dans le thread audio)

`In → Cin 470n / 470k (HP 0,7 Hz) → AOP non inverseur → Tone (10k + 50k / 3n3) → Cout 470n → 1k + Volume 100k log A → Out`

| Élément | Modèle |
|---|---|
| Voice | Rg = 1k + 10k lin. en série avec 100n vers le bias : passe-haut `fc = 1/(2π·Rg·100n)` (≈ 145 Hz → 1,6 kHz) et gain `1 + Rf/Rg` |
| Gain | Rf = 1k + 500k lin., en parallèle avec 100 pF et le réseau d'écrêtage |
| Écrêtage | Branche + : 2N7000 (diode) + 2×BAT41 ; branche − : BAT41 + 2N7000. Table I(v) au pas de 1 mV, ADAA 1er ordre exact (antidérivée de l'inverse, `F(i) = i·v − G(v)`) |
| AOP | GBW 1,1 MHz (passe-bas à `GBW/(1+Rf/Rg)`), plafond ±3,5 V avec genou parabolique (ADAA exact) |
| Tone | Passe-bas passif 1er ordre, `R = 10k + 50k·(1−tone)`, C = 3,3 nF (≈ 0,8 – 4,8 kHz) |
| Volume | Loi log A (15 % de la course à mi-course), diviseur 1k / 100k |
| Bypass | Fondu linéaire de 8 ms ; bypass établi = signal sec exact, aucun calcul |

## Hypothèses (le schéma ne les fixe pas — constantes dans `ZDriveDsp.h`, namespace `circuit`)

- 0 dBFS = 0,5 V crête en entrée et en sortie.
- Cf et le GBW sont des passe-bas appliqués au courant avant l'écrêteur : exacts en linéaire, approchés en saturation.
- Sens des potentiomètres : Gain↑ = Rf↑, Voice↑ = Rvoice↓, Tone↑ = plus clair (`kVoiceInverted`, `kToneInverted`).
- Semi-conducteurs = valeurs typiques de fiche technique (2N7000 Vth ≈ 2,0 V, BAT41 Vf ≈ 0,33 V à 1 mA). La dispersion réelle des 2N7000 (0,8–3 V) modifie le caractère.
- Le visuel est une création originale PLEXIS Labs inspirée de la photo ; ni le nom ni le logo du fabricant ne sont repris.

## Compilation

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target PlexisZDrive_VST3
```

VST3 : `build/PlexisZDrive_artefacts/Release/VST3/PLEXIS Z-Drive.vst3` → `C:\Program Files\Common Files\VST3`.
GitHub Actions (`.github/workflows/build.yml`) : onglet **Actions** → dernier run → **Artifacts** (VST3 + Standalone).

## Tests

```
cmake -S . -B build -DZDRIVE_BUILD_TESTS=ON
cmake --build build --target ZDriveDspTests && ./build/ZDriveDspTests
```

Signaux synthétiques : table de l'écrêteur (monotonie, asymétrie ≈ une chute Schottky), solveur et antidérivée, réponse petit signal vs formule analytique, contrôles Voice/Tone/Volume/Gain, harmoniques et asymétrie, limiteur de rails, gain de repliement ADAA vs naïf, fondu de bypass de 8 ms, absence de clics, robustesse 44,1–192 kHz.
Option `-DZDRIVE_BUILD_SNAPSHOT=ON` : outil headless qui rend l'éditeur en PNG et vérifie processeur + état.
