# Jeu de données du CNN — sortie du 1er décembre

Les passages du premier tri, de nouveaux-trains et du balayage intégral
sont réunis dans captures/01-12/jeu-cnn/passages.csv. La colonne lot fixe la
répartition par prise. Aucun WAV source ne figure dans deux lots.

- Validation : prises de 11 h 23 min 43 s et 11 h 38 min 46 s.
- Test : prises de 10 h 07 min 30 s et 11 h 49 min 26 s.
- Entraînement : autres prises annotées et partie centrale du témoin de 11 h 57.
- Hors modèle : deux passages incertains et un exclu.

Les TSV référencent le WAV original à 384 kHz et un centre pour une fenêtre
de 512 échantillons. Les étiquettes sont validées au niveau du passage.
Les centres sont proposés automatiquement sur des maxima de pente.
Les fenêtres saturées sont écartées. Un passage avec zéro centre reste dans
l'inventaire. Les fenêtres du témoin proviennent uniquement des secondes
15 à fin moins 15 et sont ajoutées au train.

Régénérer à partir de la racine du dépôt :

    .venv-fft/bin/python tools/preparer_donnees_cnn.py captures/01-12 captures/01-12/jeu-cnn

Entraîner en utilisant uniquement le train :

    ./build-cnn/dauphins-cnn train captures/01-12/jeu-cnn/train.tsv /tmp/dauphins-modele.txt

Choisir le seuil sur la validation. Le test doit rester fermé pendant le
réglage. Mesurer par passage et par minute sur des prises entières : les
fenêtres d'un train sont corrélées et une prise très dense domine les scores
par fenêtre. Ce test interne ne mesure pas la généralisation à une nouvelle sortie.

## Acquérir plus de données

1. Enregistrer plusieurs prises courtes de fond seul au début et à la fin
   de chaque série. Consigner le capteur, la position, le gain et les conditions.
2. Capturer des séquences différentes avec l'HydroMoth et le piézo, en commençant
   par la position déjà documentée. Annoter la parole et les bruits de bouche
   séparément et noter les périodes où des clics sont clairement reconnaissables.
3. Garder une sortie entière en test externe. Dans les autres sessions, choisir
   en priorité les faux positifs du détecteur et des trains courts ou faibles.
4. Si nécessaire, mélanger des clics d'entraînement et des fonds d'entraînement
   à plusieurs rapports signal/bruit. Ces mélanges héritent du lot de leurs sources.
