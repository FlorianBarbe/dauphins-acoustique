# Consignes du projet dauphins-acoustique

## Simulation de propagation — en pause depuis le 11 décembre 2026

Attendre une demande explicite de reprise avant de développer le modèle, de lancer des précalculs ou de générer un corpus. Cette pause concerne la simulation. Les travaux d’acquisition et d’analyse restent indépendants.

### Objectif à la reprise

Développer dans ce dépôt un générateur scientifique en C++ de grandes bases de clics et de trains de clics tels qu’ils seraient reçus derrière la vitre de Planète Sauvage. La priorité est le signal et ses annotations. Une interface 3D est secondaire. Pour chaque exemple, envisager de tracer le WAV source, les paramètres physiques, la position et l’orientation du dauphin, la position du capteur, le bruit ajouté, le gain et la graine aléatoire. Une orientation vers le dispositif est une étiquette géométrique. L’intention d’interagir demanderait des observations comportementales synchronisées.

### Géométrie et montage communiqués par Florian

- Bassin modélisé comme un cylindre circulaire de diamètre approximatif 20 m et de profondeur 5 m, à fond plat, avec des parois en béton. Deux passages vers d’autres bassins existent et sont négligés dans le scénario retenu.
- Une seule vitre plane d’environ 2 m de large sur 1 m de haut, affleurante à la paroi côté eau, sans renfoncement. Son bas se trouve à 5 m sous la surface, son centre vers 4,5 m et son haut vers 4 m.
- Épaisseur totale annoncée de 98 mm. Composition de travail : deux feuilles d’environ 48 mm de verre sodocalcique coulé, à faible teneur en fer et recuit, et environ 2 mm d’intercalaire. EVA et PVB restent deux hypothèses distinctes. Les propriétés mécaniques et les pertes restent à documenter.
- Vitre collée au béton avec de gros joints périphériques noirs. Les photos de la jonction et du fond montrent le joint et un sol couvert d’une grille. Matériau, maille, épaisseur de la grille, milieu sous la grille, géométrie interne et raideur des joints restent inconnus.
- Première réception avec un HydroMoth 1.0.1 côté galerie, membrane dans l’air à environ 10 mm du verre. Comparer centre, bords et coins. Le centre est un point de départ. La meilleure position reste à établir.
- À terme, capteur piézoélectrique couplé mécaniquement à la vitre, avec préamplification et conversion numérique. Prévoir une réponse de réception spécifique pour cette chaîne.
- Galerie prévue fermée et sans public durant l’utilisation. Des enregistrements de bruit ambiant sur place existent, dont une pompe enregistrée côté air. Identifier les fichiers, capteurs, gains et segments avant utilisation. Les essais réalisés en classe sont des témoins techniques. La date d’une session seule ne suffit pas à lui attribuer un lieu ou une source.
- Position du dauphin fixe pendant chaque simulation. Faire varier sa position et l’orientation de son faisceau entre scénarios.

### Point de départ logiciel

La V1 C++ existe sur la branche feature/simulation-vitre (commit eda8f07). Elle calcule par matrices de transfert la propagation longitudinale à incidence normale eau → verre → polymère → verre → air. Elle prend un WAV mono PCM16 comme pression incidente relative, exporte le WAV filtré et ses analyses et offre une comparaison interactive. Voir docs/simulation-vitre.md et configs/planete_sauvage.json. Les quatre publications du projet sont dans ../publications/.

La V1 représente une paroi plane infinie et un micro aérien idéal. Le bassin 3D, la grille, les vibrations de la vitre finie sur ses joints et la réponse réelle des capteurs restent à modéliser. Le scénario historique utilise 2 mm d’air ; la géométrie terrain à retenir est 10 mm. Pour reproduire cette distance en V1, utiliser --gap-mm 10. Les anciens résultats, dont −72,3 dB RMS sur l’extrait public de 99 à 100 s, décrivent leur scénario numérique et ne constituent pas une mesure au bassin.

### Questions et validation à la reprise

Préciser température et salinité de l’eau, structure sous la grille, dimensions des mailles, nature de l’intercalaire, propriétés des joints et du futur montage piézo. Identifier les mesures disponibles, en particulier d’éventuelles voies synchronisées eau/galerie et les conditions du bruit de pompe.

Évaluer la propagation dans le bassin, le champ incident sur la vitre finie, sa réponse vibratoire, puis le rayonnement vers le micro ou la transmission au piézo. Le précalcul de réponses impulsionnelles réutilisables par convolution est une piste. La méthode numérique, le budget GPU et les plages d’incertitude restent à choisir. Comparer aux mesures avant d’attribuer une précision physique au corpus. Distinguer clics synthétiques, enregistrements publics déjà affectés par leur milieu, bruit réel et acquisitions de validation.
