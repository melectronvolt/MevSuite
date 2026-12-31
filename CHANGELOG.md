# Journal des modifications

Les changements visibles des logiciels de MevSuite, du plus récent au plus ancien.

## [0.6.6] — 2026-12-31

### MeVCine

- Ouvrir une autre vidéo après avoir commencé un pointage, puis choisir « Continuer sans enregistrer »,
  ne fait plus planter le logiciel.
- Le nombre d’images par seconde s’affiche avec deux décimales au plus (59,94 au lieu de 59,9401). Quand il
  diffère un peu de celui choisi sur le téléphone, l’infobulle du champ l’explique.
- Après le choix du début et de la fin de la vidéo, le pointage commence sur la première image choisie, et
  non plus sur la dernière.
- On peut passer les images inexploitables pendant le pointage : allez à une autre image (Page ↓, glissière ou
  numéro d’image) et cliquez. Les dates restent justes. Avec plusieurs objets, on peut quitter une image où
  l’un d’eux est caché.

### MeVReg

- Lancée depuis un partage réseau, la version portable (`.zip`) garde les réglages et les séances à
  récupérer dans le profil Windows de chaque élève. Si le dossier du partage était modifiable, tous les
  postes utilisaient les mêmes.

## [0.6.5] — 2026-12-22

### Toute la suite

- Le journal des erreurs garde les erreurs successives, avec leur date. MeVPix, MeVReg et MeVSono ne
  gardaient que la dernière.

### MeVPix

- On peut recadrer la photo avant de mesurer : le nouvel outil « Recadrer » garde à l’écran la seule
  zone utile, agrandie. Tracez un cadre, ajustez ses bords ou ses coins, puis validez. L’étalonnage, les
  mesures et le profil ne changent pas, et « Revenir à toute l’image » rétablit la photo entière.
- La séance garde le cadre et la photo complète. L’image annotée ne montre que la zone recadrée.
- Après une panne, MeVPix propose de reprendre la séance qui n’était pas enregistrée. On la retrouve
  aussi dans « Fichier › Récupérer une séance non enregistrée… ».

### MeVCine

- La lecture est fluide avec les vidéos de téléphone en 4K, en HDR ou filmées en hauteur, même sur un
  ordinateur modeste : l’image suivante se prépare pendant que la fenêtre affiche la précédente.
- Le suivi automatique prépare lui aussi l’image suivante à l’avance.
- Changer le découpage après avoir pointé ne bloque plus le pointage. Si des points se trouvent sur des
  images retirées, MeVCine propose de les effacer ou de garder le découpage précédent.
- Un clic refusé parce que l’image est trop loin de la précédente l’explique dans la barre d’état.

### MeVReg

- Un script Python qui affiche un caractère impossible à écrire garde le reste de son texte, et le
  script suivant s’exécute normalement.
- Un script qui remplace une fonction de base de Python (`len`, `print`…) ne gêne plus le suivant.

### MeVSono

- La période d’un son grave un peu bruité est de nouveau mesurée. Le bruit du microphone pouvait la
  faire disparaître alors que la fondamentale était trouvée.
- Après une panne, MeVSono propose de reprendre une prise de son qui n’était pas sauvegardée. On la
  retrouve aussi dans « Fichier › Récupérer une prise non enregistrée… ».

### Installation

- Le ffmpeg joint à MeVCine et MeVSono est une version figée, vérifiée par son empreinte.

## [0.6.4] — 2026-12-20

### MeVCine

- Un bouton de lecture sous l’image lit la vidéo, à la vitesse normale ou au ralenti (× ½, × ¼).
  Espace lance ou arrête la lecture après un clic sur l’image.
- On peut découper la vidéo : garder le début et la fin du mouvement (« Début ici », « Fin ici ») et
  tracer un cadre autour de la zone utile de l’image. La lecture tourne alors en boucle sur les images
  choisies, pour vérifier que le mobile ne sort jamais du cadre.
- Ensuite, seule la zone choisie s’affiche, agrandie, et la glissière, le pointage et le suivi
  automatique se limitent aux images choisies. Les coordonnées et les dates ne changent pas, et le
  projet garde le découpage.
- Le mode simplifié commence par une nouvelle étape facultative, « 1. Vidéo », pour regarder et
  découper la vidéo. Il compte maintenant six étapes. En mode expert, le bouton « Découper la vidéo »
  se trouve dans la partie Vidéo, à gauche.
