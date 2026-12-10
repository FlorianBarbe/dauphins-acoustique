# Transmission d'une onde du bassin vers l'air

## Utilisation

Le module C++20 réutilise la FFT, la lecture et l'écriture WAV, les spectrogrammes et le détecteur d'impulsions du dépôt. Qt 6 fournit le lecteur JSON et l'affichage. Sous Ubuntu, ajouter `qt6-base-dev` aux dépendances de compilation. Pour compiler uniquement l'acquisition, passer `-DWITH_SIMULATION=OFF`.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/dauphins-simulate --input ~/Downloads/Audio_093625_8MIN.wav --view --start 99
./build/dauphins-simulate --input ~/Downloads/Audio_093625_8MIN.wav --start 99 --duration 1
./build/dauphins-simulate --input datasets/underwater --batch --tank configs/planete_sauvage.json --out captures/simulations
```

L'aperçu interactif recalcule une seconde de signal. Changer le début, le gain, la distance dans l'air, l'épaisseur ou la célérité du film. L'épaisseur totale est conservée en faisant varier proportionnellement les deux épaisseurs de verre. Les réglages de l'aperçu sont temporaires. Pour les reproduire à l'export, éditer une copie du JSON et la passer avec `--tank`. Les options `--gain-db` et `--gap-mm` remplacent les valeurs correspondantes. Sans durée, la conversion va jusqu'à la fin du WAV. Le lot lit les WAV du premier niveau et signale tout fichier en échec.

Chaque sortie datée contient les WAV mono PCM16 `eau.wav` et `air.wav`, leurs analyses dans `eau/` et `air/`, la réponse théorique complexe dans `transfert.csv`, les coefficients du filtre dans `impulsion.csv` et la première seconde illustrée dans `comparaison.png`. Les analyses couvrent tout l'extrait. Le manifeste `parametres.json` est écrit en dernier. Il donne le rapport RMS sur tout l'extrait avant gain et quantification et les saturations détectées. Les WAV ont la même durée et la même fréquence, la fin de la réponse est coupée à la fin de l'extrait. Le détecteur traite le PCM exporté, ses résultats dépendent du gain.

## Hypothèses et calcul

Le WAV immergé représente la pression incidente relative à la face de la vitre. On considère une onde plane longitudinale normale, des interfaces parfaitement liées, des milieux sans pertes et de l'air libre. Les 98 mm et les dimensions approximatives de 2 × 1 m viennent de l'équipe. La plaque du modèle est infinie dans son plan. Le scénario 48/2/48 mm, les masses volumiques, les célérités et l'écart de 2 mm sont des valeurs d'essai à ajuster. Le profil hydromoth représente un point de pression idéal. Le modèle ignore la réponse du boîtier, le bruit ambiant, la flexion, les bords, le champ réverbéré et les réflexions sur la capsule. Le piézo nécessitera une réponse mécanique et électrique distincte.

Avec la convention temporelle exp(iωt), la couche d'épaisseur d et d'impédance Z = ρc a pour phase θ = ωd/c. Sa matrice ramenant pression et vitesse normale de la face aval à la face amont vaut

```math
M=\begin{pmatrix}\cos\theta & iZ\sin\theta \\ i\sin\theta/Z & \cos\theta\end{pmatrix}.
```

On pose la pression de sortie égale à 1 et la vitesse à 1/Z_air. Le produit des trois matrices appliqué à cet état donne (p, v) côté eau. La pression incidente est (p + Z_eau v)/2. Le rapport recherché vaut donc

```math
H(f)=\frac{2\exp(-i\omega g/c_{air})}{p+Z_{eau}v}.
```

Dans cette approximation, l'écart g modifie la phase seule. La courbe donne 20 log10 |H|, un rapport de pression relatif. Un gain numérique de +60 dB est appliqué par défaut au WAV de sortie pour garder de la résolution. Un calcul de niveau acoustique absolu nécessiterait l'étalonnage des deux chaînes.

La réponse est échantillonnée sur 16 384 points. Les derniers 5 % avant Nyquist sont atténués en cosinus pour traiter les retards fractionnaires. La convolution linéaire par blocs de 16 384 points utilise une FFT de 32 768 points et l'addition des recouvrements. Le recentrage numérique est compensé. Une énergie excessive aux bords de la réponse déclenche une erreur. Les tests comparent la solution à l'interface directe, à une couche homogène et à la réponse complexe du filtre à plusieurs fréquences.

## Lecture des quatre publications du projet

- [Scheifele et al., 2012, §3.3](https://doi.org/10.1155/2012/402130) confrontent mesures, éléments finis et ondes planes pour de la musique transmise de l'air vers l'eau via 27 cm d'acrylique. Leur protocole inspire la validation. Leurs coefficients concernent un autre matériau, un autre sens de propagation et une autre bande.
- [Di Nardo et al., 2023](https://doi.org/10.1038/s41597-023-02547-8) proposent des clics, sifflements et sons pulsés à 192 kéch/s. La limite de Nyquist est de 96 kHz. Les interactions avec des chalutiers ne renseignent pas l'intention envers la poignée.
- [La Manna et al., 2022](https://doi.org/10.1038/s41598-022-10920-7) étudient les variations des sifflements signatures entre six unités géographiques de grands dauphins. Pour les futurs tests, séparer les rencontres et les populations entre apprentissage et validation.
- [Redaelli et al., 2026](https://doi.org/10.1038/s41598-026-44853-2) comparent des contours de sifflements répétés chez Steno bredanensis. L'approche sert à comparer la forme des contours avant et après filtrage, avec des étiquettes propres à l'espèce étudiée.

[Méthode des matrices de transfert, Chalmers, chapitre 2](https://publications.lib.chalmers.se/records/fulltext/183451/183451.pdf). Pour la validation physique, mesurer simultanément de part et d'autre du vitrage, avec des signaux synchronisés, et comparer gain, retard et cohérence sur plusieurs positions.

## Essai de référence

Le fichier Audio_093625_8MIN.wav provient de [Chaparro Elias, Rodero, Marco, Giralt, EMBIMOS et Associació Cetàcea, rencontre 006, v3, CC BY 4.0](https://doi.org/10.5281/zenodo.17534727). Extrait de 99 à 100 s à 250 kéch/s, découpé et filtré avec le scénario par défaut. Rapport RMS de −72,315 dB avant gain. Les 104 et 20 impulsions candidates des deux côtés sont des détections indépendantes. Évaluer le rappel demanderait des annotations et un appariement temporel.
