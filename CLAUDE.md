# Règles du projet

Jeu type Tamagotchi pour M5StickC Plus2, personnage : **Pico**, petit
dinosaure pixel simple sur fond noir.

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
- Fond noir, personnage simple avec peu de détails, luminosité basse pour
  économiser la batterie.
- Mini-jeux en paysage 240 × 135, bouton A sous le pouce droit.
- Le README documente toute fonctionnalité notable ajoutée ou supprimée.

## CI et releases

- La CI compile le firmware à chaque push et chaque pull request et publie
  le binaire complet en artefact.
- Chaque push sur `main` crée une release GitHub avec le binaire complet
  `pico-runner-merged.bin` (à flasher à l'offset `0x0`).
