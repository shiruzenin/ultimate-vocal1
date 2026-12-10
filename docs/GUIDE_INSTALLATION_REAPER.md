# ULTIMATE VOCAL – Melodic Edition
## Guide d'installation et d'utilisation dans REAPER (Windows 64 bits)

---

### 1. Obtenir le plugin compilé

**Le ZIP `UltimateVocal-Windows-x64.zip` contient déjà le plugin compilé** (par GitHub Actions sur un PC Windows 64 bits) :

| Élément du ZIP | Rôle |
|---|---|
| `Ultimate Vocal.vst3` | le plugin (c'est un **dossier**, à copier en entier) |
| `Ultimate Vocal.exe` | version autonome, pour tester sans REAPER |
| `install_reaper.bat` | installation en un double-clic |
| `Presets\` | les 11 presets d'usine en fichiers `.uvpreset` |
| `Rapports de test\` | les vérifications faites sous Windows (`TEST_REPORT.txt`, `pluginval.txt`, captures) |

Pour recompiler toi-même (après une modification du code), deux options :

**A. GitHub (automatique)** : chaque envoi (*push*) sur la branche `main` du dépôt relance la compilation et les tests. Le nouveau ZIP apparaît dans l'onglet *Actions* (rubrique *Artifacts*) et sur la branche `windows-build`.

**B. Sur ton PC**

1. Installe les outils gratuits (une seule fois) :
   - **Build Tools for Visual Studio 2022** : https://visualstudio.microsoft.com/fr/downloads/ (rubrique *Outils pour Visual Studio*). Dans l'installateur, coche **« Développement Desktop en C++ »**.
   - **CMake** : https://cmake.org/download/ (coche *Add CMake to the system PATH*).
   - **Git** : https://git-scm.com/download/win
2. Double-clique sur **`build_windows.bat`** dans le dossier du projet.
   - La 1re fois, JUCE 8 est téléchargé automatiquement (2 à 5 min), puis la compilation prend 3 à 8 min.
   - Le script lance aussi les tests audio de chaque module et affiche `tests : OK`.
3. Le plugin compilé est dans **`dist\Ultimate Vocal.vst3`** (avec une version Standalone `dist\Ultimate Vocal.exe` pour tester sans REAPER).

---

### 2. Installer le plugin

Décompresse le ZIP (clic droit → *Extraire tout*), puis :

**Automatique** : double-clique sur **`install_reaper.bat`**.
Il copie le plugin dans `%LOCALAPPDATA%\Programs\Common\VST3` (dossier VST3 utilisateur que REAPER scanne par défaut, aucun droit administrateur nécessaire) et crée le dossier des presets utilisateur `Documents\Ultimate Vocal\Presets`.

**Manuel** : copie le dossier `Ultimate Vocal.vst3` entier dans
`C:\Program Files\Common Files\VST3\` (droits administrateur requis).

> Le plugin est compilé avec le runtime C++ intégré : aucun « Visual C++ Redistributable » n'est nécessaire.

---

### 3. Le faire apparaître dans REAPER

1. Ouvre REAPER → **Options → Preferences → Plug-ins → VST**.
2. Vérifie que la liste des chemins contient `%COMMONPROGRAMFILES%\VST3` et `%LOCALAPPDATA%\Programs\Common\VST3` (présents par défaut).
3. Clique sur **Re-scan** (ou *Clear cache/re-scan* si le plugin n'apparaît pas). Redémarrer REAPER fonctionne aussi.
4. Sur ta piste voix, clique sur **FX** → tape `Ultimate` → choisis **VST3: Ultimate Vocal (UV Audio)**.

---

### 4. Premier réglage (30 secondes)

1. **Règle la tonalité du morceau** : clique sur la note fondamentale sur le petit clavier (KEY) et choisis la gamme (Minor, Major, Pentatonic…). C'est le réglage le plus important : un auto-tune dans la mauvaise tonalité sonne faux.
   - Tu ne connais pas la tonalité ? Choisis **Chromatic** : le plugin corrige vers le demi-ton le plus proche.
2. Choisis un preset en haut (menu central). Les presets **ne changent jamais la tonalité** : tu peux les parcourir avec `<` `>` pendant la lecture.
3. Ajuste le gain d'entrée (**INPUT**) pour que la voix crête autour de –12 à –6 dBFS : le compresseur et le de-esser sont réglés pour ce niveau.

---

### 5. Les presets

| Preset | Usage |
|---|---|
| **Uzi Melodic** | Le son signature : hard-tune rapide mais musical, aigus aériens, doubles larges, delay ping-pong à la noire, hall doux. Réglage par défaut. |
| **Uzi Dreamy** | Mélodies flottantes : correction plus douce, échos longs et sombres, grand hall. |
| **Uzi Hyperpop** | Brillant et énergique : correction robotique instantanée, formants +2,5 demi-tons, exciter agressif, plate court. |
| **Uzi Futuristic** | Robotique / « alien » : marches d'escalier nettes, éclat métallique, delay croche pointée. |
| **Uzi Ad-Libs** | Couche d'ad-libs aiguë : +1 octave avec formants relevés, bas allégé, échos rebondissants. À mettre sur une piste séparée. |
| **Hyperpop** | Hyperpop maximal : formants +5, saturation forte, compression écrasée. |
| **Dreamy Vocals** | Doux et cinématique : correction naturelle, hall de 6 s. |
| **Hard Autotune** | L'effet auto-tune pur (vitesse 0 ms, notes plates). |
| **Space Vocals** | Échos blanche pointée, hall de 9 s, doubles très larges. |
| **Bright Rap** | Voix rap en avant : correction discrète, présence + air, room courte. |
| **Natural Tune** | Point de départ neutre : correction transparente, EQ à plat, sans effets d'espace. |

- Les presets apparaissent aussi dans le menu de presets de REAPER (programmes VST3).
- **SAVE** enregistre tes propres presets dans `Documents\Ultimate Vocal\Presets` ; ils apparaissent dans la section *USER*.
- Le dossier `Presets\` du projet contient les presets d'usine au format `.uvpreset` (sauvegarde / partage). Copie-les dans `Documents\Ultimate Vocal\Presets` pour les voir dans *USER*.

---

### 6. Les modules (tous activables avec leur bouton ⏻)

**PITCH – auto-tune**
- **Retune Speed** : 0 ms = correction instantanée (le son « melodic trap »), 20–60 ms = plus naturel.
- **Character** : 0 % = naturel (garde une partie du vibrato, glisse entre les notes) → 100 % = robot (notes plates, sauts instantanés en « escalier »).
- **Humanize** : relâche la correction sur les notes tenues longtemps.
- **Amount** : quantité de correction.
- **Formant** : timbre plus clair/jeune (+) ou plus sombre (–) sans changer la note.
- **Transpose** : décale la voix (±12 demi-tons). +12 avec Formant +3/+4 = ad-libs aigus.
- **MIDI** : les notes MIDI tenues deviennent la gamme cible (voir §8).
- **LIVE** : mode faible latence (≈ 3 ms) pour t'enregistrer en t'écoutant à travers le plugin (voir §9).
- Le graphe montre ta voix (trait bleu clair) et la voix corrigée (trait violet).

**EQ 8 bandes** : déplace les points directement sur le spectre (glisser = fréquence/gain, molette = Q, double-clic = remise à 0 dB). `LC` / `HC` = coupe-bas / coupe-haut (pente 12/24/48 dB/oct).

**COMPRESSOR** : Threshold, Ratio, Attack, Release, Makeup + vu-mètre de réduction de gain (GR).

**SATURATION** : Drive, Character (0 % chaud/harmoniques paires → 100 % brillant/exciter d'aigus), Mix.

**DE-ESSER** : Frequency (zone des « s ») et Intensity. Placé après l'EQ et la saturation pour attraper les sifflantes qu'ils ajoutent.

**STEREO DOUBLER** : Mix, Width, Detune (désaccord des doubles), Spread (écart de timing).

**DELAY** : SYNC au tempo de REAPER (1/32 à 1/1, pointé, triolet) ou temps libre en ms, Feedback, Mix, mode Ping-Pong / Stereo / Mono, Width, Tone (répétitions sombres ↔ brillantes), **Duck** (les échos baissent quand tu chantes et ressortent dans les silences).

**REVERB** : Room / Hall / Plate, Decay, Pre-Delay, Tone, Mix.

Chaîne du signal : `Pitch → EQ → Compresseur → Saturation → De-esser → Doubler → Delay → Reverb`.

---

### 7. Automatisation

Tous les paramètres (75) sont automatisables : dans la fenêtre FX, clique sur **Param** → *Show track envelope* et choisis le paramètre, ou bouge un bouton pendant la lecture en mode d'automation *Write/Latch*. Les changements (y compris activer/désactiver un module ou changer de preset) se font sans clic grâce aux fondus internes.

---

### 8. Mode MIDI (cibles de notes)

Pour forcer les notes exactes de ta mélodie :
1. Active le bouton **MIDI** dans le module PITCH.
2. Mets un item MIDI **sur la piste de la voix** (REAPER accepte audio + MIDI sur la même piste), ou crée un *send* depuis une piste MIDI vers la piste voix (Audio : *None*, MIDI : *All*).
3. Les notes tenues (toutes octaves) deviennent la gamme cible ; sans note tenue, la gamme KEY/SCALE reprend la main.

---

### 9. Latence : mode STUDIO et mode LIVE

| Mode | Latence | Quand l'utiliser |
|---|---|---|
| **STUDIO** (par défaut) | ≈ 30 ms, **compensée automatiquement** par REAPER à la lecture | mixage, rendu final : meilleure qualité, formants préservés, bouton *Formant* actif |
| **LIVE** (bouton `LIVE` du module PITCH) | **≈ 3 ms** (2,5 ms d'auto-tune + 0,5 ms de saturation) | **enregistrement** en t'écoutant au casque à travers le plugin |

Méthode conseillée pour enregistrer :
1. Arme la piste, active le monitoring (icône haut-parleur), clique sur **LIVE** : l'en-tête affiche `3.0 MS LATENCY – LIVE`.
2. Enregistre tes prises : tu entends ta voix autotunée sans décalage gênant.
3. Pour le mixage, désactive **LIVE** : le plugin repasse en STUDIO, REAPER compense les 30 ms et tout reste calé.

À savoir :
- La latence totale entendue = latence de ta carte son (taille de buffer) + 3 ms. Pour le monitoring, règle le buffer à 128 ou 256 échantillons (*Preferences → Audio → Device*).
- En LIVE, les formants suivent la hauteur (*Formant* sans effet). Sur une petite correction c'est inaudible ; sur *Transpose* +12, la voix prend un timbre « chipmunk ».
- Les presets ne changent jamais le mode LIVE/STUDIO.

---

### 10. Recette « son Uzi » sur un morceau

1. Piste **lead** : *Uzi Melodic*, bonne tonalité, Retune 0–8 ms, Character 70–100 %.
2. Piste **ad-libs** : *Uzi Ad-Libs* (ou *Uzi Hyperpop*), panoramique légèrement décalé.
3. Refrain plus planant : automatise le **Mix** du Delay et de la Reverb vers le haut, ou passe sur *Uzi Dreamy*.
4. Trop de « s » ? Monte **Intensity** du De-esser avant de baisser l'air de l'EQ.
5. Voix trop sèche/proche ? Monte **Pre-Delay** (40–60 ms) et le **Duck** du delay plutôt que le Mix : l'espace grandit sans noyer les paroles.

---

### 11. Dépannage

| Problème | Solution |
|---|---|
| Le plugin n'apparaît pas | *Options → Preferences → Plug-ins → VST → Clear cache/re-scan*. Vérifie que `Ultimate Vocal.vst3` est un **dossier** complet copié dans un des chemins VST3. |
| La voix sonne faux | Mauvaise tonalité : vérifie KEY/SCALE ou essaie *Chromatic*. |
| Effet trop robotique | Retune Speed 20–40 ms, Character 30–50 %, Humanize 30 %. |
| Craquements | Augmente la taille de buffer audio (*Preferences → Audio → Device*), 256 ou 512 échantillons. |
| Police différente sur l'interface | L'interface utilise *Bahnschrift* (incluse dans Windows 10/11) ; sinon une police système est utilisée. |
