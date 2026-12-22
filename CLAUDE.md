# Règles du projet

Vrai Tamagotchi pour M5StickC Plus2, personnage : **Pico**, espèce tirée
au hasard à l'éclosion parmi 10 créatures (monstre rose kawaii + 9 animaux)
d'après les images de référence de Juju, 4 stades (naissance, bébé, enfant,
adulte), croissance lente (24 h / 3 j / 7 j). Sprites indexés 8 bits
(palette RGB565) dans `src/sprites.h`, générés par `tools/make_sprites.py`
depuis les planches validées. Attention couleurs : pousser les sprites
avec `canvas.setSwapBytes(true)`, sinon M5GFX les lit en swap565 et les
couleurs sont fausses. Textes en grandes polices Font4/Font2 uniquement.

## Cadre de travail

- Conversation avec Juju en français.
- Une branche dédiée et une pull request pour chaque modification.
- Aucun push direct sur `main` (après le commit d'initialisation).
- Autonomie jusqu'à la pull request verte prête à merger ; merge uniquement
  après l'accord explicite de Juju.
- Après un merge, suivre la CI de `main` et vérifier la release produite.
- Pour les modifications d'interface, montrer d'abord des maquettes ou des
  captures au format réel de l'écran avant d'implémenter.

## Code

- C++ Arduino avec PlatformIO et M5Unified.
- Identifiants de code en anglais, commentaires et textes d'interface en
  français.
- Commits conventionnels en français.
- Fond noir, luminosité basse et extinction automatique de l'écran pour
  économiser la batterie.
- Écran principal et soins en portrait 135 × 240, sprite le plus grand
  possible ; bascule en paysage 240 × 135 uniquement pour les mini-jeux,
  avec retour automatique en portrait à la fin du jeu.
- Le README documente toute fonctionnalité notable ajoutée ou supprimée.

## CI et releases

- La CI compile le firmware à chaque push et chaque pull request et publie
  le binaire complet en artefact.
- Chaque push sur `main` crée une release GitHub avec le binaire complet
  `pico-runner-merged.bin` (à flasher à l'offset `0x0`).