- Le pointage assisté remplace la visée assistée et fonctionne aussi en mode expert (case
  « Pointage assisté »). Après le premier clic, une cible propose la position du mobile sur chaque
  image : Espace ou Entrée la valide et passe à l’image suivante, les flèches la déplacent d’un pixel
  (cinq avec Maj), et Page ↑ et Page ↓ changent d’image. Un clic dans la loupe ou sur l’image place
  toujours le point ailleurs.
- La cible suit aussi une balle floue ou sans détail net : MeVCine cherche ce qui bouge avec la
  couleur du mobile, près de la position que prévoit son mouvement. La cible est bleue quand le mobile
  est reconnu, orange quand elle prolonge seulement son mouvement et doit être vérifiée.
- Le clic droit sur l’image ne bascule plus entre la vue découpée et l’image entière, et le petit
  bouton correspondant a disparu. Pour changer le cadre, on revient au découpage.
- Une vidéo de téléphone annoncée à 30 images par seconde affiche 30, et non plus 30,0134. La
  cadence annoncée par le fichier est gardée quand la cadence mesurée en diffère de moins de 0,5 %.

## [0.6.3] — 2026-12-14

### MeVCine

- Dans le tableau de pointage, cliquez sur le numéro, la date ou une coordonnée pour afficher
  l’image correspondante. Elle reste affichée quand la souris quitte le tableau.
- Un double-clic dans ce tableau fait la même chose que le bouton Rec. Il permet de refaire toute
  la ligne. Après la correction ou l’annulation par Échap, la vidéo revient à l’image de départ.
- Dans l’onglet Coordonnées, un double-clic sur x ou y permet toujours de corriger un seul objet.

## [0.6.2] — 2026-12-14

### MeVCine

- Double-cliquez sur une coordonnée x ou y pour retrouver l’image et corriger la position du mobile.
  La position précédente est entourée en orange. Cliquez sur la nouvelle position pour revenir au tableau.
  Les autres objets gardent leurs mesures, même après l’arrêt du pointage.
- Dans le petit tableau du mode expert, un double-clic sur le numéro d’image permet de refaire toute la ligne.
- Échap abandonne la correction. Ctrl+Z restaure la mesure précédente et sa provenance.
  La confirmation d’absence reste réservée aux positions en suspens ou perdues.

## [0.6.1] — 2026-12-14

### MeVCine

- Cette mise à jour de la suite intègre le lecteur vidéo de MeVCine 0.6.0. Il décode les images à la
  demande avec les bibliothèques FFmpeg et tient compte des dates des vidéos à cadence variable.
- « Tout recommencer » conserve par défaut l’étalon, sa longueur, son unité, l’origine et le sens des axes.
  Décochez « Conserver l’étalon et le repère » pour les redéfinir.
- Le suivi automatique contrôle les déplacements en tenant compte des dates des images. Il signale les
  positions douteuses et laisse une case vide si le mobile disparaît derrière un obstacle ou sort du champ.
- Le tableau indique « En suspens » pour les points à refaire. Un double-clic permet de repointer
  le mobile ou de confirmer son absence. Le projet et les sauvegardes de secours gardent les propositions.
- Les graphes, trajectoires, vitesses, accélérations et exports écartent les points en suspens.
  Le CSV et les tableaux Python gardent les dates d’origine et omettent les images sans mesure exploitable.

## [0.6.0] — 2026-12-14, MeVCine uniquement

- MeVCine ouvre les vidéos directement avec les bibliothèques FFmpeg. Les versions autonomes
  ne lancent plus `ffprobe` ni `ffmpeg` pour lire une vidéo.
- La navigation décode les images à la demande. Les dates de présentation restent prises en
  compte pour le pointage des vidéos à cadence variable, y compris après un saut dans le film.

## [0.5.1] — 2026-12-12

### Protection des fichiers

- **MeVCine et MeVReg** demandent confirmation avant de remplacer un fichier quand le logiciel ajoute lui-même son extension.
- **MeVPix et MeVReg** permettent d’enregistrer une copie sous un nouveau nom après le déplacement du fichier d’origine.
- **MeVSono** garde la prise à enregistrer pendant l’ouverture d’un autre son. La fermeture ne déclenche plus deux demandes de sauvegarde simultanées.

### MeVReg

