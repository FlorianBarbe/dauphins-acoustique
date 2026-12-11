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

### Eau et exploitation de la Cité Marine — complément du 11 décembre 2026

- La fiche de Florian décrit une eau douce salée artificiellement. Le parc confirme l’eau salée et l’avis environnemental documente l’apport de NaCl. La concentration d’environ 35 g/L est une hypothèse inspirée de l’eau de mer. Une concentration en g/L et une fraction massique en g/kg (‰) ont des définitions différentes ; conserver l’unité du futur relevé.
- Températures de scénario proposées : hiver 14–16 °C, été 22–25 °C. Demander température et salinité à la date des acquisitions pour estimer la célérité et l’impédance de l’eau. La V1 utilise les constantes du JSON (1 000 kg/m³ et 1 500 m/s).
- Pour l’ensemble de la Cité Marine, le parc donne 8,5 millions de litres sur sa page technique et 8 millions sur sa présentation. La fiche de Florian indique quatre bassins. Le cylindre du scénario représente un seul bassin, environ 1 571 m³ par calcul géométrique.
- Le parc décrit des pompes en fonctionnement permanent, le traitement du volume total en 4 h, une préfiltration et 19 filtres à sable. Il signale une injection de Javel au goutte-à-goutte, avec une quantité comparée à celle de l’eau potable, sans dosage chiffré. L’avis environnemental décrit aussi l’ozonation et l’ajout au besoin d’hypochlorite. Le cycle hydraulique de 4 h ne donne pas les fréquences du bruit de pompe : utiliser les prises de son côté galerie pour les caractériser.
- Sources : [exploitant, traitement de l’eau, rubrique 13](https://www.planetesauvage.com/en/protection-de-la-biodiversite/les-missions-du-parc/idees-recues), [présentation du parc](https://www.planetesauvage.com/le-parc/les-univers/la-cite-marine), [avis environnemental, p. 4](https://www.pays-de-la-loire.developpement-durable.gouv.fr/IMG/pdf/Avis_AE_signe-26.pdf), [profondeur de la galerie](https://www.achards-tourisme.com/loisirs-et-activites/planete-sauvage/). La référence générale sur l’eau de mer apporte un ordre de grandeur. L’effectif animal cité dans la fiche (11 en 2026, à vérifier si utile) est un élément de contexte ; le nombre de sources par scène dépend des observations du bassin étudié.
- Note matériaux jointe par Florian le 11 décembre (« Note de veille — Verres et intercalaires pour applications sous pression », datée du 10 décembre). Elle présente 48/2/48 mm comme la composition la plus probable et compare notamment PVB, EVA et ionomère. Pour le sodocalcique, elle rapporte ρ ≈ 2 483–2 500 kg/m³, E ≈ 70–72 GPa, ν ≈ 0,22 et cL ≈ 5 640 m/s. Ce sont des valeurs bibliographiques. Pour le PVB, la valeur effective de 306 m/s citée en modélisation structurelle et la valeur longitudinale haute fréquence évoquée (~2 350 m/s) correspondent à des interprétations distinctes à vérifier dans les sources primaires avant toute utilisation. Le matériau installé, ses pertes et leurs dépendances en fréquence et en température restent à identifier. Les comparaisons d’ouvrages et calculs de résistance de la note constituent un contexte documentaire.
