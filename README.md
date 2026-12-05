# ARP DRIVE EQ (VST3, macOS)

Égaliseur paramétrique 8 bandes avec spectre en direct. Chaque bande possède son propre
Drive et son propre type de saturation : la saturation ne s'applique qu'à la zone de fréquences
de cette bande (fréquence + Q), indépendamment du gain de la bande.

Version 1.1 : 9 types de saturation, Drive indépendant du gain, suréchantillonnage x4
(x2 à 88,2/96 kHz) contre le repliement, nouvelle façade en aluminium brossé.
Version 1.3 : boutons vus de face rendus en 3D (dessus blanc satiné légèrement bombé, grand arrondi chromé,
ombre portée douce), aluminium brossé fin avec une bande de lumière diagonale marquée et une ombre générale,
sélecteurs de bande en voyants carrés.

Version 1.4 : réglage INPUT, VU-mètres stéréo à LED en entrée (à gauche) et en sortie (à droite),
clipper de sortie à -0,3 dBFS (bouton CLIP sous le VU de droite).

Version 1.7 : module Drive réduit à Tube / Console avec un inverseur et un bouton ON ; chrome plus contrasté ;
boutons carrés en plastique réaliste ; valeurs dans des cases noires ; plus de texte en bas.
Version 1.6 : plug-in entièrement distinct de l'ancien « Amber Drive EQ » (nom, codes VST3, identifiant de bundle),
les deux peuvent cohabiter dans Reaper pour comparer. La saturation est placée AVANT le gain de la bande :
le taux de saturation ne dépend que du Drive, le gain monte ou baisse le son saturé ;
bouton ON/OFF (bypass) en haut à gauche ; les touches 1-8 activent / désactivent les bandes ;
boutons rotatifs réduits d'un tiers ; VU de sortie sans rouge quand le clipper est actif.

## Utilisation

- ON/OFF (en haut à gauche, anneau bleu = actif) : bypass. Le son passe tel quel quand c'est OFF,
  aligné sur la latence (pas de décalage), avec un fondu de 15 ms. Relié au bypass du DAW.
- Touches carrées 1 à 8 : un appui allume la bande (et la sélectionne), un nouvel appui l'éteint.
  Liseré blanc = bande dont les réglages sont affichés en bas. Pour changer de bande sélectionnée : clic sur son point dans l'écran.
- Drive : la saturation s'applique à la zone (fréquence + Q) AVANT le gain de la bande. Le taux de saturation
  ne dépend que du Drive ; le gain de la bande monte ou baisse ensuite ce son saturé, sans changer le taux.
  Le niveau de la zone est compensé automatiquement : la saturation ajoute densité et harmoniques sans faire baisser le volume.
- VU : LED rouge uniquement à 0 dBFS. Voyant du haut de la sortie : ambre quand le clipper travaille, rouge si 0 dBFS est atteint.

- INPUT (en bas à gauche) : gain avant l'EQ. Le VU de gauche mesure le signal après ce réglage.
- OUTPUT : gain de sortie. Le VU de droite mesure le signal final (après OUTPUT et clipper).
- VU-mètres crête stéréo, 57 LED par canal (pas de 0,5 dB entre 0 et -12 dBFS), maintien de crête 1,5 s.
  Ils permettent de voir le déséquilibre gauche/droite créé par les saturations et de le corriger.
  Voyant OVER : à l'entrée, dépassement de 0 dBFS ; à la sortie, le plafond du clipper est atteint (ou 0 dBFS dépassé).
- CLIP -0.3 (voyant rouge sous le VU de droite) : clipper à genou doux, transparent sous -1,7 dBFS,
  plafond -0,3 dBFS. Il est calculé en suréchantillonné (peu de repliement). Désactivé par défaut.

- Double-clic dans le graphique : ajoute une bande (jusqu'à 8). Double-clic sur un point : le supprime.
- Glisser un point : fréquence et gain. Molette sur un point : largeur (Q).
- Clic droit sur un point : type de filtre (Bell, Low/High Shelf, Low/High Cut, Notch) ou suppression.
- DRIVE : quantité de saturation de la zone (0 à +30 dB envoyés dans la saturation, niveau compensé).
  L'anneau orange autour du point indique la quantité de Drive, le nom du type est écrit sous le point.
  Pas de Drive sur Low Cut / High Cut.
- Module Drive (encadré) : bouton carré ON (ambre) pour activer / couper la saturation de la bande,
  et inverseur à 2 positions sous le bouton : TUBE (chaud, harmoniques paires et impaires) ou CONSOLE
  (classe A, plus mordant). Le changement se fait sans clic (fondu de 30 ms).
- Le suréchantillonnage ajoute une petite latence, signalée au DAW (Reaper la compense automatiquement).

## Compiler dans le cloud (GitHub Actions)

1. Créez un nouveau dépôt GitHub et envoyez-y ce dossier (y compris `.github/workflows/build.yml`).
2. Onglet Actions > "Build VST3 (macOS)" > Run workflow.
3. Téléchargez l'artefact `ARP-DRIVE-EQ-VST3-macOS`, décompressez-le, placez `ARP DRIVE EQ.vst3`
   dans `~/Library/Audio/Plug-Ins/VST3/`.
4. Terminal : `xattr -cr ` puis glissez le fichier .vst3 dans la fenêtre, Entrée.
   Puis `codesign --force --deep --sign - ` et glissez de nouveau le fichier, Entrée.
5. Reaper : Preferences > Plug-ins > VST > Clear cache and re-scan.

Le nom affiché comme fabricant se change dans `CMakeLists.txt` (ligne `COMPANY_NAME`).
