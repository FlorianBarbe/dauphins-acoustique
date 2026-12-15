# Compiler et entraîner le CNN avec CUDA

Depuis le dépôt :

```bash
cd ~/Desktop/DAUPHINS/dauphins-acoustique
nvidia-smi
nvcc --version
cmake -S . -B build/cnn-cuda -DCMAKE_BUILD_TYPE=Release \
  -DDAUPHINS_WITH_CUDA=ON -DCMAKE_CUDA_ARCHITECTURES=89
cmake --build build/cnn-cuda --target dauphins-cnn -j
```

L'architecture 89 correspond aux RTX 40 de ce portable. Si cmake ne trouve
pas nvcc, ajouter `-DCMAKE_CUDA_COMPILER=/usr/local/cuda/bin/nvcc`.
Si `nvidia-smi` échoue, l'entraînement CUDA nécessite d'abord une session
dans laquelle le pilote NVIDIA est accessible.

```bash
DATA=captures/01-12/jeu-cnn
BIN=./build/cnn-cuda/dauphins-cnn

# Régénérer les lots après de nouvelles annotations, si nécessaire.
.venv-fft/bin/python tools/preparer_donnees_cnn.py captures/01-12 "$DATA"

# Entraîner sur le train seulement.
"$BIN" train "$DATA/train.tsv" "$DATA/modele-cuda.txt" --cuda

# Rejouer une prise de validation et exporter les alertes.
VALIDATION="$DATA/../2026-12-01_11h38m46s_595+0100/hydromoth/hydromoth_2026-12-01_11h38m46s_595+0100.wav"
"$BIN" replay "$DATA/modele-cuda.txt" "$VALIDATION" 0.95 > "$DATA/validation-cuda.csv"

# Rejouer la même prise en temps réel.
"$BIN" replay "$DATA/modele-cuda.txt" "$VALIDATION" 0.95 --temps-reel
```

Garder le TSV de test à part jusqu'au choix du modèle et du seuil.
Le nouvel entraînement CUDA utilise des mini-lots de 32, donc il ne donne pas
les mêmes poids que le SGD CPU exemple par exemple. Il produit le même format
de fichier, relisible par les binaires CPU et CUDA. Le replay et la détection
sur flux tournent sur le CPU. Avec le petit lot actuel, le démarrage du GPU
peut coûter plus cher que la totalité de l'entraînement CPU.

## CPU si le pilote n'est pas accessible

```bash
cmake -S . -B build/cnn-cpu -DCMAKE_BUILD_TYPE=Release
cmake --build build/cnn-cpu --target dauphins-cnn -j
./build/cnn-cpu/dauphins-cnn train captures/01-12/jeu-cnn/train.tsv captures/01-12/jeu-cnn/modele-cpu.txt
```

## Direct avec l'HydroMoth

Identifier la carte avec `arecord -l`. Avec une entrée ALSA mono compatible
384 kHz, substituer son identifiant à CARTE,DEV :

```bash
set -o pipefail
arecord -D hw:CARTE,DEV -f S16_LE -c 1 -r 384000 -t raw |
  ./build/cnn-cuda/dauphins-cnn replay captures/01-12/jeu-cnn/modele-cuda.txt - 0.95
```
