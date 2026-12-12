# Lire le code de MevSuite

Pour commencer, ouvrez le logiciel que vous connaissez le mieux. Choisissez un geste que
vous savez reproduire, puis cherchez son nom dans les fichiers ci-dessous. Le premier
exemple suit un raccourci clavier. Le second permet de refaire le calcul sur papier.

| Je veux comprendre… | Premier fichier à ouvrir | Suite de la visite |
| --- | --- | --- |
| Comment MeVPix extrait une ligne de pixels | [profile.cpp](mevpix/src/profile.cpp), fonction `echantillonne_profil` | [Du geste sur la photo à la mesure](mevpix/MAINTENANCE.md) |
| Comment MeVCine exporte une trajectoire | [export.cpp](mevcine/src/export.cpp), fonction `texte_csv` | [Du clic sur la bille aux coordonnées](mevcine/MAINTENANCE.md) |
| Comment MeVReg calcule une moyenne | [stats.cpp](mevreg/src/core/stats.cpp), fonction `moyenne_glissante` | [Vérifier la loi d’Ohm](mevreg/MAINTENANCE.md) |
| Comment MeVSono écrit le temps et l’amplitude | [session.cpp](mevsono/src/session.cpp), fonction `csv_extrait` | [Suivre le traitement d’un son](mevsono/MAINTENANCE.md) |

Un fichier **`.h`** donne généralement le nom des fonctions, les données qu’elles reçoivent
et ce qu’elles renvoient. Le fichier **`.cpp`** contient les étapes du travail. Le dossier
**`tests/`** donne des exemples avec le résultat attendu. Le dossier **`commun/`** contient
du code que plusieurs logiciels utilisent.

## Suivre Ctrl+F11 jusqu’à la taille des lettres

1. Dans [mode_presentation.cpp](commun/mode_presentation.cpp), cherchez `setShortcut`.
   Qt, la bibliothèque qui dessine les fenêtres, associe **Ctrl+F11** à la commande du
   menu **Fichier**. Une commande de ce type s’appelle une `QAction`.
2. Juste en dessous, lisez la ligne `connect` de gauche à droite. Quand la coche change
   (`toggled`), Qt appelle la fonction `bascule`. Si la coche apparaît, la fonction
   mémorise l’état de la fenêtre et demande le plein écran.
3. Dans [la fenêtre de MeVPix](mevpix/src/app.cpp), cherchez `addAction(&m_presentation)`.
   La ligne suivante relie la même coche à `applique_agrandissement`. Cette fonction
   règle la police, les boutons et les repères de l’image.
4. Retournez dans [mode_presentation.cpp](commun/mode_presentation.cpp) et cherchez
   `zoom_voulu`. Avec un zoom habituel de 100 %, le facteur `1.20` donne 120 %.
   Avec 90 %, il donne 108 %. La fonction `zoom_affiche` vérifie la place disponible.
   Si vous ajustez la taille pendant la projection, seul `m_zoomTemporaire` change.

**Premier essai.** Sur un écran assez large, remplacez `1.20` par `1.15` dans
`facteurProjection`. Recompilez un logiciel et comparez la taille des lettres.
Quittez la présentation, puis rouvrez-la. Le zoom du bureau doit rester le même.
Rétablissez `1.20` pour retrouver le réglage de la suite.

Le [test commun](commun/tests/verifie_presentation.h) rejoue ces gestes avec une séance
ouverte. `QVERIFY` vérifie qu’une affirmation est vraie. `QCOMPARE` compare le résultat
obtenu à celui attendu. `QTRY_VERIFY` laisse à Qt le temps de terminer une opération,
comme un changement de fenêtre.

## Suivre une mesure dans MeVReg

Prenons trois mesures de tension et une moyenne sur trois points. Sur la première ligne,
on dispose seulement de la mesure et de sa voisine de droite.

| Ligne | Tension U | Calcul de M = lissage(U, 3) | D = 2 × M |
| --- | ---: | --- | ---: |
| 1 | 1 | (1 + 3) / 2 = 2 | 4 |
| 2 | 3 | (1 + 3 + 5) / 3 = 3 | 6 |
| 3 | 5 | (3 + 5) / 2 = 4 | 8 |

Corrigez la deuxième mesure en remplaçant **3 par 9**. La colonne M contient maintenant
**5, 5, 7**, et D contient **10, 10, 14**. C’est le cas vérifié par `recalcul_apres_saisie`
dans [test_core.cpp](mevreg/tests/test_core.cpp). La deuxième mesure porte l’indice 1
dans le code, car les indices commencent à 0.

- [dialogs.cpp](mevreg/src/app/dialogs.cpp) construit le formulaire **Moyenne glissante**.
  Il enregistre la formule `lissage(U, 3)` pour permettre de refaire le calcul.
- [document.cpp](mevreg/src/core/document.cpp) reçoit la correction dans `definit_valeur`.
  La fonction `recalcule_apres_saisie` suit les dépendances de U vers M, puis de M vers D.
  Une formule portant uniquement sur la température garde son résultat. Quand une
  incertitude dépend de la longueur d’une série, le document reprend le calcul complet.
- [expr.cpp](mevreg/src/core/expr.cpp) reconnaît `lissage` et déduit le rayon de la
  fenêtre. Pour trois points, il vaut 1. [stats.cpp](mevreg/src/core/stats.cpp) retire
  de la somme la mesure qui sort et ajoute celle qui entre. Une case vide reste vide.
- [store.cpp](mevreg/src/app/store.cpp) prépare **Annuler**. Pour quelques corrections,
  il garde les anciennes valeurs des cases modifiées. Quand une formule change une grande
  partie de la colonne, il peut refaire le calcul en repartant des mesures conservées.

## Vérifier sa modification

Installez les [outils de compilation](README.md#compiler). Ouvrez un terminal à la racine
de MevSuite. Sous Windows, utilisez le terminal UCRT64 de MSYS2. Ces commandes préparent
le dossier de travail, compilent MeVReg puis lancent ses tests.

```sh
cmake -S mevreg -B mevreg/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build mevreg/build --parallel 4
ctest --test-dir mevreg/build --output-on-failure
```

Pour rejouer uniquement les deux exemples après compilation, utilisez les commandes suivantes.

```sh
./mevreg/build/test_core recalcul_apres_saisie
QT_QPA_PLATFORM=offscreen ./mevreg/build/test_app mode_presentation
```

Le réglage `offscreen` permet au test de manipuler une fenêtre sans la faire apparaître sur
votre bureau. Pour examiner le résultat vous-même, lancez `./mevreg/build/mevreg` et ouvrez
le [fichier de mesures de la loi d’Ohm](mevreg/assets/help/resistance.csv).

Après une modification dans `commun/`, recompilez et testez chaque logiciel qui utilise
le fichier. Les quatre guides en haut de cette page donnent les commandes correspondantes.
