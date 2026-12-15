# CNN expérimental de détection de clics

Depuis la racine du dépôt :

    cmake -S . -B build-cnn
    cmake --build build-cnn --target dauphins-cnn
    python3 tools/etiquettes_demo.py captures/01-12 > /tmp/dauphins-etiquettes.tsv
    ./build-cnn/dauphins-cnn train /tmp/dauphins-etiquettes.tsv /tmp/dauphins-modele.txt

Le manifeste TSV contient une étiquette (clic ou bruit), l’instant central en
secondes et un chemin WAV, séparés par des tabulations. Le générateur de démo
reprend les candidats du train reconnu vers 62,6 s et les impulsions et fenêtres
de fond de la prise témoin. Les étiquettes du train sont initialisées
automatiquement. Elles restent à contrôler et proviennent d'une seule prise.

    ./build-cnn/dauphins-cnn replay /tmp/dauphins-modele.txt fichier.wav 0.95 --temps-reel

Enlever --temps-reel pour traiter à pleine vitesse. Le CSV indique l’instant
depuis le début du fichier, le score non calibré et le type d'événement.
Au moins trois alertes rapprochées constituent un train probable (écart maximum
150 ms et fenêtre de 400 ms). Une période sans alerte est signalée à cadence
d'une seconde en replay temps réel et en direct.

Pour une entrée ALSA exposant vraiment du PCM mono à 384 kHz, remplacer CARTE
et DEV par les identifiants retournés par arecord -l :

    set -o pipefail
    arecord -D hw:CARTE,DEV -f S16_LE -c 1 -r 384000 -t raw |
      tee capture.pcm |
      ./build-cnn/dauphins-cnn replay /tmp/dauphins-modele.txt - 0.95

capture.pcm contient le flux enregistré, convertissable en WAV PCM16 mono avec
un outil audio en spécifiant le débit réel. Cette voie directe a pour entrée un
flux ALSA, distinct de la capture série de la Nano. Les sources audio peuvent
refuser une seconde ouverture du même périphérique.

La V1 utilise un CNN 1D compact, entraîné en C++ par descente de gradient,
avec huit filtres, ReLU, max-pooling global et sortie sigmoïde. Chaque fenêtre
couvre 512 échantillons, avec un saut de 256. Le modèle apprend ses filtres à
partir du manifeste. Les scores sur les prises de démonstration servent à
vérifier le fonctionnement. Pour évaluer la précision, annoter plusieurs
sessions puis réserver des sessions entières au test.