- Un changement de nom conserve le rôle des coefficients et des constantes d’un modèle personnel. Supprimer une mesure nommée `e` signale la référence manquante dans les calculs qui en dépendent.
- L’annulation et le rétablissement d’une saisie conservent la cohérence des résultats des scripts liés.
- Le collage préserve les lignes vides en bord de sélection. L’import CSV reconnaît les unités avec des parenthèses imbriquées et les en-têtes tels que `t;Na`.
- L’import des grands fichiers CSV est plus rapide. MeVReg détermine le format sur un échantillon et évite de découper deux fois toutes les lignes.
- Les sommes et moyennes calculées par formule conservent les petites valeurs quand de grands nombres se compensent.
- L’export Python distingue les noms de grandeurs que Python pourrait confondre, prend en charge les chiffres en indice et corrige les puissances d’exposant entier négatif.

### MeVCine

- Le pointage conserve les images quand la dernière trame d’une vidéo reste affichée plus longtemps. Effacer la cadence ne laisse plus une valeur intermédiaire active.
- Les dates de deux images successives restent distinctes dans les exports CSV et Python des longues vidéos.
- L’ouverture contrôle les valeurs d’étalonnage et de cadence des projets. La fermeture pendant un message d’erreur au démarrage a été corrigée.

### MeVPix

- Les étiquettes des mesures qui partagent le même milieu, comme les diamètres intérieur et extérieur d’une rondelle, sont décalées pour rester lisibles.
- Sous Linux, le menu « Ouvrir avec » propose aussi MeVPix pour les photos HEIF et HEIC. La lecture dépend des décodeurs installés.

### MeVSono

- Les extraits CSV conservent neuf décimales pour les dates. Le TP du sinus à 440 Hz passe de MeVSono à l’analyse de Fourier de MeVReg sans rééchantillonnage.
- Le clic sur un spectre et le zoom tiennent compte des seuls pics visibles.

## [0.5.0] — 2026-12-12

### Dans les quatre logiciels

- **Mode présentation.** Le menu Fichier ou **Ctrl+F11** passe en plein écran et agrandit
  les textes de 20 % si la largeur le permet. On peut ajuster le zoom pendant la projection.
  Un deuxième appui sur **Ctrl+F11** rétablit la fenêtre et le zoom précédents.
- **Documentation.** Un guide hors connexion rassemble les notices, les raccourcis, les fichiers de TP et des parcours entre les quatre logiciels. Les notices intégrées restent disponibles avec **F1**.
- **Exports CSV.** MeVCine, MeVPix et MeVSono écrivent les nombres directement dans le
  tableau à exporter, ce qui accélère la préparation des grandes séries.

### MeVReg

- **Moyenne glissante.** Dans « Exploiter » ou le menu « Analyse », choisir une grandeur et un
  nombre impair de points. Par défaut, `lissage(pH, 5)` utilise la mesure courante et les deux
  voisines de chaque côté. Aux extrémités, la fenêtre se réduit. Les cases vides restent vides.
  La nouvelle grandeur se recalcule après chaque correction des mesures.
- **Saisie au clavier.** À la création d’une grandeur, d’une colonne ou d’un paramètre, on peut
  saisir le nom immédiatement. La touche Tab passe au champ suivant.
- **Calculs et historique.** Après la correction d’une mesure, MeVReg peut limiter le calcul
  aux formules qui en dépendent. L’historique prend moins de mémoire quand une correction
  modifie des milliers de moyennes voisines.

### MeVCine

- Dans le guide, ouvrir « Vidéo au ralenti ? » permet de saisir directement la cadence de capture.

### MeVPix

- **Photos HEIC.** MeVPix ouvre les photos HEIC des téléphones (iPhone…), dans le bon sens. La
  version Windows et l’AppImage contiennent le lecteur HEIF de KImageFormats, avec libheif et
  libde265, réduits au décodage. Le paquet .deb installe ce lecteur avec Ubuntu ; le paquet .rpm
  l’installe aussi, mais Fedora demande en plus `libheif-freeworld` de RPM Fusion. Le fichier
  `BREVETS-HEVC.txt` signale que le HEVC peut être couvert par des brevets.
- Après le tracé du segment d’étalonnage, on peut saisir la longueur et valider avec Entrée.

### MeVSono

- Au premier chargement, le signal reçoit le focus. Tab donne accès aux boutons du panneau
  latéral et de lecture. Espace actionne le bouton sélectionné ou commande la lecture sur le signal.

## [0.4.0] — 2026-11-20

### MeVPix

- **Ouverture et zoom.** MeVPix démarre sur l’accueil sans charger d’image. Les loupes + et − et
  le bouton « Ajuster à la fenêtre » se trouvent en bas à droite de la photo. Le zoom de précision
  affiche les pixels en pleine résolution, y compris sur les grandes images.
