# Pico — Tamagotchi M5StickC Plus2

Vrai petit Tamagotchi pour **M5StickC Plus2** : Pico est un monstre rose
kawaii qui naît d'un œuf en bébé blob, grandit en enfant puis en adulte, et
dont il faut s'occuper au quotidien.

## Orientation

L'écran principal et les soins restent en **mode vertical (portrait
135 × 240)** pour afficher Pico en grand, avec le maximum de détails.
L'appareil bascule en **horizontal (paysage 240 × 135) uniquement pour les
mini-jeux**, et revient automatiquement en portrait à la fin de chaque jeu.

## La vie de Pico

- **Premier démarrage** : un œuf bouge à l'écran, un appui sur **A** le fait
  éclore.
- **Évolution** : bébé les 6 premières heures, enfant de 6 à 24 h, adulte
  après 24 h. Les soins réguliers accélèrent l'évolution (jusqu'à 2 h de
  bonus).
- **Jauges** : faim, joie, énergie et propreté baissent en temps réel.
  L'expression de Pico suit ses besoins : heureux, triste (oreilles
  tombantes), fatigué, ou malade si on le néglige — mais il ne meurt jamais.
- **Soins** (bouton **A**) : Nourrir, Jouer, Laver, Dormir, Soigner,
  Éteindre, Recommencer (avec confirmation).
- **Batterie** affichée en permanence en haut de l'écran, avec un éclair
  pendant la charge USB.
- **Sauvegarde** dans la mémoire flash : âge, stade, jauges et scores sont
  conservés même batterie vide. Sauvegarde à chaque action, chaque minute,
  avant extinction et quand la batterie devient faible. Au rallumage, le
  temps écoulé (horloge RTC) est pris en compte, plafonné à 3 jours : Pico
  aura faim et sera grognon, mais vivant.
- **Éteindre** depuis le menu : écran « À bientôt ! », puis extinction
  complète. Rallumage par appui long sur **C**.
- L'écran s'éteint tout seul après 30 s d'inactivité ; n'importe quel bouton
  le réveille.

## Mini-jeux (paysage, remontent la joie)

Bouton **B** depuis l'écran principal, puis **A** pour lancer :

1. **Course** : Pico court et saute par-dessus les cactus et les oiseaux.
   **A** sauter, **B** se baisser (chute rapide en l'air). Meilleur score
   sauvegardé.
2. **Pommes** : incliner l'appareil pour attraper les pommes qui tombent
   (30 s). **A**/**B** déplacent aussi Pico.
3. **Souffle** : souffler sur le microphone pour chasser le nuage de pluie
   et faire revenir le soleil (maintenir **A** si le micro ne réagit pas).
4. **Étoiles** : incliner l'appareil pour guider Pico vers les étoiles,
   10 à attraper en 30 s.

**C** quitte un mini-jeu en cours.

## Commandes

Portrait :

- **A** : menu des soins / valider
- **B** : jeux / élément suivant
- **C** : retour (appui long : allumer/éteindre l'appareil)

Paysage (mini-jeux) : **A** action, **B** secondaire, **C** quitter.

## Compiler

[PlatformIO](https://platformio.org/), framework Arduino, bibliothèque
[M5Unified](https://github.com/m5stack/M5Unified) :

```sh
pio run -e m5stickc-plus2
```

Les sprites de Pico (`src/sprites.h`, RGB565, noir = transparent) sont
générés depuis les planches de personnage validées :

```sh
python3 tools/make_sprites.py <planche-evolutions.webp> <planche-expressions.webp>
```

## Flasher

### Depuis les releases GitHub (recommandé)

Chaque modification mergée dans `main` produit une
[release](https://github.com/julienbrunet/m5stick-tamagotchi/releases) avec
le binaire complet `pico-runner-merged.bin`, à flasher à l'offset `0x0`.

Sous Windows (esptool installé via `pip install esptool`) :

```powershell
python -m serial.tools.list_ports
python -m esptool --chip esp32 --port COMx write-flash 0x0 pico-runner-merged.bin
```

Remplacer `COMx` par le port trouvé à la première commande.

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
