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

- **Horaire, date réelle et nuit forcée** : au tout premier démarrage,
  un écran de réglage demande l'heure actuelle au format 24 h puis la
  date **JJ/MM/AAAA** (**B** ajoute 1, maintenu il défile, **PWR**
  retire 1, **A** valide les heures, les minutes, le jour, le mois
  puis l'année). La date est nécessaire pour que « Jour XX » avance à
  chaque **minuit réel** et pas seulement toutes les 24 h d'âge.
  Date et heure sont écrites dans l'horloge RTC BM8563, qui les garde
  appareil éteint tant que la batterie n'est pas complètement à plat :
  aucun réglage n'est alors redemandé. Si la batterie tombe
  complètement à plat au point que le RTC perde l'heure, l'écran de
  réglage réapparaît au démarrage suivant, et le temps écoulé pendant
  la période inconnue est ignoré. **Il n'y a aucun moyen de re-régler
  l'heure ou la date depuis l'interface** (l'option depuis l'écran
  État a été supprimée après un déréglage à minuit qui bloquait
  l'appareil en nuit forcée). Les updates ordinaires ne forcent
  **aucun** écran de réglage, même sur un appareil où le marqueur de
  setup forcé n'a jamais été validé (`kRequiredClockSetupVersion`
  vaut 0) : le réglage ne réapparaît qu'au premier démarrage ou si
  le RTC a perdu l'heure.
  Corriger l'horloge décale aussi la naissance enregistrée du même
  écart, donc ni l'âge ni le Jour affiché ne changent. Entre **21 h 30 et 7 h 00**, c'est la nuit
  forcée : Pico dort, **aucune action n'est possible**, ni soins, ni
  menus, ni jeux — y compris si l'appareil est démarré pendant la
  nuit ou si 21 h 30 arrive en pleine partie. L'écran spécial de nuit
  affiche l'heure actuelle en gros, Pico endormi avec ses Zzz et
  « Il dort ! Reviens demain a 7h » (après minuit : « Reviens a 7h ») ;
  un appui rallume seulement l'écran quelques secondes pour voir
  l'heure, sans réveiller Pico. **La nuit est protégée** : aucune
  baisse de faim, intelligence, propreté ou santé entre 21 h 30 et 7 h,
  aucune mort possible pendant le dodo imposé, aucune nouvelle
  maladie, et le délai de maladie de 24 h est en pause jusqu'à 7 h.
  Seule l'énergie remonte, comme pendant le sommeil volontaire ;
  l'âge et le Jour calendaire continuent normalement. À **7 h**,
  réveil automatique si l'appareil est allumé ; rallumé après 7 h, la
  vie reprend normalement, avant 7 h on retombe sur l'écran de nuit.
- **Premier démarrage** : après le réglage de l'heure et de la date, un œuf mystérieux bouge à l'écran, un appui sur
  **A** le fait éclore — surprise, l'espèce et un prénom rigolo (base de 187 noms courts :
  dessins animés, nourriture, noms d'animaux) sont tirés au hasard,
  affichés en gros, puis sauvegardés immédiatement pour toute sa vie.
  Le prénom s'affiche sous « Jour XX » sur l'accueil, un peu plus gros que le jour.
- **Jour calendaire** : la date et l'heure réelles de l'éclosion sont
  sauvegardées en flash. « Jour 1 » le jour de l'éclosion, +1 à chaque
  minuit réel, y compris appareil éteint pendant un ou plusieurs
  minuits et pendant la nuit forcée ; après la mort, le jour atteint
  est figé à la date du décès. Pour un animal déjà vivant avant
  l'arrivée de la date réelle, la naissance est déduite une fois de
  l'âge déjà accumulé (maintenant − âge) au premier réglage de la
  date, sans reset ; approximation : l'âge accumulé est plafonné à
  3 jours par absence et ignore les périodes RTC perdu, la naissance
  déduite peut donc être plus récente que la vraie éclosion après une
  très longue absence.
- **Évolution, 4 stades** : naissance le premier jour (moins de
  24 h), bébé de 24 à 48 h, enfant dès 48 h, adulte dès 4 jours.
  Chaque soin fait avancer l'évolution de 30 minutes, jusqu'à 12 h
  d'avance au maximum pour les passages naissance→bébé et
  bébé→enfant, et jusqu'à 24 h d'avance pour le passage
  enfant→adulte : un animal très soigné peut donc devenir adulte
  dès 3 jours d'âge réel, sans accélérer les stades précédents
  au-delà de 12 h. Les stades restent basés sur l'âge écoulé en
  heures, pas sur le Jour calendaire : éclos à 23 h, Pico passe
  « Jour 2 » à minuit tout en restant au stade naissance jusqu'à ses
  24 h.
- **Jauges et santé** : santé, faim, intelligence, énergie et propreté sont
  affichées sur l'écran principal. La santé (100 au départ) baisse de
  0,5 point/heure par jauge critique (moins de 10), multiplié par le
  stade (voir difficulté ci-dessous) ; elle remonte de 2 points/heure
  quand toutes les jauges dépassent 30, et **Soigner** la restaure aussi.
  Le **trop-plein** la dégrade aussi : nourrir alors que la faim dépasse
  déjà 85 coûte de 3 points de santé juste au-dessus de 85 jusqu'à 8
  points à 100 (proportionnel à l'excès), sans bloquer le repas ; la faim
  reste plafonnée à 100.
  Logique de l'**énergie** : **dormir** est la source principale
  (base +30/h pendant le sommeil, modulée par le stade : +33/h à la
  naissance, +30/h bébé, +27/h enfant et +24/h adulte, plafond 100),
  **manger** en donne un peu
  (+8, sauf trop-plein qui n'en donne pas), **jouer** en consomme
  (4 à 8 par partie, sauf **Mot** et **Calcul** qui n'en consomment
  aucune) et elle baisse lentement avec le temps
  éveillé (5/h, multiplié par le stade). Aucun soin ne fait baisser
  l'énergie.
  L'**intelligence** remplace l'ancienne jauge de joie (migration
  douce : la valeur de joie existante devient sa valeur de départ,
  sans reset). Elle monte à chaque jeu : **+2 à +8** pour un jeu
  ordinaire selon le score, et beaucoup plus aux jeux sérieux
  **Calcul** et **Mot** : **+8 + score/4, plafonné à +60**, soit
  +29 à +40 pour un mot complet de 4 lettres (86 à 128 points
  selon les cœurs restants) et environ +45 pour une bonne session de
  Calcul. Au Mot, une lettre trouvée ne rapporte rien : seul le mot
  complet paie, donc un mot incomplet ne donne aucune intelligence.
  Perdre très rapidement à un jeu sérieux fait perdre
  **3 points** d'intelligence. Sans jeu sérieux, elle baisse vite,
  éveillé comme en dodo volontaire, pour arriver à zéro en une
  journée hors nuit protégée : **0/h à la naissance** (aucun jeu
  sérieux encore débloqué, Mot dès bébé et Calcul dès enfant, un
  nouveau-né n'est pas condamné), **5,5/h bébé** (80 par journée
  éveillée), **7/h enfant** (102 par journée) et **7,5/h adulte**
  (109 par journée). Le temps passé éteint en journée la fait
  baisser comme les autres jauges ; la nuit forcée protégée, non.
  À **zéro d'intelligence**, la santé baisse en plus de la jauge
  critique : au total environ **−1,7/h bébé, −2,4/h enfant,
  −3,1/h adulte** hors nuit protégée, soit une mort de santé en
  environ **4 jours bébé, 3 jours enfant, 2,2 jours adulte** depuis
  une santé pleine si aucun jeu sérieux ne remonte l'intelligence.
  **Soigner** ne peut alors pas remonter la santé au-dessus de 25 :
  impossible de contourner durablement l'absence de jeux sérieux
  en enchaînant les soins. L'intelligence ne joue pas sur le risque
  de maladie.
- **Maladies aléatoires** : à partir du stade bébé (jamais à la
  naissance, jamais deux à la fois, répit de 24 h après une
  guérison), Pico peut tomber malade au hasard. Risque de base :
  une maladie tous les 2,5 jours en moyenne au stade enfant
  (λ = 1/60 par heure), modulé par le stade (bébé ×0,7, enfant ×1,
  adulte ×1,35), la propreté basse (×1,25 sous 50, ×1,8 sous 30,
  ×2,5 sous 15), une autre jauge basse (×1,25 sous 30, ×1,6 sous
  15) et une santé déjà basse (×1,2 sous 75, ×1,5 sous 50) ;
  bien soigné (faim et énergie ≥ 60 et propreté ≥ 70), le risque est
  presque divisé par deux (×0,55). Sur l'accueil, l'animal malade
  frissonne en continu, tête basse qui oscille, gouttes de sueur,
  thermomètre et bulle à croix rouge, avec « Malade ! » /
  « Soigne-le ! » en gros ; l'écran État indique « Malade ! (X h) ».
  Pendant la maladie, la santé baisse de 2,2/h (bébé), 2,6/h
  (enfant) ou 3/h (adulte) et ne remonte plus toute seule.
  **Soigner** guérit la maladie et restaure **la santé uniquement**
  (+25, modulé par le stade : +27,5 bébé, +25 enfant, +20 adulte),
  sans toucher faim, intelligence, énergie ni propreté. Sans soin pendant
  **plus de 24 h de maladie, Pico meurt**, y compris si l'appareil
  reste éteint pendant ce temps (le temps écoulé RTC est simulé au
  rallumage, plafond 3 jours) ; les heures de nuit forcée
  (21 h 30 – 7 h) ne comptent pas dans ce délai, il est en pause
  pendant le dodo et reprend à 7 h. L'écran de mort affiche alors
  « Mort de maladie ». L'état malade, son heure de début RTC et sa
  durée sont sauvegardés en flash.
  Santé sous 50 sans maladie : « Il va mal ! » en gros sur
  l'accueil ; sous 25, « Danger ! » / « Il va mourir » clignote.
  À 0, **Pico meurt** :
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
- **Accueil épuré** : « Jour XX » (jour calendaire depuis l'éclosion) et batterie en haut,
  l'animal en grand au centre, et en bas 5 petits ronds plus ou moins
  pleins avec une icône sous chacun : cœur (santé), pomme (faim),
  petit cerveau rose en pixel art (intelligence, lisible en petit), éclair (énergie), goutte (propreté). Le stade est sur
  l'écran État ; seuls les avertissements maladie/danger s'affichent
  sous l'animal quand ils sont actifs. Un appui sur **A** affiche l'écran **État** détaillé
  (noms en gros, barres et pourcentages), un appui sur **B** (bouton du
  côté) ouvre directement le menu des soins depuis l'accueil, **PWR**
  ramène toujours à l'accueil. Un **appui long sur B** (800 ms) depuis
  l'accueil ouvre les **Paramètres**, deux réglages en cartes :
  la **luminosité** de 10 % à 100 % par pas de 10 % (défaut 30 %,
  proche de l'ancienne luminosité fixe, aperçu immédiat) et
  l'**âge de l'enfant** de 4 à 15 ans (défaut 8 ans), qui adapte la
  difficulté des jeux **Calcul** et **Mot** sans jamais être affiché
  dans les jeux. Dans les Paramètres, **appui long B** change de
  réglage, **B** court diminue, **A** augmente, **PWR** retour.
  Les deux réglages sont sauvegardés en flash par appareil.
  Aucun réglage sensible dans ce menu : ni heure, ni reset.
- **Soins** (menu **S'occuper**, gros caractères sur un seul écran) :
  Nourrir, Jouer, Laver, Dormir, Soigner, Éteindre. Pas de
  « Repartir » tant que l'animal est vivant : on ne recommence pas
  volontairement, seul un animal mort permet un nouvel œuf depuis
  l'écran d'accueil.
- **Animations de retour à l'accueil** : après chaque soin et chaque
  jeu, retour sur la page d'accueil avec ~3,5 s d'animation bien
  visible (animal en grand qui rebondit franchement, grosses
  particules, gros libellé), interrompable par **A** ou **PWR** après
  800 ms (l'appui de validation ne la coupe pas) : nourriture tirée au hasard à chaque repas (pommes, cerises, burgers, bananes ou hot-dogs) et cœurs en mâchant pour Nourrir — ou « Trop ! -X » en rouge, cœurs brisés et animal mollasson en cas de trop-plein —, bulles et
  gouttes en se secouant pour Laver, Zzz et respiration lente pour
  Dormir, croix et cœurs verts en se redressant pour Soigner (« Guéri ! » si une maladie vient d'être soignée, « Mieux ! » sinon), sauts,
  cerveaux et gouttes de sueur après un jeu réussi, tête basse et
  larmes après une défaite rapide.
- **Vrai sommeil** : Dormir ne donne plus un bonus instantané. Après
  l'animation, l'animal reste endormi sur l'écran dodo (« Dodo... »,
  Zzz, aide « Touche : reveil ») jusqu'à un appui sur n'importe quelle
  touche (**A**, **B** ou **PWR** court), qui le réveille sans
  déclencher d'autre action. Pendant le sommeil, la jauge énergie
  remonte progressivement (base +30/h modulée par le stade, de
  +33/h à la naissance à +24/h adulte), faim et propreté baissent
  beaucoup plus lentement
  qu'éveillé, et l'intelligence baisse au même rythme qu'éveillé
  sans jeu sérieux. L'écran s'éteint après 30 s comme d'habitude ; l'appui
  qui rallume l'écran réveille aussi l'animal. L'état endormi est
  sauvegardé en flash : éteint endormi, il se rallume endormi, avec
  l'énergie remontée pendant l'absence.
- **Batterie** affichée en permanence en haut de l'écran, avec un éclair
  pendant la charge USB. Le pourcentage est stabilisé (tension filtrée
  par moyenne glissante, hystérésis, un point à la fois toutes les
  5 s au plus, 10 s en charge) : il ne clignote plus entre deux
  valeurs voisines, monte lentement en charge et ne remonte pas en
  décharge.
- **Sauvegarde** dans la mémoire flash : âge, stade, jauges, état
  endormi, maladie en cours (début RTC et durée), dates réelles
  d'éclosion et de décès et scores sont conservés même batterie vide. Sauvegarde à
  chaque action, chaque minute, avant extinction, quand la batterie
  devient faible et dès que l'appui long **PWR** est détecté, avant
  la coupure matérielle. Chaque sauvegarde note l'heure de l'horloge
  RTC (BM8563).
- **Temps passé éteint** : au rallumage, le temps écoulé depuis la
  dernière sauvegarde est simulé par pas de 1 minute, plafonné à
  3 jours : l'animal vieillit et peut changer de stade pendant
  l'absence, ses jauges baissent (ou l'énergie remonte s'il dormait,
  avec la faim qui baisse lentement), sa santé suit, et une longue
  absence peut le tuer — on retrouve alors l'écran de mort au
  rallumage, l'âge figé au moment du décès. Exemple, nouveau-né
  éveillé jauges à 80/80/90/90 : après 8 h éteint, faim 46, intelligence 80,
  énergie 62, propreté 73 ; après 24 h, il devient bébé, faim 0,
  énergie 6, santé 97 ; après 3 jours, enfant, jauges à 0, santé 6.
  Endormi, les mêmes 8 h donnent faim 68, intelligence 80, énergie pleine,
  propreté 86. Limite : si la batterie tombe complètement à plat au
  point que le RTC perde l'heure, le temps écoulé est ignoré plutôt
  qu'inventé — l'animal est retrouvé tel qu'à la dernière sauvegarde,
  sans vieillissement ni baisse de jauges pour cette période, et
  l'écran de réglage de l'heure et de la date réapparaît au démarrage. Les heures
  de nuit forcée (21 h 30 – 7 h) traversées éteint sont protégées
  comme en direct : l'énergie y remonte, mais faim, intelligence, propreté et
  santé ne baissent pas, aucune maladie ne commence et le délai de
  maladie est en pause ; l'âge et le Jour avancent normalement.
- **Éteindre** depuis le menu : écran « À bientôt ! », puis extinction
  complète. Rallumage par appui long sur le bouton latéral d'alimentation (**PWR**).
- L'écran s'éteint tout seul après 30 s d'inactivité ; n'importe quel bouton
  le réveille. La vie continue écran éteint : âge, jauges et énergie
  évoluent en temps réel.

## Mini-jeux (remontent l'intelligence)

Depuis l'écran principal : **B** (menu) → **Jouer**, puis **A** pour lancer.
Le menu ne montre que les jeux déjà débloqués : 4 au stade naissance,
6 au stade bébé (Tetris et Mot apparaissent), 8 au stade enfant
(Flappy et Calcul apparaissent), 9 à l'âge adulte (Missiles
apparaît). Aucun cadenas ni mention des jeux à venir :

1. **Course** : Pico court et saute par-dessus les cactus, de profil
   tourné vers la droite (le sens de la course), jambes qui s'agitent
   en alternant deux poses au rythme de la vitesse, pour les 10
   créatures aux stades bébé, enfant et adulte ; dans l'œuf (naissance),
   il garde son sprite de face sans jambes, mais s'écrase franchement
   quand on se baisse. **A** sauter,
   **B** maintenu se baisser (chute rapide en l'air), rappel
   « A saut B baisse » en bas de l'écran. Le saut est volontairement
   bas : impossible de passer par-dessus les corbeaux, il faut se baisser.
   Meilleur score sauvegardé. La difficulté monte par paliers de 50 points
   (8 niveaux) : vitesse 70 → 166 px/s, cactus plus grands et plus souvent
   doubles, corbeaux à hauteur de tête dès 100 points, obstacles à
   intervalles très irréguliers mais toujours franchissables.
   Un bref « Plus vite ! » signale chaque palier.
2. **Pommes** : incliner l'appareil pour attraper les pommes qui tombent
   (30 s). **A**/**B** déplacent aussi Pico.
3. **Flappy** (remplace Souffle, **débloqué au stade enfant** : avant,
   il n'apparaît pas dans le menu) : écran de départ avec la bestiole
   en vol stationnaire, le premier tuyau visible mais immobile et un
   **compte à rebours 3, 2, 1** en très gros avant le départ (**A**
   est ignoré pendant le compte à rebours, **PWR** sort ; au départ,
   une petite impulsion automatique évite de tomber d'un coup).
   Ensuite **A** pour battre des ailes entre des tuyaux verts
   haut/bas, score = tuyaux passés, meilleur score sauvegardé.
   Sprite de profil de l'espèce et du stade courants, réduit
   (24 à 30 px de haut selon la posture, hitbox indulgente 20×16),
   aile qui bat à chaque appui, posture étirée en montée et écrasée
   en chute. Difficulté par paliers de 5 tuyaux (8 niveaux) : vitesse
   50 → 98 px/s, passage 66 → 46 px, centres de passage qui sautent
   de plus en plus loin, jusqu'à l'inévitable. Toucher un tuyau, le sol
   ou le plafond = perdu.
4. **Étoiles** : incliner l'appareil pour guider Pico vers les étoiles,
   10 à attraper en 30 s, en évitant les bombes qui apparaissent loin
   du joueur pour 2 à 3 s : en toucher une, c'est perdu.
5. **Sauts** (vertical, type Doodle Jump) : Pico rebondit tout seul de
   plateforme en plateforme, on penche l'appareil pour viser celle du
   dessus, aucun bouton. Score = hauteur atteinte, meilleur score
   sauvegardé. La difficulté monte sans plafond confortable : écart des
   plateformes de plus en plus grand, plateformes plus courtes, mobiles
   (bleues) puis cassantes (jaunes/orange, elles cèdent sans rebond) de
   plus en plus fréquentes, jusqu'à des sauts limites qui finissent par
   faire chuter. Chute sous l'écran = perdu. Une cassante n'apparaît
   jamais deux fois de suite : elle est toujours isolée entre plateformes
   solides, presque au-dessus de celle du dessous, qui est élargie et
   porte obligatoirement un **ressort** rouge large et réutilisable,
   bien visible sous le bloc orange. Atterrir n'importe où sur cette
   plateforme déclenche le ressort, les écarts autour de la cassante
   sont plafonnés, et tant que Pico n'a pas atterri au-dessus de
   l'orange, la caméra peut redescendre jusqu'au ressort : impossible
   d'être bloqué par une cassante, retomber retrouve toujours le
   ressort. Certaines autres
   plateformes portent aussi un ressort : atterrir dessus envoie Pico
   très haut. D'autres
   portent une **crotte** brune, de plus en plus fréquente quand le
   score monte : atterrir dessus fait glisser Pico sur le côté pendant
   un instant, au risque de rater la plateforme suivante.
6. **Tetris** (vertical, **débloqué au stade bébé** : avant, il
   n'apparaît pas dans le menu) : grille 10×20 en pleine largeur,
   score seul en très gros dans la bande du haut avec la pièce
   suivante, rien d'autre à l'écran (ni lignes, ni niveau, ni aides
   permanentes ; les contrôles s'affichent brièvement au lancement).
   Sans inclinaison (incontrôlable au test) et sans déplacement
   au bouton PWR (peu jouable au test) : **B** seul déplace la
   pièce, une colonne à droite dès l'appui (maintenu : répétition) ;
   pièce collée au bord droit, **B** la transfère complète, collée
   au bord gauche à la même hauteur, jamais de demi-pièce, transfert
   refusé si la pile occupe la destination. **A** pour la tourner,
   **secouer franchement le stick** (accélération > 2,2 g) déclenche
   la chute rapide de la pièce en cours, sans verrouillage instantané
   et sans enchaîner sur la pièce suivante. **PWR** appui court pour
   sortir du jeu, comme les autres jeux. Fantôme d'atterrissage affiché. Les 7 pièces classiques
   en couleurs vives, tirées par sac de 7. Vitesse de chute
   croissante tous les 10 lignes, score bonifié pour les lignes
   multiples (100/300/500/800 × niveau), meilleur score sauvegardé.
7. **Mot** (Mot mystère, paysage, **débloqué au stade bébé** : avant,
   il n'apparaît pas dans le menu) : mot à trous en très gros sur
   toute la largeur, boutons uniquement, sans inclinaison : **B**
   appui court = lettre suivante, **B** maintenu = défilement
   rapide, **A** appui court = proposer la lettre, **A** maintenu
   = reculer d'une lettre (lettres déjà essayées sautées),
   8 erreurs en cœurs par mot, lettres fausses déjà essayées
   affichées. **Aucun point pour une lettre trouvée** : les points
   ne tombent qu'au **mot complet**, affichés en gros (« Bravo !
   +128 »), selon le barème **20 points par lettre + 15 points par
   tranche de difficulté** (4–6 ans +0, 7–8 ans +15, 9–12 ans +30,
   13–15 ans +45) **+ 6 points par cœur restant**. Par exemple un
   mot de 4 lettres sans erreur chez les 4–6 ans rapporte 128
   points, un mot de 8 lettres sans erreur chez les 13–15 ans 253
   points. Mots complets enchaînés, score cumulé ; mot perdu =
   **zéro point pour ce mot** (« Perdu ! +0 »), score des mots
   complets précédents conservé, mot révélé puis fin de partie.
   Niveau selon l'âge réglé dans les
   Paramètres : 4–6 ans mots concrets de 3–4 lettres, 7–8 ans
   4–5 lettres, 9–12 ans 6–8 lettres, 13–15 ans vocabulaire
   plus riche et moins concret en 7–8 lettres, sans accents, tirage
   sans répétition immédiate. Meilleur score sauvegardé.
8. **Calcul** (Calcul éclair, vertical, **débloqué au stade enfant** :
   avant, il n'apparaît pas dans le menu) : opération en très gros,
   quatre réponses, on penche à gauche ou à droite pour choisir
   (**B** en secours), **A** pour valider, barre de temps qui se
   resserre à chaque bonne réponse. Trois erreurs (mauvaise réponse
   ou temps écoulé) terminent la partie. Niveau selon l'âge réglé
   dans les Paramètres : 4–6 ans additions jusqu'à 10 ; 7–8 ans
   additions et soustractions jusqu'à 100 et début des tables ;
   9–12 ans multiplications, divisions exactes et opérations
   plus corsées ; 13–15 ans multiplications à deux chiffres par
   un chiffre, grandes divisions exactes, additions et
   soustractions jusqu'à 1000, carrés simples, pourcentages de
   nombres ronds et opérations en deux étapes, avec un temps
   de réponse plus généreux. Trois réponses fausses plausibles et distinctes, jamais
   négatives, avec des écarts adaptés à la tranche d’âge. La
   bonne réponse est placée au hasard parmi les quatre, et la
   sélection initiale tombe toujours sur une mauvaise réponse. Meilleur score sauvegardé.
9. **Missiles** (vertical, type Space Invaders, **débloqué à l'âge
   adulte** : avant, il n'apparaît pas dans le menu) : petit vaisseau
   conceptuel en bas de l'écran (soucoupe aux couleurs de l'espèce,
   pas l'animal en entier), tir automatique, on penche l'appareil à
   gauche ou à droite pour se placer, aucun bouton. Des aliens petits
   descendent en formation en zigzaguant, vague après vague de plus en
   plus vite et de plus en plus bas ; dès la vague 2 ils tirent en
   retour, dès la vague 3 des rouges demandent deux impacts. On démarre
   avec **3 vies en cœurs** (plafond 5) : un alien qui franchit la ligne
   de défense du bas, touche le vaisseau, ou un tir ennemi qui touche
   enlève une vie ; zéro vie = partie terminée. De temps en temps, un
   **cœur bonus** tombe lentement du haut : l'attraper avec le vaisseau
   redonne une vie. Score = aliens dégommés et vagues nettoyées,
   meilleur score sauvegardé.

Jouer demande un effort : à la fin de chaque partie, l'**énergie baisse
de 4 à 8**, la **propreté de 4 à 8** et la **faim de 5 à 10**, selon
la durée et le score de la partie. Exception : les jeux sérieux
(**Mot mystère** et **Calcul éclair**), ceux qui font beaucoup monter
l'intelligence, **ne consomment aucune énergie**, quelle que soit la
durée, le score ou la sortie PWR ; faim et propreté y baissent comme
dans les autres jeux. Sortir par PWR avant 5 s ne coûte
rien, après ce délai le coût est divisé par deux. Les baisses et le
gain ou la perte d'intelligence sont affichés en icônes (éclair,
pomme, cerveau, goutte) dans l'animation de retour à l'accueil,
sous le score ; un coût nul n'est pas affiché.

Perdre très tôt : crash avant 30 points à la course, chute avant
30 points aux Sauts, bombe aux étoiles, 3 pommes ou moins
attrapées, moins de 3 tuyaux passés à Flappy, moins de 50 points
aux Missiles, partie de Tetris terminée sous 300 points et moins
de 2 lignes = aucun gain d'intelligence et expression triste
pendant une minute. Aux jeux sérieux, moins de 3 bonnes réponses
au Calcul ou premier mot perdu au Mot mystère = **intelligence
−3** et expression triste pendant une minute. Réussir fait monter
l'intelligence selon le score (voir Jauges et santé).

Un **appui court sur PWR** (bouton latéral d'alimentation) sort
immédiatement de n'importe quel mini-jeu et revient à l'écran
principal (la consigne « PWR sortir » est affichée en gros dans chaque jeu) ;
l'intelligence et le score acquis sont sauvegardés au passage. La fin d'un jeu
ramène à l'accueil avec l'animation d'exercice (voir plus haut) et le
score affiché.

## Commandes

Portrait :

- **A** : accueil → écran **État** détaillé, puis **A** → menu des soins / valider (l'accueil ne montre que l'animal et 5 ronds de niveau sans nom : santé, faim, intelligence, énergie, propreté) ; sur l'écran de réglage, valider les heures, les minutes, le jour, le mois puis l'année
- **B** : depuis l'accueil, appui court = menu des soins direct (Nourrir, Jouer, …), appui long (800 ms) = **Paramètres** (luminosité et âge de l'enfant ; dans les Paramètres, appui long **B** change de réglage, **B** court diminue, **A** augmente, sauvegardés en flash) ; dans les menus, élément suivant (les jeux passent par **Menu → Jouer**, pas d'accès direct depuis l'accueil) ; sur l'écran de réglage de l'heure/date (premier démarrage, RTC perdu ou update de reset uniquement), ajouter 1 (maintenu : défilement). Depuis l'écran **État**, **B** ne fait rien : aucun re-réglage de l'horloge depuis l'interface
- **PWR** (bouton latéral d'alimentation) : appui court = retour (sur l'écran de réglage de l'heure/date : retirer 1) ; appui long = allumer/éteindre l'appareil. La nuit (21 h 30 – 7 h), aucun bouton ne déclenche d'action : un appui rallume seulement l'écran quelques secondes

Paysage (mini-jeux) : **A** action, **B** secondaire, **PWR** appui court = sortir vers l'écran principal. **Sauts** et **Missiles** se jouent en portrait, uniquement en penchant l'appareil ; **Tetris** aussi en portrait : **B** seul déplace à droite (maintenu : répétition, au bord droit la pièce complète réapparaît à gauche), **A** tourner, secouer le stick = chute rapide, **PWR** court sortir. **Calcul** en portrait, inclinaison pour choisir la réponse, **A** valider. **Mot** en paysage, boutons uniquement : **B** court lettre suivante, **B** maintenu défilement rapide, **A** court proposer, **A** maintenu reculer. **PWR** appui court = sortir.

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

Les sprites de profil de la course (`src/run_sprites.h`, 2 poses par
stade, indices dans la même palette) viennent de planches de profil
fond noir (3 espèces × bébé/enfant/adulte × 2 poses ; rose : enfant et
adulte × course A/B, saut, baissé) :

```sh
python3 tools/make_run_sprites.py <profil-renard-lapin-chat.webp> \
    <profil-ours-panda-cochon.webp> <profil-souris-pingouin-chien.webp> \
    <profil-rose.webp>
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