- **Menus et barre d’outils.** Chaque commande des menus Fichier et Aide a son pictogramme.
  Les icônes d’ouverture, d’étalonnage, de mesure et de profil accompagnent leur libellé dans la barre d’outils.
- **Formats d’image.** La boîte d’ouverture et la notice F1 indiquent les formats pris en charge
  par les lecteurs Qt installés. La barre d’état signale les conversions vers 8 bits par composante.
- **Séances.** `Ctrl+S` enregistre dans la séance courante. « Enregistrer la séance sous… » crée
  une copie. Le titre indique le nom de la séance et les modifications en attente. Avant de fermer
  ou d’ouvrir un autre fichier, on peut enregistrer, abandonner les modifications ou annuler.
  Une sauvegarde annulée ou en échec laisse le travail ouvert.
- **Édition et étalonnage.** Échap annule le geste en cours. `Ctrl+Z` revient aussi sur les
  déplacements, les changements d’échelle et les suppressions de mesures. Si une référence a été
  modifiée après validation, MeVPix demande quelle échelle utiliser pour copier le tableau,
  exporter le profil ou produire une image annotée.
- **Profil d’intensité.** Les boutons A et B et les flèches du clavier permettent d’avancer
  d’un échantillon. Le survol lit l’intensité sur la courbe. Un double-clic rétablit la vue
  entière en conservant les curseurs. Le tracé conserve les extrema quand les points sont
  denses, et le calcul signale les bandes tronquées au bord de l’image. Le CSV contient toute la coupe.
- **Image annotée.** Le presse-papiers et le PNG peuvent inclure la coupe, les curseurs A/B et,
  sous la photo, le graphique avec Δx. Les deux sorties reproduisent la composition de l’aperçu.
- **Documentation.** Les notices française et anglaise illustrent les menus, les outils,
  la sauvegarde et les exports avec des captures agrandissables dans chaque langue.
  F1 les ouvre hors connexion depuis le cache personnel ou un dossier temporaire privé.

### MeVCine

- **Pointage.** La visée assistée utilise les pointages et les corrections de l’élève pour
  proposer la position suivante. Quand plusieurs positions sont plausibles, l’élève reprend
  la main. Le projet conserve les références de chaque objet.
- **Séances.** Chaque séance a sa propre copie de secours, y compris lorsque deux fenêtres
  travaillent sur la même vidéo. Le grapheur permet de cliquer sur une mesure pour retrouver
  l’image correspondante.

### MeVReg

- **Séance guidée.** Le mode Simplifié accompagne l’élève de la saisie des mesures au compte
  rendu. Le TP de la loi d’Ohm fourni avec la notice permet d’ajuster une droite et d’examiner
  les résidus.
- **Python.** Les scripts utilisent NumPy pour le calcul matriciel et les transformées de Fourier.
  La version portable pour Windows emporte NumPy, les réglages et les fichiers de récupération
  sur la clé USB lorsque celle-ci est accessible en écriture.

### MeVSono

- **Prise de son.** L’élève peut choisir son microphone et sa sortie audio, surveiller le niveau
  pendant l’enregistrement et conserver sa prise en WAV.
- **Analyse.** Les flèches du clavier parcourent les pics du spectre. La recherche de la
  fondamentale et de ses harmoniques tient compte des battements et indique quand la période
  reste indéterminée. L’export CSV affiche sa progression et peut être annulé.

## [0.3.4] — 2026-11-17

### Les quatre logiciels

- **Téléchargement** : chaque fichier de la release est aussi publié sous un nom sans numéro de
  version (`MeVCine-windows-x64-setup.exe`, `mevcine_amd64.deb`…). L'adresse
  `https://github.com/melectronvolt/MevSuite/releases/latest/download/<fichier>` mène ainsi
  toujours à la dernière version : liens permanents, mises à jour d'un parc (WAPT, GPO) sans
  changer l'adresse à chaque version. Le README les donne en entier.
- **Code source** : publié aussi sur la Forge des communs numériques éducatifs, en copie ; les
  versions à installer restent publiées sur GitHub seulement (README, « Où trouver MevSuite »).

### MeVCine

- **Suivi automatique** : un objet que le suivi ne retrouve pas sur une image n'est plus remplacé par
  l'objet suivant ; chaque objet garde ses propres mesures.
- **Projets** : un objet non pointé au milieu d'une ligne est enregistré (« nan ») au lieu de décaler
  les colonnes des objets suivants ; le fichier s'arrête à la dernière image pointée.
- Un fichier qui n'a pas été écrit par MeVCine est refusé avec le message « Fichier non reconnu ».
