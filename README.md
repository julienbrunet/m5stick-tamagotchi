# Pico — Tamagotchi M5StickC Plus2

Vrai petit Tamagotchi pour **M5StickC Plus2** : Pico naît d'un œuf
mystérieux et grandit de la naissance à l'âge adulte. L'espèce est tirée
au hasard à l'éclosion parmi **10 créatures** — le monstre rose kawaii et
9 animaux (renard, lapin, chat, ours, panda, cochon, souris, pingouin,
chien) — puis conservée en mémoire flash pour toute sa vie.

## Orientation

L'écran principal et les soins restent en **mode vertical (portrait
135 × 240)** pour afficher Pico en grand, avec le maximum de détails.
L'appareil bascule en **horizontal (paysage 240 × 135) uniquement pour les
mini-jeux**, et revient automatiquement en portrait à la fin de chaque jeu.

## La vie de Pico

- **Premier démarrage** : un œuf mystérieux bouge à l'écran, un appui sur
  **A** le fait éclore — surprise, l'espèce est tirée au hasard et affichée
  en gros, puis sauvegardée immédiatement.
- **Évolution lente, 4 stades** : naissance le premier jour (moins de
  24 h), bébé de 1 à 3 jours, enfant de 3 à 7 jours, adulte après 7 jours.
  Chaque soin fait avancer l'évolution de 30 minutes, jusqu'à 12 h
  d'avance au maximum.
- **Jauges et santé** : santé, faim, joie, énergie et propreté sont
  affichées sur l'écran principal. La santé (100 au départ) baisse de
  0,5 point/heure par jauge critique (moins de 10), multiplié par le
  stade (voir difficulté ci-dessous) ; elle remonte de 2 points/heure
  quand toutes les jauges dépassent 30, et **Soigner** la restaure aussi.
  Sous 50, Pico est malade (« Il va mal ! » en gros sur l'accueil) ;
  sous 25, « Danger ! » / « Il va mourir » clignote. À 0, **Pico meurt** :
  l'accueil affiche la créature en niveaux de gris, yeux en X, pierre
  tombale, « Il est mort », son espèce et l'âge atteint. Le menu se
  réduit alors à **Repartir** et **Éteindre**, et l'accueil propose
  « A : nouvel œuf » (nouveau tirage) ; la mort est définitive et sauvegardée en flash, y
  compris si elle survient pendant une absence.
- **Difficulté croissante** : plus Pico grandit, plus c'est dur de le
  garder vivant. Décroissance des jauges ×0,7 à la naissance, ×1 bébé,
  ×1,4 enfant, ×1,9 adulte ; perte de santé en négligence ×0,6 / ×1 /
  ×1,6 / ×2,2 ; efficacité des soins ×1,1 / ×1 / ×0,9 / ×0,8. En
  négligence totale depuis des jauges pleines, la mort survient en
  environ 3 jours pour un nouveau-né, 2,5 jours pour un bébé, moins de
  2 jours pour un enfant et ~32 h pour un adulte : un adulte soigné au
  quotidien reste en vie, quelques jours d'oubli sont mortels.
- **Humeur** : le monstre rose change d'expression (heureux, triste aux
  oreilles tombantes, fatigué), les animaux affichent une bulle (larme,
  Zzz, croix de maladie).
- **Accueil épuré** : « Jour XX » (jours de survie) et batterie en haut,
  l'animal en grand au centre, et en bas 5 petits ronds plus ou moins
  pleins, sans nom, pour la santé, la faim, la joie, la forme et la
  propreté. Un appui sur **A** affiche les caractéristiques détaillées
  (noms en gros, barres et pourcentages), un deuxième appui sur **A**
  ouvre le menu des soins, **PWR** revient en arrière.
