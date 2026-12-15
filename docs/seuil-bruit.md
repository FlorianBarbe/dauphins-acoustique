# Déclencheur spectral avant le CNN

L'option `--seuil-bruit reference.wav marge_db` fonctionne en replay WAV ou
sur flux PCM mono 16 bits à 384 kHz. Elle mesure le 99e percentile du témoin
dans quatre bandes (25–50, 50–80, 80–120, 120–160 kHz) sur des fenêtres
de 512 échantillons, en excluant les fenêtres saturées du témoin.

Le CNN est appelé si deux bandes franchissent leur seuil et si l'une se trouve
entre 80 et 160 kHz. Il reçoit la fenêtre audio originale. Employer un témoin
pris avec le même capteur, au même gain et à la même position. Ce déclencheur
peut manquer des clics dont la partie ultrasonore haute est faible.

Exemple depuis la racine du dépôt, après avoir recompilé dauphins-cnn :

    DATA=captures/01-12/jeu-cnn
    WAV=captures/01-12/2026-12-01_11h38m46s_595+0100/hydromoth/hydromoth_2026-12-01_11h38m46s_595+0100.wav
    REF="/home/florian/Documents/ChatGPT/Projet dauphins/output/01/12/reference-bruit-centre/hydromoth_bruit_centre.wav"
    ./build/cnn-cuda/dauphins-cnn replay "$DATA/entrainement-cuda-01/modele-cuda.txt" "$WAV" 0.95 --seuil-bruit "$REF" 12

Test de validation sur deux prises, seuil CNN 0,95 : 27 304 alertes sans
déclencheur, 628 à +3 dB, 249 à +6 dB, 125 à +9 dB et 79 à +12 dB.
Les quatre passages clic et les deux passages bruit annotés déclenchent
au moins une fois dans chaque réglage. Les 79 alertes ne sont donc pas
79 clics confirmés. Le test réservé n'a pas été utilisé.
