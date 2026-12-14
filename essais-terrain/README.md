# Essais à Planète Sauvage

Depuis le dépôt C++ (avec son environnement `.venv-fft` et le binaire `build/dauphins-live`) :

    ./build/dauphins-live --list
    .venv-fft/bin/python essais-terrain/terrain.py --position centre --hydromoth-autonome

En USB audio, remplacer `--hydromoth-autonome` par `--hydromoth 'hw:CARTE,0@384000'` avec le périphérique et le taux constatés. `--micro` permet de corriger le périphérique du PC et `--port /dev/ttyACM0` de choisir la Nano. En mode autonome, démarrer l’HydroMoth avant l’essai et déposer le WAV de la prise dans le dossier affiché après récupération. Refaire la même commande en changeant `--position` à chaque déplacement. Les dossiers horodatés contiennent le WAV piézo, le journal DMA, les WAV/analyses ALSA et le manifeste.

Le sketch **TestDeuxPiezosV3** doit être chargé sur la Nano avec le montage deux piézos. La commande G lance le flux et déclenche les salves à 6,5 et 40 kHz dans ce sketch. Les voies sont capturées en parallèle, avec l’audio ALSA démarré avant G. Elles n’ont pas d’horloge commune. Utiliser un événement repérable dans les voies pour recaler les fichiers et vérifier le décalage sur plusieurs salves. Consulter blocs.csv pour les pertes et les zéros de remplissage avant l’analyse.

## Épaisseur expérimentale par impulsion-écho

    .venv-fft/bin/python essais-terrain/epaisseur.py mesure.wav --t0-us 1000 --motif-us 12 --min-us 20 --max-us 55 --c 5600

Temps en microsecondes. Choisir dans une même trace un court motif de référence puis une fenêtre de recherche contenant l’écho de fond attendu. Utiliser une acquisition PCM16 mono avec une impulsion courte, une référence temporelle calibrée et aucune lacune DMA dans les fenêtres. La corrélation normalisée refuse un maximum en bord de fenêtre, faible ou ambigu. Le résultat applique e = cΔt/2 en incidence normale, après correction instrumentale via une référence appropriée ou entre deux échos successifs. Les valeurs de la commande sont un exemple d’appel.

À 500 kéch/s, un pas brut de 2 µs représente 5,6 mm à 5600 m/s. Un aller-retour longitudinal de 98 mm en verre homogène prend 35 µs. Les salves de 500 ms du test de couplage et la sonnerie des piézos ne permettent pas de conclure à une mesure d’épaisseur. Il faut d'abord valider une excitation brève et une réception protégée (deux capteurs rapprochés avec étalonnage géométrique ou commutation émission/réception avec protection du CAN), sur une plaque d’épaisseur connue. Pour un vitrage feuilleté, le temps total dépend des célérités des différentes couches, et les interfaces intermédiaires peuvent produire leurs propres échos.