- **Soins** (menu **S'occuper**, gros caractères sur un seul écran) :
  Nourrir, Jouer, Laver, Dormir, Soigner, Éteindre. Pas de
  « Repartir » tant que l'animal est vivant : on ne recommence pas
  volontairement, seul un animal mort permet un nouvel œuf depuis
  l'écran d'accueil.
- **Animations de retour à l'accueil** : après chaque soin et chaque
  jeu, retour sur la page d'accueil avec ~2,6 s d'animation (animal en
  grand qui bouge, particules, gros libellé), interrompable par **A**
  ou **PWR** : pommes et cœurs en mâchant pour Nourrir, bulles et
  gouttes en se secouant pour Laver, Zzz et respiration lente pour
  Dormir, croix et cœurs verts en se redressant pour Soigner, sauts,
  étoiles et gouttes de sueur après un jeu réussi, tête basse et
  larmes après une défaite rapide.
- **Batterie** affichée en permanence en haut de l'écran, avec un éclair
  pendant la charge USB.
- **Sauvegarde** dans la mémoire flash : âge, stade, jauges et scores sont
  conservés même batterie vide. Sauvegarde à chaque action, chaque minute,
  avant extinction et quand la batterie devient faible. Au rallumage, le
  temps écoulé (horloge RTC) est pris en compte, plafonné à 3 jours et
  simulé pas à pas : une longue absence peut donc le tuer, et on retrouve
  alors l'écran de mort au rallumage.
- **Éteindre** depuis le menu : écran « À bientôt ! », puis extinction
  complète. Rallumage par appui long sur le bouton latéral d'alimentation (**PWR**).
- L'écran s'éteint tout seul après 30 s d'inactivité ; n'importe quel bouton
  le réveille.

## Mini-jeux (paysage, remontent la joie)

Depuis l'écran principal : **A** (menu) → **Jouer**, puis **A** pour lancer :

1. **Course** : Pico court et saute par-dessus les cactus et les oiseaux.
   **A** sauter, **B** se baisser (chute rapide en l'air). Meilleur score
   sauvegardé.
2. **Pommes** : incliner l'appareil pour attraper les pommes qui tombent
   (30 s). **A**/**B** déplacent aussi Pico.
3. **Souffle** : souffler franchement et en continu sur le microphone
   (5 à 8 s) pour chasser le nuage de pluie et faire revenir le soleil ;
   si on arrête, le nuage revient. Maintenir **A** donne le même effort
   si le micro ne réagit pas.
4. **Étoiles** : incliner l'appareil pour guider Pico vers les étoiles,
   10 à attraper en 30 s, en évitant les bombes qui apparaissent loin
   du joueur pour 2 à 3 s : en toucher une, c'est perdu.

Perdre trop tôt fait baisser le moral : crash avant 30 points à la
course, bombe aux étoiles, 3 pommes ou moins attrapées, nuage chassé
à moins de 40 % au souffle = **joie −10** et expression triste pendant
une minute. Réussir augmente la joie comme avant.

Un **appui court sur PWR** (bouton latéral d'alimentation) sort
immédiatement de n'importe quel mini-jeu et revient à l'écran
principal (la consigne « PWR sortir » est affichée en gros dans chaque jeu) ;
la joie et le score acquis sont sauvegardés au passage. La fin d'un jeu
ramène à l'accueil avec l'animation d'exercice (voir plus haut) et le
score affiché.

## Commandes

Portrait :

- **A** : accueil → caractéristiques détaillées → menu des soins / valider (l'accueil ne montre que l'animal et 5 ronds de niveau sans nom : santé, faim, joie, forme, propreté)
- **B** : élément suivant dans les menus (les jeux passent par **Menu → Jouer**, pas d'accès direct depuis l'accueil)
- **PWR** (bouton latéral d'alimentation) : appui court = retour ; appui long = allumer/éteindre l'appareil

Paysage (mini-jeux) : **A** action, **B** secondaire, **PWR** appui court = sortir vers l'écran principal.

## Compiler

[PlatformIO](https://platformio.org/), framework Arduino, bibliothèque
[M5Unified](https://github.com/m5stack/M5Unified) :

```sh
pio run -e m5stickc-plus2
```

Les sprites (`src/sprites.h`, indexés 8 bits avec palette RGB565 partagée,
index 0 = transparent, 10 espèces × 4 stades) sont générés depuis les
planches de personnage validées :

```sh
python3 tools/make_sprites.py <rose-evolutions.webp> <rose-expressions.webp> \
    <renard-lapin-chat.webp> <ours-panda-cochon.webp> <souris-pingouin-chien.webp>
```

L'interface utilise de grandes polices (Font4 26 px pour les titres,
Font2 16 px pour les items et le texte) pour rester lisible sur le petit
écran. Les menus sont courts : menu principal et menu des jeux tiennent
chacun sur un seul écran, sans défilement.

## Flasher

### Depuis les releases GitHub (recommandé)

Chaque modification mergée dans `main` produit une
[release](https://github.com/julienbrunet/m5stick-tamagotchi/releases) avec
le binaire complet `pico-runner-merged.bin`, à flasher à l'offset `0x0`.

Sous Windows (esptool installé via `pip install esptool`) :

```powershell
python -m serial.tools.list_ports
```

Remplacer `COMx` par le port trouvé à cette commande, puis choisir :

**Mise à jour qui garde l'animal** (recommandé si Pico vit déjà sur
l'appareil) : flasher le firmware seul à l'offset `0x10000`, la
sauvegarde en mémoire flash (NVS à `0x9000`) est préservée, et le format
de sauvegarde versionné migre en douceur (nouveaux champs = valeurs par
défaut, jamais de reset) :

```powershell
python -m esptool --chip esp32 --port COMx write-flash 0x10000 pico-tamagotchi-update.bin
```

**Installation complète** (premier flash, ou repartir de zéro) : le
binaire fusionné à l'offset `0x0` écrase tout, **y compris la sauvegarde**
(la zone NVS à `0x9000` est remplie de `0xFF`) :

```powershell
python -m esptool --chip esp32 --port COMx write-flash 0x0 pico-runner-merged.bin
```

### Depuis les sources

```sh
pio run -e m5stickc-plus2 -t upload
```

## Intégration continue

Le workflow GitHub Actions compile le firmware à chaque push et chaque pull
request, publie le binaire en artefact, et crée une release avec le binaire
complet à chaque push sur `main`.

## Matériel

M5StickC Plus2 : ESP32-PICO-V3-02, écran TFT 1,14" 135 × 240, trois boutons,
buzzer, IMU MPU6886, microphone, RTC BM8563, batterie 200 mAh, USB-C.
Le fond noir, la luminosité réduite et l'extinction automatique de l'écran
limitent la consommation.
