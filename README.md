# Dauphins acoustique

Voir la [simulation C++ du vitrage](docs/simulation-vitre.md) pour comparer les spectrogrammes côté eau et côté air.

Capture simultanée de plusieurs entrées audio sous Linux, puis production d'un WAV et d'un spectrogramme PNG **pour chaque source**. Le programme peut aussi analyser un WAV mono PCM 16 bits déjà enregistré. Les fichiers restent séparés pour pouvoir comparer micro interne, HydroMoth et capteur piézo.

Pendant la capture, un niveau RMS et une crête en dBFS sont affichés environ chaque seconde pour chaque entrée. L'option `--live` ouvre une fenêtre X11 avec un spectrogramme glissant **en direct** et, juste dessous, le module de la dernière FFT pour chaque source. Les PNG complets sont générés après l'arrêt.

## Installation

```bash
sudo apt install cmake g++ pkg-config libasound2-dev libpng-dev libx11-dev
cmake -S . -B build
cmake --build build -j
```

## Trouver les entrées

```bash
./build/dauphins-live --list
arecord -l
```

`--list` affiche les entrées physiques ALSA utilisables, avec des noms `plughw:carte,périphérique`. Les numéros de carte changent quand on rebranche les appareils. Pour l'instant, l'HydroMoth n'apparaît pas dans `lsusb` / `arecord -l` sur ce PC : le code ne peut pas le capturer avant que le système le reconnaisse. Le capteur piézo a besoin d'un préampli/conditionnement adapté et d'un CAN exposé au PC comme entrée ALSA ; un piézo brut n'est pas un périphérique USB.

## Capturer

Une seule entrée, micro interne (exemple : adapter le numéro de carte à `--list`) :

```bash
./build/dauphins-live --source pc=plughw:1,6@48000 --duration 10
./build/dauphins-live --source pc=plughw:1,6@48000 --duration 60 --live
./build/dauphins-live --source pc=plughw:1,6@48000 --duration 60 --live \
  --live-width 1200 --live-height 300 --window-seconds 5 \
  --max-hz 12000 --fft 2048 --hop 256
```

Trois entrées en parallèle **lorsqu'elles sont toutes présentes** :

```bash
./build/dauphins-live \
  --source pc=plughw:1,6@48000 \
  --source hydromoth=plughw:2,0@384000 \
  --source piezo=plughw:3,0@96000 \
  --duration 60 --live --window-seconds 10 --out captures
```

Les trois nombres après `@` sont des fréquences **demandées**, à adapter aux périphériques. `plughw` peut rééchantillonner : demander 384 kHz à un micro interne ne crée pas d'information au-delà de sa bande passante. Utiliser `hw:2,0` si on veut imposer le taux matériel natif et détecter explicitement un format non pris en charge. Une source absente est signalée dans `session.csv` et n'empêche pas les autres d'être enregistrées ; le programme retourne néanmoins un code d'erreur. `Ctrl+C` finalise les WAV acquis.

La fenêtre `--live` nécessite une session graphique Linux (`DISPLAY`). Chaque voie indique le nom de la source, la fréquence maximale et le niveau. Sur le **spectrogramme du haut**, l'axe horizontal couvre les dernières 10 secondes (`--window-seconds` de 1 à 60), l'axe vertical monte de 0 Hz à `--max-hz` ou à la fréquence de Nyquist. Sur la **courbe FFT du bas**, l'axe horizontal est la fréquence et l'axe vertical le niveau de −100 à 0 dBFS, calculé sur la dernière fenêtre de Hann. Fermer la fenêtre ou appuyer sur `q` / Échap arrête la capture et finalise les WAV.
Si plusieurs voies dépassent la hauteur de l'écran, la molette ou Page précédente / Page suivante permet de parcourir les panneaux.

La taille par défaut de chaque panneau est 720 × 180 pixels. `--live-width` (320..1600) et `--live-height` (100..500) augmentent la **résolution affichée** ; choisir une taille qui tient à l'écran pour toutes les voies. Pour le micro interne à 48 kHz, `--max-hz 12000` concentre les pixels verticaux sur les fréquences utiles ; `--window-seconds 5` détaille davantage les événements dans le temps. `--fft 2048` donne une fenêtre de 42,7 ms et des bins espacés de 23,4 Hz ; `--hop 256` produit une nouvelle trame toutes les 5,3 ms. Une FFT plus longue améliore l'espacement fréquentiel mais étale les événements brefs. Pour l'HydroMoth à 384 kHz, garder `--max-hz` assez élevé pour couvrir la bande ultrasonore recherchée.

