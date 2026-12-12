# Démineur

Jeu du Démineur complet en **C11** avec **SDL3** : interface moderne à base d'images (tuiles en verre, icônes, visages, fond, police avec accents), quatre niveaux dont un niveau « Petit » avec de grandes cases, système d'**indice** pour les enfants, effets **sonores** synthétisés, animations, meilleurs temps sauvegardés, et une logique de jeu testée indépendamment de l'affichage.

## Règles et commandes

Découvrez toutes les cases sans mine. Un chiffre indique le nombre de mines dans les 8 cases voisines.

| Commande | Effet |
|---|---|
| Clic gauche sur une case | La découvre (la première case ne contient jamais de mine) |
| Clic droit, ou `F` sous le curseur | Pose / retire un drapeau |
| Clic gauche (ou milieu) sur un chiffre | « Chord » : si le nombre de drapeaux voisins est exact, découvre toutes les autres voisines |
| Bouton **Indice** ou touche `H` | Fait briller une case sûre (ou une mine à drapeauter) pendant quelques secondes |
| Clic sur le visage, `R` ou `Espace` | Nouvelle partie |
| Boutons du bas, ou touches `1` `2` `3` `4` | Petit (7×7, 5 mines), Facile (9×9, 10), Moyen (16×16, 40), Géant (30×16, 99) |
| `Échap` | Quitter |

Le niveau « Petit » et le niveau « Facile » utilisent de **grandes cases** (44 px au lieu de 32), plus lisibles pour les petits doigts. Le meilleur temps de chaque niveau est enregistré dans `demineur_scores.dat`.


## Présentation

Une diapositive de présentation du projet de bout en bout est fournie dans [docs/presentation.html](docs/presentation.html) : ouvrez-la dans un navigateur et naviguez avec les flèches du clavier.

## Compilation (Windows, PowerShell)

Seul SDL3 est nécessaire (3.4 ou plus récent : le chargement PNG est intégré, aucune autre bibliothèque).

```powershell
cd C:\dev\Demineur
cmake -B build -DSDL3_DIR=C:/dev/SDL3-3.4.22/cmake
cmake --build build --config Release
.\build\Release\Demineur.exe
```

`SDL3.dll` et le dossier `assets` (les images) sont copiés automatiquement à côté de l'exécutable. Si le jeu ne trouve pas les images, indiquez-les avec `--assets DOSSIER`.

Tests : `ctest --test-dir build -C Release --output-on-failure`.
Sous Linux ou macOS : `cmake -B build -DDEMINEUR_SANITIZE=ON` compile avec AddressSanitizer et UBSan.

Options : `Demineur [--level 1|2|3|4] [--seed N] [--scores FICHIER] [--assets DOSSIER] [--play "r4:4 f0:0"]`.
`--play` rejoue des coups (`r` révéler, `f` drapeau, `c` chord, au format `x:y`). Avec `--frames N --shot FICHIER.bmp`, le programme fait N images puis enregistre une capture : c'est ainsi que le rendu est vérifié sans écran.

## Interface

- **Images** : toutes les images sont dans `assets/` et générées par `tools/make_assets.py` (dessin 4× puis réduction pour des bords nets, sprites en 2× pour les écrans haute densité). Pour changer le look, modifiez les couleurs du script et relancez-le :
  ```
  pip install pillow font-roboto font-fredoka-one
  python tools/make_assets.py
  ```
  Le script réécrit aussi `src/atlas.h`, qui donne au programme C la position de chaque sprite.
- **Texte** : polices bitmap (Roboto Bold et Fredoka One) en Latin-1 complet, donc avec les accents français. Le texte est blanc dans l'image et coloré à l'affichage. Chaque police est accompagnée d'une table `.tbl` (taille de case, ligne de base, largeur de chaque glyphe) ; elle peut être régénérée depuis le PNG avec `python3 tools/make_font_tables.py`.
- **Animations** : apparition des cases découvertes, drapeau qui se plante, secousse de la grille à la défaite, confettis à la victoire.
- **Sons** : générés par le programme lui-même (aucun fichier son, aucune bibliothèque de plus) : « pop » à la découverte, notes joyeuses à la victoire, note descendante à la défaite. Si l'audio est indisponible, le jeu fonctionne pareil sans son.
- **Indice** : la logique (`board_hint`) cherche d'abord une case prouvée sûre, puis une mine certaine à drapeauter, et sinon propose une case sans mine près des zones ouvertes. Vérifiée par simulation : 300 parties aléatoires, plus de 13 000 indices suivis, aucune erreur.
- **Fenêtre** : redimensionnable (l'image garde ses proportions) et nette sur les écrans haute densité.

## Architecture

```
src/board.*      logique du jeu : aucune dépendance graphique, indices inclus
src/scores.*     meilleurs temps (fichier binaire)
src/font.*       police bitmap : chargement, mesure, dessin
src/audio.*      effets sonores synthétisés (aucun fichier son)
src/render.*     dessin : lit le Board, ne contient aucune règle de jeu
src/main.c       boucle principale, souris, clavier, chronomètre
src/atlas.h      positions des sprites (généré)
assets/          images et tables de polices (générées)
tools/           générateur d'images
tests/           tests de la logique
```

## Notions de C illustrées

| Notion | Où |
|---|---|
| Allocation dynamique (`malloc`, `calloc`, `free`), gestion d'échec | `board_create`, `renderer_create` |
| Structures, énumérations, tableau 1D indexé en 2D | `Cell`, `Board`, `at()` |
| Récursivité | `flood()` : propagation des cases vides |
| Pointeurs et `const` | `const Cell *board_cell(const Board *, ...)` |
| Fichiers binaires et texte, validation | `scores_load`, `font_load` |
| Générateur pseudo-aléatoire maison, reproductible | `rng_next` (xorshift32) |
| Décodage UTF-8 | `next_codepoint` dans `font.c` |
| Audio : flux SDL, synthèse d'ondes | `audio.c` : sinus, attaques et releases |
| Séparation logique / affichage, tests unitaires | `board.c` n'inclut pas SDL |

## Choix de conception

- **Premier clic sans risque** : les mines sont placées après le premier clic, en évitant la case et ses voisines.
- **Récursion bornée** : grille limitée à 40×30, soit environ 1200 appels imbriqués au maximum.
- **Graine** : `--seed` rend une partie reproductible (tests, débogage).
- **Découpage en 9 morceaux** : panneaux et boutons s'étirent sans déformer leurs coins ; les tailles sont arrondies à l'entier pour éviter les coutures.

## Licences des polices

Roboto : Apache 2.0. Fredoka One : SIL Open Font License. Les images sont créées par le script du projet.

## Limites

- L'indice « case sûre » se base sur les drapeaux posés par le joueur : un drapeau mal placé peut induire l'indice en erreur (comme le « chord » classique).
- Seuls les caractères Latin-1 sont affichés (pas d'emoji ni d'autres alphabets).
