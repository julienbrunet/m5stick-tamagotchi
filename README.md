# Pico Runner — M5StickC Plus2

Petit jeu de course d'obstacles pour **M5StickC Plus2**, dans l'esprit du
dinosaure hors-ligne : Pico, un petit dinosaure pixel en une seule couleur sur
fond noir, court en paysage (240 × 135) et saute par-dessus les cactus.

C'est le premier essai d'un projet plus large de compagnon type Tamagotchi
sur M5StickC Plus2.

## Commandes

L'appareil se tient en paysage, bouton A sous le pouce droit.

- **A** : démarrer, sauter, rejouer
- **B** (en haut) : se baisser ; en l'air, chute rapide
- **C** (en bas) : appui long pour allumer/éteindre l'appareil

Le score augmente avec la distance, la vitesse aussi. Après 150 points, des
oiseaux apparaissent à trois hauteurs. Le meilleur score est conservé dans la
mémoire flash de l'appareil.

## Compiler

Le projet utilise [PlatformIO](https://platformio.org/) avec le framework
Arduino et la bibliothèque [M5Unified](https://github.com/m5stack/M5Unified).

```sh
pio run -e m5stickc-plus2
```

## Flasher

### Depuis les releases GitHub (recommandé)

Chaque modification mergée dans `main` produit une
[release](https://github.com/julienbrunet/m5stick-tamagotchi/releases) avec le
binaire complet `pico-runner-merged.bin`, à flasher à l'offset `0x0` :

```sh
pip install esptool
esptool.py --chip esp32 --port PORT write_flash 0x0 pico-runner-merged.bin
```

Remplacer `PORT` par le port série de l'appareil (`/dev/ttyUSB0`,
`/dev/ttyACM0`, `COM3`…).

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
Le fond noir et la luminosité réduite limitent la consommation de l'écran.
