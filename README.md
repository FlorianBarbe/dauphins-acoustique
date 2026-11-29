# Dauphins acoustique

Acquisition et traitement en temps réel pour le projet PEPS Dauphins.

## État actuel
- Capture AudioMoth USB à 384 kHz sous Linux avec ALSA.
- Affichage du niveau RMS dans le terminal.

## À développer
- Spectrogramme et détection de clics/sifflements.
- Seconde entrée pour le capteur piézo et son CAN.
- Synchronisation et calibration distincte des deux voies.

## Compilation
cmake -S . -B build
cmake --build build
./build/dauphins-live