Chaque session crée un dossier UTC `captures/AAAAMMJJ-HHMMSS/` :

- `pc.wav`, `hydromoth.wav`, `piezo.wav` : PCM 16 bits mono pour les sources disponibles ;
- `pc/spectrogram.png`, etc. : temps de gauche à droite, fréquence de bas en haut ;
- `pc/levels.csv` : RMS, crête en dBFS et nombre d'échantillons saturés, par blocs de 0,1 s ;
- `pc/spectral_peaks.csv` : fréquence et niveau du pic spectral de chaque trame FFT ;
- `pc/analysis.txt` : paramètres, axes et unités ;
- `session.csv` : appareil demandé, taux demandé, démarrage Unix en nanosecondes, nombre d'échantillons, reprises ALSA et erreurs.

L'image regroupe les trames dans 1600 colonnes maximum et les fréquences dans 900 lignes maximum, en retenant le niveau maximal par cellule. Sa palette va de −100 à 0 dBFS. Il s'agit d'un outil d'exploration : un pic spectral ne constitue pas à lui seul une détection fiable de clic ou de sifflement de dauphin.

## Analyser un enregistrement existant

```bash
./build/dauphins-live --analyze test.wav
./build/dauphins-live --analyze test.wav --out analyses/test --fft 4096 --hop 1024 --max-hz 150000
```

## Extraire un vecteur d'impulsions candidates

```bash
# Micro interne à 48 kHz : test de la mécanique de détection, limité à 24 kHz.
./build/dauphins-live --analyze test.wav --out analyses/clics-pc \
  --detect-clicks --click-low-hz 5000 --click-high-hz 20000

# HydroMoth à 384 kHz, une fois reconnu et enregistré par ALSA.
./build/dauphins-live --analyze hydromoth.wav --out analyses/clics-hydromoth \
  --detect-clicks --click-low-hz 10000 --click-high-hz 150000
```

On peut aussi ajouter `--detect-clicks` et ses réglages à une commande de capture : l'extraction a lieu après la fin de chaque WAV. `--click-threshold-db 12` (défaut) règle l'excès d'énergie locale par rapport au bruit, `--click-min-peak-dbfs -70` le niveau minimal dans la bande filtrée, et `--click-gap-ms 1` le regroupement de déclenchements proches. Les fréquences de bande sont impérativement inférieures à la fréquence de Nyquist du WAV.

Pour chaque source analysée, le programme ajoute `click_candidates.csv` (indice de l'échantillon, temps, pic, excès de niveau, durée), `impulses.wav` (même durée et fréquence d'échantillonnage que l'entrée, un seul échantillon non nul par candidat) et `click_detector.txt` (réglages). En notation, le WAV contient le vecteur `d[n] = Σ δ[n - nᵢ]`, où les `nᵢ` sont les indices du CSV.

Le premier étage filtre la bande choisie, calcule une énergie locale par convolution sur environ 0,25 ms, puis compare celle-ci à un bruit de fond adapté sur 50 ms. Les événements longs sont écartés et les pics trop rapprochés sont regroupés. **Un clic candidat n'est pas reconnu comme dauphin** : un choc sur la vitre, un autre animal ou un bruit mécanique peut déclencher. Il faudra annoter des enregistrements réels de chaque capteur, mesurer précision/rappel et faux positifs, puis envisager un filtre adapté (convolution avec un clic de référence) ou un classifieur sur les trains de clics. La fonction de transfert et la bande passante seront différentes pour micro devant la vitre et piézo couplé.

Le spectrogramme utilise une fenêtre de Hann et une FFT calculée sur les échantillons PCM. `--max-hz` est limité à la fréquence de Nyquist du WAV. Les sorties sont en dBFS ; **aucune calibration acoustique** n'est appliquée. Les captures simultanées démarrent dans des threads distincts et les horodatages indiquent leur départ logiciel : elles ne sont pas synchronisées au niveau de l'échantillon. Les horloges de deux périphériques USB peuvent dériver ; comparer des phases ou estimer une fonction de transfert commune exige une calibration et une synchronisation matérielles.

## Vérifier sans matériel

```bash
python3 tests/synthetic_wav.py /tmp/dauphins-test.wav
./build/dauphins-live --analyze /tmp/dauphins-test.wav --out /tmp/dauphins-test
```
