# ULTIMATE VOCAL – Melodic Edition

Plugin vocal VST3 (Windows 64 bits, C++ / JUCE 8) pensé pour le chant **mélodique, très autotuné, aigu, brillant, aérien et futuriste**, inspiré du style vocal de Lil Uzi Vert.
Un seul plugin, une chaîne complète : **Auto-tune → EQ 8 bandes → Compresseur → Saturation → De-esser → Doubler stéréo → Delay → Reverb**.

![Interface](docs/screenshots/ui_uzi_melodic.png)

---

## Contenu du projet

```
UltimateVocal/
├── CMakeLists.txt              projet JUCE 8 (VST3 + Standalone + tests)
├── build_windows.bat           compilation Windows en un double-clic (+ tests)
├── install_reaper.bat          installation du VST3 pour REAPER (sans admin)
├── .github/workflows/          compilation Windows automatique dans le cloud (GitHub Actions)
├── Source/
│   ├── PluginProcessor.*       processeur audio : paramètres, MIDI, tempo, latence, état
│   ├── PluginEditor.*          interface redimensionnable
│   ├── Parameters.*            75 paramètres automatisables (valeurs par défaut = son « Uzi Melodic »)
│   ├── Presets.*               11 presets d'usine + presets utilisateur (.uvpreset)
│   ├── dsp/                    moteurs audio C++ indépendants de JUCE (testables seuls)
│   │   ├── PitchCorrector.h    auto-tune : détection YIN + resynthèse PSOLA (formants préservés)
│   │   ├── ParametricEQ.h      8 bandes + Low/High Cut 12/24/48 dB/oct (filtres SVF sans clic)
│   │   ├── Compressor.h        compresseur stéréo-lié, genou doux, détecteur log
│   │   ├── DeEsser.h           de-esser split-band indépendant du niveau
│   │   ├── Saturation.h        saturation suréchantillonnée x2 + exciter d'aigus
│   │   ├── Doubler.h           double tracking artificiel + largeur stéréo
│   │   ├── Delay.h             delay synchronisé au tempo, ping-pong, ducking
│   │   ├── Reverb.h            FDN 8 lignes : Room / Hall / Plate
│   │   └── VocalChain.h        chaîne complète, fondus on/off, latence constante
│   └── gui/                    thème noir/violet, knobs néon, analyseur + EQ interactif, graphe de pitch
├── Presets/                    les 11 presets d'usine en fichiers .uvpreset
├── tests/                      tests DSP (43), tests multi-fréquences, test d'hôte VST3
└── docs/
    ├── GUIDE_INSTALLATION_REAPER.md
    └── screenshots/
```

## Compiler

**Windows** : installe *Build Tools for Visual Studio 2022* (« Développement Desktop en C++ »), CMake et Git, puis double-clique `build_windows.bat`. Résultat : `dist\Ultimate Vocal.vst3`. Détails : [docs/GUIDE_INSTALLATION_REAPER.md](docs/GUIDE_INSTALLATION_REAPER.md).

Manuel :
```
cmake -S . -B build -A x64
cmake --build build --config Release --target UltimateVocal_VST3
```
JUCE 8.0.15 est téléchargé automatiquement (ou `-DUV_JUCE_PATH=chemin\vers\JUCE`).

## Ce qui a été testé

Tests objectifs (mesures, pas d'écoute) – `tests/` :

| Module | Vérification | Résultat |
|---|---|---|
| Pitch | note fausse de +47 cents → corrigée | 440,02 Hz (A4), erreur < 0,1 cent |
| Pitch | vibrato ±35 cents en hard-tune | 0,1 cent RMS résiduel |
| Pitch | glissando → marches sur les notes de la gamme | 98 % des trames sur une note de la gamme |
| Pitch | Transpose +12 | formants préservés (pas d'effet « chipmunk »), Formant +6 les déplace |
| Pitch | consonnes / souffle | passent intacts (corrélation 1,000) |
| Pitch | MIDI target | 470 Hz → 493,9 Hz (B4) |
| Pitch LIVE | latence mesurée, justesse, clics | 2,5 ms, 452 Hz → 439,9 Hz, aucun clic |
| Pitch | 44,1 / 48 / 88,2 / 96 / 192 kHz | justesse < 0,5 cent partout |
| EQ | réponse mesurée vs courbe affichée | écart 0,000 dB |
| Compresseur | courbe statique 4:1 | –16,50 dBFS attendu –16,5 |
| De-esser | sifflantes à 70 % | –9 dB, voix sans « s » inchangée |
| Saturation | latence, harmoniques paires/impaires, exciter | conforme |
| Reverb | RT60 mesuré Room/Hall/Plate, stabilité 15 s | conforme, stable |
| Delay | 1/4 à 140 BPM | 428,6 ms exact, ping-pong, ducking –15 dB |
| Chaîne | 60 activations/désactivations + sauts de paramètres | aucun clic |
| Chaîne | 20 000 blocs de réglages aléatoires | aucune valeur NaN/Inf |
| Chaîne | CPU, 8 modules actifs, 48 kHz stéréo | ~5 % d'un cœur |
| Hôte | VST3 compilé chargé dans un hôte, état, programmes, éditeur | OK |

Latence : mode **STUDIO** ≈ 30 ms (déclarée à l'hôte, compensée automatiquement par REAPER) ; mode **LIVE** ≈ **3 ms** pour s'enregistrer en direct.

La compilation Windows se fait sur GitHub Actions (`.github/workflows/build-windows.yml`) : build Visual Studio x64, tests DSP, chargement du `.vst3` compilé sous Windows (effets, presets, sauvegarde des paramètres, latence), validation **pluginval** niveau 10, puis ZIP prêt à installer.

## Licence

Code du projet : le tien. JUCE 8 est distribué sous AGPLv3 ou licence commerciale JUCE (gratuite « Starter » sous un certain chiffre d'affaires) : vérifie les conditions si tu distribues le plugin.
