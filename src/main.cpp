// Pico - vrai Tamagotchi pour M5StickC Plus2.
// 10 creatures au choix (monstre rose + 9 animaux), 4 stades :
// naissance, bebe, enfant, adulte. Textes en grandes polices (Font2/Font4).
// Portrait 135x240 pour la vie quotidienne et le jeu Sauts,
// paysage 240x135 pour les autres jeux.
// Boutons portrait : A menu/valider, B suivant (menus),
//   PWR (bouton lateral d'alimentation) appui court = retour.
// Boutons paysage  : A action, B secondaire, PWR appui court = sortir.
// Sur M5StickC Plus2, M5Unified ne mappe que BtnA, BtnB et BtnPWR
// (pas de BtnC physique) ; BtnPWR passe par le PMIC AXP192 et ne se
// lit qu'en wasClicked() (appui court relache) / wasHold() (appui
// long, extinction materielle) : wasPressed() n'y est jamais vrai.

#include <M5Unified.h>
#include <Preferences.h>
#include <algorithm>
#include <cmath>
#include <vector>

#include "sprites.h"
#include "run_sprites.h"
#include "names.h"

namespace {

M5Canvas canvas(&M5.Display);
Preferences prefs;

uint16_t C_BLACK, C_WHITE, C_DIM, C_PINK, C_MINT, C_AMBER, C_RED, C_BLUE;

enum class Screen { ClockSetup, Egg, Hatch, Home, Sleep, Night, Stats, Menu, Settings, HomeAnim, ConfirmReset, GameSelect, Game, Bye };
enum class GameId { Run, Apples, Flappy, Stars, Jump, Missiles, Tetris, Calcul, Word };
enum class Mood { Happy, Sad, Tired, Sick };

const char* kSpeciesNames[kSpeciesCount] = {
    "Rose", "Renard", "Lapin", "Chat", "Ours",
    "Panda", "Cochon", "Souris", "Pingouin", "Chien"};

struct Pet {
    bool hatched = false;
    bool chosen = false;     // espece choisie (ecran de choix passe)
    bool dead = false;       // mort definitive, sauvegardee en flash
    bool sleeping = false;   // vrai etat de sommeil, sauvegarde en flash
    int species = 0;         // 0 = monstre rose, 1..9 = animaux
    int nameIdx = -1;        // prenom tire a l'eclosion, pour la vie
    uint32_t ageSec = 0;
    float hunger = 80, intel = 80, energy = 90, clean = 90;
    float health = 100;      // sante affichee, mort a 0
    bool sick = false;       // maladie aleatoire en cours
    float sickSec = 0;       // duree de maladie cumulee (mort a 24 h)
    uint32_t sickSinceRtc = 0;  // epoch RTC du debut, 0 si inconnu
    float sickCooldownSec = 0;  // repit apres guerison (24 h)
    bool deadBySickness = false;  // cause affichee sur l'ecran de mort
    uint32_t care = 0;       // actions de soin (accelerent l'evolution)
    int hiRun = 0;
    int hiJump = 0;
    int hiFlappy = 0;  // remplace Souffle (qui n'avait pas de record)
    int hiMissiles = 0;  // jeu de missiles vertical
    int hiTetris = 0;    // Tetris, debloque au stade bebe
    int hiCalcul = 0;    // Calcul eclair, debloque au stade enfant
    int hiWord = 0;      // Mot mystere, debloque au stade bebe
    uint32_t birthRtc = 0;   // epoch RTC reel de l'eclosion, 0 si inconnu
    uint32_t deathRtc = 0;   // epoch RTC du deces, fige le Jour affiche
    uint32_t lastRtc = 0;    // epoch RTC a la derniere sauvegarde
};

Pet pet;
Screen screen = Screen::Home;
uint32_t lastFrameMs = 0, lastActivityMs = 0, lastSaveMs = 0, screenSinceMs = 0;
bool displayAsleep = false;
bool lowBattSaved = false;
// Batterie stabilisee (retour de Juju : le pourcentage clignotait
// entre deux valeurs voisines). Le niveau brut de M5Unified est
// deduit de la tension (1 % = 8 mV) : le bruit de charge suffit a
// faire osciller l'affichage. On filtre donc la tension, et
// l'affichage ne bouge que d'un point a la fois, sur variation
// franche et durable (voir updateBattery).
float battFilteredMv = -1;      // tension filtree (moyenne glissante)
int battDisplayed = -1;         // pourcentage affiche, stabilise
bool battCharging = false;      // etat de charge stabilise (eclair)
uint32_t battLastSampleMs = 0;
uint32_t battLastChangeMs = 0;  // dernier changement d'affichage
int battCandidate = -1;         // prochain niveau vise, en observation
uint32_t battCandidateSinceMs = 0;
bool battChargeCandidate = false;
int battChargeVotes = 0;        // lectures consecutives du candidat
int menuIndex = 0, gameIndex = 0;
// Parametres (demandes de Juju le 24/12/2026) : luminosite, pour
// menager une batterie fatiguee, et age de l'enfant, qui adapte la
// difficulte des jeux Calcul et Mot mystere (jamais affiche dans
// les jeux). Accessible depuis l'accueil par appui long sur B (le
// bouton du cote, pas PWR) ; dans les parametres, appui long B
// change de parametre, B court diminue, A augmente. Aucun reglage
// sensible ici : ni heure, ni reset.
constexpr int kBrightnessMin = 10;
constexpr int kBrightnessMax = 100;
constexpr int kBrightnessStep = 10;
constexpr int kBrightnessDefault = 30;  // proche des 80/255 d'avant
int brightnessPct = kBrightnessDefault;
constexpr int kChildAgeMin = 4;
constexpr int kChildAgeMax = 15;
constexpr int kChildAgeDefault = 8;
int childAge = kChildAgeDefault;
int settingsIndex = 0;  // 0 luminosite, 1 age de l'enfant
bool homeBPressArmed = false;  // appui B commence sur l'accueil
bool settingsBArmed = false;   // appui B commence dans les parametres
bool settingsBLongDone = false;  // appui long deja consomme (choix)
int normalizeBrightness(int pct) {
    pct = std::max(kBrightnessMin, std::min(kBrightnessMax, pct));
    return (pct + kBrightnessStep / 2) / kBrightnessStep * kBrightnessStep;
}
void applyBrightness() {
    brightnessPct = normalizeBrightness(brightnessPct);
    M5.Display.setBrightness(brightnessPct * 255 / 100);
}
int careKind = 0;  // 0 nourrir 1 laver 2 dormir 3 soigner
int animKind = 0;  // 0..3 soins, 4 exercice reussi, 5 exercice rate
int foodKind = 0;  // nourrissage : 0 pomme, 1 cerises, 2 burger,
                   // 3 banane, 4 hot-dog (tire a chaque repas)
bool overfedAnim = false;  // dernier repas donne alors qu'il etait plein
bool curedAnim = false;    // dernier soin a gueri une maladie
bool illnessStateDirty = false;  // debut de maladie/mort a sauvegarder vite
int overfeedPenalty = 0;   // perte de sante affichee (arrondie)
GameId gameId = GameId::Run;
int gameScore = 0;
bool gameLost = false;  // defaite tres rapide
uint32_t sadUntilMs = 0;  // expression triste apres une defaite
uint32_t gameStartMs = 0;
int lastEnergyCost = 0, lastCleanCost = 0, lastHungerCost = 0;  // cout du dernier jeu
int lastIntelDelta = 0;  // gain/perte d'intelligence du dernier jeu
float secondAccum = 0;
// Horaire (demande de Juju) : nuit forcee de 21 h 30 a 7 h, aucune
// action possible, et comptage des jours sur les dates reelles. La
// date et l'heure viennent du RTC BM8563, reglees au premier
// demarrage puis seulement si le RTC a perdu l'heure (batterie
// completement vide). AUCUN re-reglage depuis l'interface normale
// (supprime le 23/12/2026 : l'heure avait ete dereglee a minuit
// depuis l'ecran Etat, appareil bloque en nuit forcee).
bool clockConfigured = false;  // heure deja reglee une fois, en flash
bool dateConfigured = false;   // date reelle deja reglee, en flash
// Update classique (demande de Juju le 23/12/2026) : ce build ne
// force l'ecran de setup sur AUCUN appareil, meme si le marqueur de
// setup force n'y a jamais ete valide. La valeur exigee est donc 0 :
// clockSetupPending() est toujours faux. Le setup ne reapparait
// qu'au premier demarrage (heure/date jamais reglees) ou si le RTC
// est invalide/perdu. Ne relever cette constante que pour un build
// de reset d'horloge volontaire et ponctuel.
constexpr int kRequiredClockSetupVersion = 0;
int clockSetupVersion = 0;  // version de setup validee, en flash
bool clockSetupPending() {
    return clockSetupVersion < kRequiredClockSetupVersion;
}
bool clockValid = false;
int clockYear = 2026, clockMonth = 1, clockDay = 1;
int clockHour = 12, clockMinute = 0, clockSecond = 0;
uint32_t clockEpoch = 0;  // epoch RTC courant, 0 si invalide
uint32_t lastClockCheckMs = 0;
int invalidClockReads = 0;
bool nightForced = false;
int setupHour = 12, setupMinute = 0;
int setupDay = 1, setupMonth = 1, setupYear = 2026;
int setupField = 0;  // 0 heures, 1 minutes, 2 jour, 3 mois, 4 annee
bool setupRtcError = false;
uint32_t setupHoldStartMs = 0, setupLastRepeatMs = 0;

void beep(int freq, int ms) { M5.Speaker.tone(freq, ms); }

// Appui court sur le bouton lateral d'alimentation (PWR) : retour/sortie.
// L'appui long reste l'extinction materielle geree par le PMIC.
bool exitClicked() { return M5.BtnPWR.wasClicked(); }
float clampGauge(float v) { return std::max(0.0f, std::min(100.0f, v)); }

int stage() {
    // Croissance : naissance le 1er jour (< 24 h), bebe 24-48 h,
    // enfant des 48 h, adulte des 4 jours. Les soins accelerent
    // l'evolution de 30 min par soin. Plafond d'avance : 12 h pour
    // les passages naissance->bebe et bebe->enfant, 24 h pour le
    // passage enfant->adulte (demandes de Juju le 24/12/2026), donc
    // un animal tres soigne peut etre adulte des 3 jours d'age reel
    // sans que les stades precedents soient acceleres au-dela de 12 h.
    uint32_t bonus = pet.care * 1800;
    uint32_t eff12 = pet.ageSec + std::min<uint32_t>(bonus, 12 * 3600);
    if (eff12 < 24 * 3600) return 0;
    if (eff12 < 2 * 24 * 3600) return 1;
    uint32_t eff24 = pet.ageSec + std::min<uint32_t>(bonus, 24 * 3600);
    if (eff24 < 4 * 24 * 3600) return 2;
    return 3;
}

// Difficulte croissante : plus Pico grandit, plus ses besoins baissent
// vite, plus la negligence abime sa sante, moins les soins sont efficaces.
constexpr float kDecayMult[4] = {0.7f, 1.0f, 1.4f, 1.9f};
constexpr float kHealthMult[4] = {0.6f, 1.0f, 1.6f, 2.2f};
constexpr float kCareMult[4] = {1.1f, 1.0f, 0.9f, 0.8f};
// Recuperation d'energie pendant le sommeil, volontaire comme nuit
// forcee (demande de Juju le 25/12/2026 : remonter plus vite).
// Base +30/h modulee par kCareMult : naissance +33/h, bebe +30/h,
// enfant +27/h, adulte +24/h, plafond 100.
constexpr float kSleepEnergyPerHour = 30.0f;
// Intelligence (remplace la Joie, demande de Juju le 24/12/2026) :
// sans jeu serieux, elle doit tomber a zero en une journee eveillee
// (7 h -> 21 h 30 = 14,5 h). Naissance : aucune baisse, aucun jeu
// serieux n'est encore debloque (Mot des bebe, Calcul des enfant),
// un nouveau-ne ne doit pas etre condamne. Bebe 5,5/h = 80/jour,
// enfant 7/h = 102/jour, adulte 7,5/h = 109/jour. La baisse vaut
// eveille comme en dodo volontaire (sinon dormir toute la journee
// contournerait la regle), mais jamais pendant la nuit protegee.
// A zero d'intelligence, perte de sante supplementaire par heure
// eveillee ci-dessous, en plus de la jauge critique (< 10).
constexpr float kIntelDecay[4] = {0.0f, 5.5f, 7.0f, 7.5f};
constexpr float kIntelZeroHealth[4] = {0.0f, 1.2f, 1.6f, 2.0f};

uint32_t rtcEpoch();  // defini plus bas, utilise au debut d'une maladie
bool isNightMinutes(int minutesOfDay) {
    // Nuit forcee : 21 h 30 inclus a 7 h 00 exclue.
    return minutesOfDay >= 21 * 60 + 30 || minutesOfDay < 7 * 60;
}
bool isNightEpoch(uint32_t epoch) {
    return isNightMinutes(static_cast<int>((epoch % 86400) / 60));
}

Mood mood() {
    float worst = std::min(pet.hunger,
                           std::min(pet.energy, pet.clean));
    if (pet.sick || pet.health < 50 || worst < 15) return Mood::Sick;
    if (pet.energy < 30) return Mood::Tired;
    // Intelligence tres basse : expression triste, sans en faire une
    // maladie. Au stade naissance elle ne baisse pas (voir decay).
    if (worst < 35 || pet.intel < 15 || millis() < sadUntilMs)
        return Mood::Sad;
    return Mood::Happy;
}

void decay(float hours, bool forcedSleep = false,
           uint32_t epochAtEnd = 0) {
    if (!pet.hatched || pet.dead) return;
    int st = stage();
    float m = kDecayMult[st];
    if (forcedSleep) {
        // Nuit forcee 21 h 30 - 7 h (demande de Juju) : aucune baisse,
        // aucune mort possible pendant le dodo impose. Faim,
        // intelligence, proprete et sante sont figees, le delai de maladie de 24 h
        // et le repit apres guerison sont en pause jusqu'a 7 h, et
        // aucune nouvelle maladie ne se declenche. Seule l'energie
        // remonte, c'est un gain. L'age (hors decay) et le Jour
        // calendaire continuent normalement. Vaut aussi pour la
        // simulation du temps passe eteint qui traverse la nuit,
        // pas d'une minute avec isNightEpoch().
        pet.energy = clampGauge(pet.energy +
                                kSleepEnergyPerHour * kCareMult[st] * hours);
        return;
    }
    if (pet.sleeping) {
        // Vrai sommeil volontaire : l'energie remonte progressivement
        // (base +30/h, modulee par l'efficacite des soins du stade :
        // un adulte recupere plus lentement), les autres besoins
        // baissent beaucoup plus lentement qu'eveille.
        pet.energy = clampGauge(pet.energy +
                                kSleepEnergyPerHour * kCareMult[st] * hours);
        pet.hunger = clampGauge(pet.hunger - 6 * m * 0.35f * hours);
        pet.clean = clampGauge(pet.clean - 3 * m * 0.25f * hours);
    } else {
        pet.hunger = clampGauge(pet.hunger - 6 * m * hours);
        pet.energy = clampGauge(pet.energy - 5 * m * hours);
        pet.clean = clampGauge(pet.clean - 3 * m * hours);
    }
    // Intelligence : baisse forte sans jeu serieux, eveille comme en
    // dodo volontaire, pour arriver a zero en une journee hors nuit
    // protegee (voir kIntelDecay). Temps passe eteint en journee :
    // meme baisse, simulee par pas d'une minute au rallumage.
    pet.intel = clampGauge(pet.intel - kIntelDecay[st] * hours);
    // Maladies aleatoires (demande de Juju) : jamais a la naissance,
    // jamais deux a la fois, repit de 24 h apres une guerison.
    // Risque de base lambda = 1/60 par heure, soit une maladie tous
    // les 2,5 jours en moyenne au stade enfant avant modulateurs.
    // Stade : bebe x0,7, enfant x1, adulte x1,35. Proprete basse :
    // x1,25 sous 50, x1,8 sous 30, x2,5 sous 15. Autre jauge basse :
    // x1,25 sous 30, x1,6 sous 15. Sante deja basse : x1,2 sous 75,
    // x1,5 sous 50. Bien soigne (toutes jauges >= 60 et proprete
    // >= 70) : x0,55. Modulateur total plafonne a x6. Le tirage
    // 1-exp(-lambda*h) donne la meme probabilite par heure en direct
    // (pas d'1 s) et hors tension (pas de 10 min) : une maladie peut
    // donc commencer, puis tuer, pendant une absence.
    if (pet.sickCooldownSec > 0)
        pet.sickCooldownSec = std::max(0.0f, pet.sickCooldownSec - hours * 3600);
    if (!pet.sick && st >= 1 && pet.sickCooldownSec <= 0) {
        constexpr float kStageRisk[4] = {0.0f, 0.7f, 1.0f, 1.35f};
        float risk = kStageRisk[st];
        if (pet.clean < 15) risk *= 2.5f;
        else if (pet.clean < 30) risk *= 1.8f;
        else if (pet.clean < 50) risk *= 1.25f;
        // L'intelligence ne joue pas sur le risque de maladie : elle
        // baisse deja vite chaque jour, son danger passe par la sante
        // quand elle tombe a zero (voir plus bas).
        float worstOther = std::min(pet.hunger, pet.energy);
        if (worstOther < 15) risk *= 1.6f;
        else if (worstOther < 30) risk *= 1.25f;
        if (pet.health < 50) risk *= 1.5f;
        else if (pet.health < 75) risk *= 1.2f;
        if (pet.hunger >= 60 && pet.energy >= 60 && pet.clean >= 70)
            risk *= 0.55f;
        risk = std::min(risk, 6.0f);
        float lambda = risk / 60.0f;  // par heure
        float pSick = 1.0f - expf(-lambda * hours);
        uint32_t roll = esp_random() % 1000000;
        if (roll < static_cast<uint32_t>(pSick * 1000000.0f)) {
            pet.sick = true;
            pet.sickSec = 0;
            pet.sickSinceRtc = epochAtEnd ? epochAtEnd : rtcEpoch();
            illnessStateDirty = true;  // sauvegarde des que possible
        }
    }
    if (pet.sick) pet.sickSec += hours * 3600;

    // Sante : -0,5/h par jauge critique (< 10), multiplie par le stade
    // (adulte : jusqu'a -4,4/h si tout est critique). Malade : perte
    // supplementaire de 1,8 + 0,4 x stade par heure (bebe -2,2/h,
    // enfant -2,6/h, adulte -3/h), et aucune recuperation spontanee.
    // Recuperation +2/h quand toutes les jauges depassent 30 et qu'il
    // n'est pas malade. Intelligence a zero : perte supplementaire
    // (kIntelZeroHealth), en plus de la jauge critique, soit au total
    // environ -1,7/h bebe, -2,4/h enfant, -3,1/h adulte hors nuit
    // protegee : mort de sante en environ 4 jours bebe, 3 jours
    // enfant, 2,2 jours adulte depuis une sante pleine, si aucun jeu
    // serieux ne remonte l'intelligence. Mort a 0, et dans tous les
    // cas apres plus de 24 h de maladie sans soin.
    float vals[4] = {pet.hunger, pet.intel, pet.energy, pet.clean};
    int critical = 0;
    bool allOk = true;
    for (float v : vals) {
        if (v < 10) critical++;
        if (v <= 30) allOk = false;
    }
    if (critical > 0)
        pet.health -= 0.5f * critical * kHealthMult[st] * hours;
    if (pet.intel <= 0 && st >= 1)
        pet.health -= kIntelZeroHealth[st] * hours;
    if (pet.sick)
        pet.health -= (1.8f + 0.4f * st) * hours;
    else if (critical == 0 && allOk)
        pet.health += 2.0f * hours;
    pet.health = clampGauge(pet.health);
    if (pet.sick && pet.sickSec >= 24 * 3600) {
        pet.health = 0;
        pet.dead = true;
        pet.deathRtc = epochAtEnd ? epochAtEnd : rtcEpoch();
        pet.deadBySickness = true;
        pet.sick = false;
        pet.sleeping = false;
        illnessStateDirty = true;
    } else if (pet.health <= 0) {
        pet.dead = true;
        pet.deathRtc = epochAtEnd ? epochAtEnd : rtcEpoch();
        pet.deadBySickness = pet.sick;
        pet.sick = false;
        pet.sleeping = false;  // un mort ne dort plus
        illnessStateDirty = true;
    }
}

// --- RTC BM8563 : heure courante et epoch ---
// Validation complete : apres une batterie completement vide, le RTC
// peut repartir sur une date absurde ou lever son drapeau de tension
// basse (VL). Dans ce cas l'heure est consideree comme perdue : on
// repasse par l'ecran de reglage au demarrage, et le temps ecoule
// pendant la periode inconnue est ignore plutot qu'invente. Tant que
// la batterie n'est pas completement a plat, le BM8563 garde l'heure
// appareil eteint, donc aucun reglage n'est redemande.
int daysInMonth(int y, int m) {
    static const int kDaysInMonth[12] = {31, 28, 31, 30, 31, 30,
                                         31, 31, 30, 31, 30, 31};
    if (m < 1 || m > 12) return 31;
    return kDaysInMonth[m - 1] +
           ((m == 2 && (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)))
                ? 1
                : 0);
}

bool validRtcDateTime(const m5::rtc_datetime_t& dt) {
    int y = dt.date.year, m = dt.date.month, d = dt.date.date;
    if (y < 2024 || y > 2099 || m < 1 || m > 12 || d < 1) return false;
    return d <= daysInMonth(y, m) && dt.time.hours >= 0 &&
           dt.time.hours <= 23 &&
           dt.time.minutes >= 0 && dt.time.minutes <= 59 &&
           dt.time.seconds >= 0 && dt.time.seconds <= 59;
}

uint32_t epochFromDateTime(int y, int m, int d, int hh, int mm, int ss) {
    // jours depuis 1970 (algorithme civil)
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = y - era * 400;
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    int64_t days = era * 146097LL + doe - 719468;
    return static_cast<uint32_t>(days * 86400 + hh * 3600 + mm * 60 + ss);
}

bool readRtcDateTime(m5::rtc_datetime_t& dt) {
    return M5.Rtc.isEnabled() && !M5.Rtc.getVoltLow() &&
           M5.Rtc.getDateTime(&dt) && validRtcDateTime(dt);
}

uint32_t rtcEpoch() {
    m5::rtc_datetime_t dt;
    if (!readRtcDateTime(dt)) return 0;
    return epochFromDateTime(dt.date.year, dt.date.month, dt.date.date,
                             dt.time.hours, dt.time.minutes,
                             dt.time.seconds);
}

// Relit l'heure du RTC au plus une fois par seconde et met a jour
// l'etat de nuit forcee. Retourne true si l'heure est valide.
bool updateClockState(bool force = false) {
    uint32_t nowMs = millis();
    if (!force && lastClockCheckMs != 0 &&
        nowMs - lastClockCheckMs < 1000)
        return clockValid;
    lastClockCheckMs = nowMs;
    m5::rtc_datetime_t dt;
    if (readRtcDateTime(dt)) {
        clockValid = true;
        invalidClockReads = 0;
        clockYear = dt.date.year;
        clockMonth = dt.date.month;
        clockDay = dt.date.date;
        clockHour = dt.time.hours;
        clockMinute = dt.time.minutes;
        clockSecond = dt.time.seconds;
        clockEpoch = epochFromDateTime(clockYear, clockMonth, clockDay,
                                       clockHour, clockMinute, clockSecond);
        nightForced = isNightMinutes(clockHour * 60 + clockMinute);
    } else {
        clockValid = false;
        clockEpoch = 0;
        invalidClockReads++;
        // Sans heure fiable, pas de nuit forcee inventee : l'ecran de
        // reglage prend le relais (voir enforceSchedule). On garde
        // l'etat de nuit pendant 2 lectures ratees pour ne pas
        // clignoter sur un simple glitch I2C.
        if (invalidClockReads >= 3) nightForced = false;
    }
    return clockValid;
}

// « Jour XX » calendaire : jour 1 le jour de l'eclosion, +1 a chaque
// minuit reel. L'epoch RTC est en heure locale naive (aucun fuseau),
// donc ses frontieres de 86400 s tombent exactement a minuit. Cela
// marche appareil allume, eteint pendant un ou plusieurs minuits, et
// pendant la nuit forcee, sans compteur a incrementer. Apres la mort,
// le jour atteint est fige a la date du deces. Sans date de naissance
// connue (ancienne sauvegarde avant le premier reglage de la date),
// repli sur l'age ecoule comme avant. Les stades, eux, restent bases
// sur l'age ecoule en heures (voir stage()) : un animal eclot a 23 h
// passe donc « Jour 2 » une heure plus tard tout en restant au stade
// naissance jusqu'a ses 24 h, ce qui est le comportement voulu.
uint32_t dayCount() {
    if (pet.birthRtc > 0) {
        uint32_t end = (pet.dead && pet.deathRtc > 0)
                           ? pet.deathRtc
                           : (clockValid ? clockEpoch : pet.lastRtc);
        if (end >= pet.birthRtc)
            return end / 86400 - pet.birthRtc / 86400 + 1;
    }
    return pet.ageSec / 86400 + 1;
}

// Format de sauvegarde versionne : les nouveaux champs prennent une
// valeur par defaut a la lecture, un champ inconnu/manquant ne reset
// jamais l'animal. L'animal survit donc aux mises a jour du firmware
// (a condition de flasher le binaire update a 0x10000, pas le fusionne
// a 0x0 qui ecrase la NVS a 0x9000).
constexpr int kSaveVersion = 15;  // v15 : Intelligence remplace Joie

void save() {
    // Horodatage a chaque sauvegarde (action, minute, extinction,
    // appui long PWR) : c'est lui qui permet de simuler le temps
    // passe eteint au prochain demarrage. Si le RTC est invalide
    // (batterie vide), on garde l'ancien horodatage au lieu de
    // l'ecraser par 0 et de perdre toute reference.
    uint32_t rtc = rtcEpoch();
    // Setup force en attente : l'horloge est peut-etre dereglee, on
    // ne doit pas ecraser la derniere reference fiable avec une
    // heure fausse avant que l'utilisateur ait valide le reglage.
    if (rtc > 0 && !clockSetupPending()) pet.lastRtc = rtc;
    prefs.putInt("version", kSaveVersion);
    prefs.putBool("hatched", pet.hatched);
    prefs.putBool("chosen", pet.chosen);
    prefs.putBool("dead", pet.dead);
    prefs.putBool("sleeping", pet.sleeping);
    prefs.putInt("species", pet.species);
    prefs.putInt("name", pet.nameIdx);
    prefs.putUInt("age", pet.ageSec);
    prefs.putFloat("hunger", pet.hunger);
    prefs.putFloat("intel", pet.intel);
    prefs.putFloat("energy", pet.energy);
    prefs.putFloat("clean", pet.clean);
    prefs.putFloat("health", pet.health);
    prefs.putBool("sick", pet.sick);
    prefs.putFloat("sicksec", pet.sickSec);
    prefs.putUInt("sicksince", pet.sickSinceRtc);
    prefs.putFloat("sickcool", pet.sickCooldownSec);
    prefs.putBool("deadsick", pet.deadBySickness);
    prefs.putUInt("care", pet.care);
    prefs.putInt("hi", pet.hiRun);
    prefs.putInt("hijump", pet.hiJump);
    prefs.putInt("hiflappy", pet.hiFlappy);
    prefs.putInt("himissiles", pet.hiMissiles);
    prefs.putInt("hitetris", pet.hiTetris);
    prefs.putInt("hicalcul", pet.hiCalcul);
    prefs.putInt("himot", pet.hiWord);
    prefs.putUInt("birth", pet.birthRtc);
    prefs.putUInt("death", pet.deathRtc);
    prefs.putUInt("rtc", pet.lastRtc);
    prefs.putBool("clockset", clockConfigured);
    prefs.putBool("dateset", dateConfigured);
    prefs.putInt("setupver", clockSetupVersion);
    prefs.putInt("bright", brightnessPct);
    prefs.putInt("childage", childAge);
    lastSaveMs = millis();
}

void load() {
    // Migration douce selon la version : v1 (sans sante/mort) et toute
    // version inconnue lisent les champs connus avec defauts, sans reset.
    int version = prefs.getInt("version", 1);
    (void)version;
    pet.hatched = prefs.getBool("hatched", false);
    // Migration douce : sauvegarde d'avant les especes -> monstre rose.
    pet.chosen = prefs.getBool("chosen", pet.hatched);
    // Migration douce : sauvegarde d'avant la sante -> vivant, sante 100.
    pet.dead = prefs.getBool("dead", false);
    // Migration douce : sauvegarde d'avant le sommeil -> eveille.
    pet.sleeping = prefs.getBool("sleeping", false) && !pet.dead;
    pet.species = std::max(0, std::min(kSpeciesCount - 1, prefs.getInt("species", 0)));
    pet.ageSec = prefs.getUInt("age", 0);
    pet.hunger = clampGauge(prefs.getFloat("hunger", 80));
    // Migration douce v15 : l'ancienne valeur de Joie devient la
    // valeur d'Intelligence de depart, sans reset de l'animal.
    pet.intel = clampGauge(prefs.getFloat("intel",
                                          prefs.getFloat("joy", 80)));
    pet.energy = clampGauge(prefs.getFloat("energy", 90));
    pet.clean = clampGauge(prefs.getFloat("clean", 90));
    pet.health = clampGauge(prefs.getFloat("health", 100));
    // Migration douce : sauvegarde d'avant les maladies -> pas malade,
    // aucun repit, cause de mort inconnue.
    pet.sick = prefs.getBool("sick", false) && !pet.dead;
    pet.sickSec = std::max(0.0f, prefs.getFloat("sicksec", 0));
    pet.sickSinceRtc = prefs.getUInt("sicksince", 0);
    pet.sickCooldownSec = std::max(0.0f, prefs.getFloat("sickcool", 0));
    pet.deadBySickness = prefs.getBool("deadsick", false);
    if (pet.health <= 0) { pet.dead = true; pet.sleeping = false; pet.sick = false; }
    pet.nameIdx = prefs.getInt("name", -1);
    if (pet.hatched && (pet.nameIdx < 0 || pet.nameIdx >= kNameCount)) {
        // Migration douce : animal d'avant les prenoms -> tirage unique,
        // sauvegarde aussitot, il ne changera plus jamais.
        pet.nameIdx = static_cast<int>(esp_random() % kNameCount);
        prefs.putInt("name", pet.nameIdx);
        prefs.putInt("version", kSaveVersion);
    }
    pet.care = prefs.getUInt("care", 0);
    pet.hiRun = prefs.getInt("hi", 0);
    pet.hiJump = prefs.getInt("hijump", 0);  // defaut 0, migration douce
    // Flappy remplace Souffle : nouveau champ, defaut 0 (ou ancien
    // record souffle s'il existait), aucune sauvegarde cassee.
    pet.hiFlappy = prefs.getInt("hiflappy", prefs.getInt("hiblow", 0));
    pet.hiMissiles = prefs.getInt("himissiles", 0);  // defaut 0, migration douce
    pet.hiTetris = prefs.getInt("hitetris", 0);      // defaut 0, migration douce
    pet.hiCalcul = prefs.getInt("hicalcul", 0);      // defaut 0, migration douce
    pet.hiWord = prefs.getInt("himot", 0);           // defaut 0, migration douce
    // Migration douce : sauvegarde d'avant la date reelle -> naissance
    // inconnue pour l'instant, deduite au premier reglage de la date
    // depuis l'age deja accumule (voir applyClockSetup), sans reset.
    pet.birthRtc = prefs.getUInt("birth", 0);
    pet.deathRtc = prefs.getUInt("death", 0);
    pet.lastRtc = prefs.getUInt("rtc", 0);
    // Migration douce : sauvegarde d'avant l'horaire -> heure jamais
    // reglee, l'ecran de reglage s'affichera au premier demarrage.
    // Sauvegarde v9 (heure reglee, date fictive) -> dateConfigured
    // reste false, donc le reglage complet heure + date sera demande
    // une fois, sans toucher a l'animal.
    clockConfigured = prefs.getBool("clockset", false);
    dateConfigured = prefs.getBool("dateset", false);
    // Marqueur de setup force : ce build classique exige 0, donc
    // aucun setup force, meme si le marqueur n'a jamais ete valide
    // sur cet appareil (demande de Juju le 23/12/2026).
    clockSetupVersion = prefs.getInt("setupver", 0);
    // Migration douce : sauvegarde d'avant les parametres -> defaut
    // proche de l'ancienne luminosite fixe (80/255), aucun saut.
    brightnessPct = normalizeBrightness(
        prefs.getInt("bright", kBrightnessDefault));
    // Migration douce : sauvegarde d'avant l'age de l'enfant ->
    // defaut 8 ans, a regler dans les parametres par appareil.
    childAge = std::max(kChildAgeMin, std::min(kChildAgeMax,
                        prefs.getInt("childage", kChildAgeDefault)));
    // Temps ecoule hors tension, plafonne a 3 jours, simule par pas de
    // 1 min pour que jauges, stade et sante evoluent dans le bon ordre :
    // une longue absence peut donc tuer Pico, et l'age se fige a la mort.
    // Endormi eteint : decay() applique le sommeil (remonte, faim lente).
    // RTC invalide (0), horodatage absent ou horloge repartie en
    // arriere (now <= lastRtc) : temps ignore, aucune valeur absurde.
    uint32_t now = rtcEpoch();
    // Setup force en attente : l'horloge est peut-etre dereglee
    // (c'est la raison du reset), la periode est traitee comme
    // inconnue et ignoree, comme apres une batterie a plat. La
    // correction decale ensuite les horodatages du meme ecart.
    if (!clockSetupPending() && pet.hatched && !pet.dead &&
        now > pet.lastRtc && pet.lastRtc > 0) {
        uint32_t elapsed = std::min<uint32_t>(now - pet.lastRtc, 3 * 86400);
        uint32_t cursor = now - elapsed;
        while (elapsed > 0 && !pet.dead) {
            // Pas d'une minute : la frontiere 21 h 30 / 7 h est
            // respectee de pres, l'energie remonte pendant les
            // heures de nuit meme appareil eteint.
            uint32_t step = std::min<uint32_t>(elapsed, 60);
            pet.ageSec += step;
            decay(step / 3600.0f, isNightEpoch(cursor), cursor + step);
            cursor += step;
            elapsed -= step;
        }
    }
    // Filet de migration : date deja reglee mais naissance absente
    // (champ perdu), on la deduit de l'age accumule. Pour un animal
    // deja mort sans date de deces, deces approxime a naissance + age.
    if (!clockSetupPending() && dateConfigured && pet.hatched &&
        pet.birthRtc == 0 && now > pet.ageSec)
        pet.birthRtc = now - pet.ageSec;
    if (pet.dead && pet.deathRtc == 0 && pet.birthRtc > 0)
        pet.deathRtc = pet.birthRtc + pet.ageSec;
}

void setPortrait() {
    M5.Display.setRotation(0);
    canvas.deleteSprite();
    canvas.createSprite(135, 240);
}
void setLandscape() {
    M5.Display.setRotation(1);  // bouton A a droite
    canvas.deleteSprite();
    canvas.createSprite(240, 135);
}
void go(Screen s) { screen = s; screenSinceMs = millis(); }

// Decode un sprite indexe 8 bits vers RGB565 puis le pousse.
// IMPORTANT couleurs : M5GFX traite par defaut les donnees uint16_t comme
// du swap565_t (octets inverses). Nos valeurs sont du RGB565 normal, donc
// setSwapBytes(true) est obligatoire, sinon le rose devient vert d'eau.
// Tampon dimensionne pour le pire cas : sprite large (114x81) affiche
// en hauteur 104 sur l'accueil -> largeur 146. L'ancien tampon 114x114
// debordait pour les especes larges (cochon, souris, chien) et
// corrompait la memoire -> reset en boucle au demarrage.
uint16_t spriteBuf[160 * 114];
uint16_t toGray565(uint16_t c) {
    if (c == 0) return 0;  // transparent preserve
    int r = ((c >> 11) & 31) * 255 / 31;
    int g = ((c >> 5) & 63) * 255 / 63;
    int b = (c & 31) * 255 / 31;
    int lum = (r * 30 + g * 59 + b * 11) / 100;
    return static_cast<uint16_t>(((lum >> 3) << 11) | ((lum >> 2) << 5) |
                                  (lum >> 3));
}

void drawSprite(const SpriteDef& def, int cx, int bottomY, int bob = 0,
                int targetH = 0, bool grayscale = false, int maxW = 160,
                int stretchPct = 100) {
    int h = targetH > 0 ? targetH : def.h;
    int w = std::max(1, def.w * h / def.h * stretchPct / 100);
    // Garde-fou anti-debordement du tampon, quoi qu'il arrive.
    if (w > maxW) { h = h * maxW / w; w = maxW; }
    if (h > 114) { w = w * 114 / h; h = 114; }
    for (int y = 0; y < h; ++y) {
        int sy = y * def.h / h;
        for (int x = 0; x < w; ++x) {
            int sx = x * def.w / w;
            uint16_t c = kPalette[def.data[sy * def.w + sx]];
            spriteBuf[y * w + x] = grayscale ? toGray565(c) : c;
        }
    }
    canvas.setSwapBytes(true);
    canvas.pushImage(cx - w / 2, bottomY - h + bob, w, h, spriteBuf,
                     (uint16_t)0x0000);
    canvas.setSwapBytes(false);
}

void drawMoodBubble(int x, int y) {
    // Humeur des animaux (et du rose bebe) : bulle + icone lisible.
    Mood m = mood();
    if (m == Mood::Happy) return;
    canvas.fillCircle(x, y, 15, C_WHITE);
    canvas.fillTriangle(x - 8, y + 10, x - 2, y + 12, x - 12, y + 20, C_WHITE);
    if (m == Mood::Sick) {
        canvas.fillRect(x - 3, y - 9, 6, 18, C_RED);
        canvas.fillRect(x - 9, y - 3, 18, 6, C_RED);
    } else if (m == Mood::Tired) {
        canvas.setTextColor(C_BLUE, C_WHITE);
        canvas.setFont(&lgfx::fonts::Font4);
        canvas.setTextDatum(middle_center);
        canvas.drawString("Z", x, y + 1);
        canvas.setTextDatum(top_left);
    } else {  // triste : larme
        canvas.fillTriangle(x, y - 10, x - 6, y + 2, x + 6, y + 2, C_BLUE);
        canvas.fillCircle(x, y + 4, 6, C_BLUE);
    }
}

void drawPico(int cx, int bottomY, int bob = 0) {
    if (pet.dead) {
        drawSprite(kSpeciesSprites[pet.species][stage()], cx, bottomY, bob,
                   0, true);
        // Yeux en X
        for (int side = -1; side <= 1; side += 2) {
            int ex = cx + side * 18, ey = bottomY - 68 + bob;
            canvas.drawLine(ex - 6, ey - 6, ex + 6, ey + 6, C_WHITE);
            canvas.drawLine(ex - 6, ey + 6, ex + 6, ey - 6, C_WHITE);
            canvas.drawLine(ex - 6, ey - 5, ex + 6, ey + 7, C_WHITE);
            canvas.drawLine(ex - 6, ey + 7, ex + 6, ey - 5, C_WHITE);
        }
        return;
    }
    Mood m = mood();
    if (pet.species == 0 && stage() >= 1 && (m == Mood::Sad || m == Mood::Sick)) {
        drawSprite(kSpriteSad, cx, bottomY, bob);
    } else if (pet.species == 0 && stage() >= 1 && m == Mood::Tired) {
        drawSprite(kSpriteTired, cx, bottomY, bob);
    } else {
        drawSprite(kSpeciesSprites[pet.species][stage()], cx, bottomY, bob);
        drawMoodBubble(cx + 46, bottomY - 96);
    }
    if (m == Mood::Sick && pet.species == 0 && stage() >= 1) {
        canvas.fillRect(cx + 34, bottomY - 118, 5, 15, C_RED);
        canvas.fillRect(cx + 29, bottomY - 113, 15, 5, C_RED);
    }
}

void drawHeart(int x, int y, int r, uint16_t c) {
    canvas.fillCircle(x - r / 2, y, r / 2 + 1, c);
    canvas.fillCircle(x + r / 2, y, r / 2 + 1, c);
    canvas.fillTriangle(x - r, y + 1, x + r, y + 1, x, y + r + 3, c);
}

// Coeur brise du trop-plein : coeur rouge fendu par un zigzag noir
// double, bien visible meme en petit sur l'animal.
void drawBrokenHeart(int x, int y, int r) {
    drawHeart(x, y, r, C_RED);
    const int px[4] = {x, x - r / 4, x + r / 4, x};
    const int py[4] = {y - r / 2, y, y + r / 2, y + r + 2};
    for (int o = 0; o <= 1; ++o)
        for (int i = 0; i < 3; ++i)
            canvas.drawLine(px[i] + o, py[i], px[i + 1] + o, py[i + 1],
                            C_BLACK);
}
void drawStar(int x, int y, int r, uint16_t c) {
    // Vraie etoile a 5 branches : polygone a 10 sommets alternant rayon
    // externe et rayon interne, pointe en haut, rempli en eventail.
    float px[10], py[10];
    for (int i = 0; i < 10; ++i) {
        float rad = (i % 2 == 0) ? r : r * 0.45f;
        float a = -3.14159265f / 2 + i * 3.14159265f / 5;
        px[i] = x + rad * cos(a);
        py[i] = y + rad * sin(a);
    }
    for (int i = 0; i < 10; ++i) {
        int j = (i + 1) % 10;
        canvas.fillTriangle(x, y, static_cast<int>(px[i]), static_cast<int>(py[i]),
                            static_cast<int>(px[j]), static_cast<int>(py[j]), c);
    }
}

// Grandes polices partout : Font4 (26 px) titres, Font2 (16 px) texte.
void fontTitle() { canvas.setFont(&lgfx::fonts::Font4); canvas.setTextSize(1); }
void fontBody() { canvas.setFont(&lgfx::fonts::Font2); canvas.setTextSize(1); }

void textCenter(const char* s, int y, uint16_t color, bool title = false) {
    if (title) fontTitle(); else fontBody();
    canvas.setTextColor(color, C_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString(s, canvas.width() / 2, y);
    canvas.setTextDatum(top_left);
}

// Aide boutons en gros, une ligne : "B suivant  A ok" tient en Font2.
// Le centre vertical est parametrable pour l'accueil, ou l'aide doit
// rester separee des icones de statut juste au-dessus.
void drawHints(const char* left, const char* right, int centerY = -1) {
    fontBody();
    // Reduit la taille si les deux aides se toucheraient (ecran Etat :
    // "A menu" + "PWR ret" doivent rester separes).
    float scale = 1.0f;
    while (scale > 0.7f &&
           canvas.textWidth(left) + canvas.textWidth(right) > canvas.width() - 16) {
        scale -= 0.05f;
        canvas.setTextSize(scale);
    }
    if (centerY < 0) centerY = canvas.height() - 11;
    canvas.setTextColor(C_DIM, C_BLACK);
    canvas.setTextDatum(middle_left);
    canvas.drawString(left, 4, centerY);
    canvas.setTextDatum(middle_right);
    canvas.drawString(right, canvas.width() - 4, centerY);
    canvas.setTextDatum(top_left);
    canvas.setTextSize(1);
}

// ---------- Batterie stabilisee ----------
// Echantillonnage 1 fois par seconde (au lieu de chaque frame),
// moyenne glissante exponentielle sur la tension (alpha 0,2, soit
// une constante de temps d'environ 5 s), puis hysteresis : pour
// monter d'un point, le niveau filtre doit depasser l'affiche de
// 0,75 point (et symetriquement pour descendre), le candidat doit
// tenir 4 s, et l'affichage change au plus d'un point toutes les
// 5 s (10 s en charge, ou la montee est lente : environ 1 % par
// minute sur cette batterie de 200 mAh). Sens verrouille : en
// charge l'affichage ne descend pas, en decharge il ne remonte
// pas, sauf ecart franc d'au moins 6 points (recalibrage apres
// branchement/debranchement, ou la tension saute). L'etat de
// charge lui-meme est debounce sur 3 lectures consecutives, et
// son changement relance un temps de stabilisation avant tout
// nouveau pas. Meme conversion tension -> % que M5Unified, pour
// garder l'echelle d'avant.
void updateBattery() {
    uint32_t now = millis();
    if (battFilteredMv >= 0 && now - battLastSampleMs < 1000) return;
    battLastSampleMs = now;

    // Etat de charge debounce : 3 lectures identiques d'affilee.
    bool rawCharging = M5.Power.isCharging();
    if (battDisplayed < 0) {
        battCharging = battChargeCandidate = rawCharging;
        battChargeVotes = 3;
    } else if (rawCharging == battCharging) {
        battChargeCandidate = rawCharging;
        battChargeVotes = 0;
    } else {
        if (rawCharging != battChargeCandidate) {
            battChargeCandidate = rawCharging;
            battChargeVotes = 1;
        } else if (++battChargeVotes >= 3) {
            battCharging = rawCharging;
            battChargeVotes = 0;
            // Branchement/debranchement : la tension saute, on
            // laisse le filtre se restabiliser avant de bouger.
            battCandidate = battDisplayed;
            battCandidateSinceMs = now;
            battLastChangeMs = now;
        }
    }

    int mv = M5.Power.getBatteryVoltage();
    if (mv < 2500 || mv > 4500) return;  // lecture invalide : on garde
    if (battFilteredMv < 0) {
        battFilteredMv = mv;
        float pct = (mv - 3300) * 100.0f / 800.0f;
        battDisplayed = battCandidate =
            static_cast<int>(std::max(0.0f, std::min(100.0f, pct + 0.5f)));
        battCandidateSinceMs = battLastChangeMs = now;
        return;
    }
    battFilteredMv += 0.2f * (mv - battFilteredMv);
    float pct = (battFilteredMv - 3300) * 100.0f / 800.0f;
    pct = std::max(0.0f, std::min(100.0f, pct));

    int desired = battDisplayed;
    if (pct >= battDisplayed + 0.75f) desired = battDisplayed + 1;
    else if (pct <= battDisplayed - 0.75f) desired = battDisplayed - 1;
    // Sens verrouille, sauf ecart franc (recalibrage).
    if (battCharging && desired < battDisplayed && pct > battDisplayed - 6)
        desired = battDisplayed;
    if (!battCharging && desired > battDisplayed && pct < battDisplayed + 6)
        desired = battDisplayed;
    desired = std::max(0, std::min(100, desired));

    if (desired != battCandidate) {
        battCandidate = desired;
        battCandidateSinceMs = now;
    }
    uint32_t minInterval =
        (battCharging && desired > battDisplayed) ? 10000 : 5000;
    if (desired != battDisplayed &&
        now - battCandidateSinceMs >= 4000 &&
        now - battLastChangeMs >= minInterval) {
        battDisplayed = desired;  // un seul point a la fois
        battLastChangeMs = now;
        battCandidate = battDisplayed;
        battCandidateSinceMs = now;
    }
}

// ---------- Ecrans portrait ----------
void drawBattery() {
    int level = battDisplayed;
    bool charging = battCharging;
    fontBody();
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setTextDatum(middle_right);
    char buf[8];
    if (level >= 0) snprintf(buf, sizeof(buf), "%d%%", level);
    else snprintf(buf, sizeof(buf), "--%%");  // pas encore de lecture
    canvas.drawString(buf, 131, 10);
    canvas.setTextDatum(top_left);
    canvas.drawRoundRect(98, 20, 28, 13, 3, C_DIM);
    canvas.fillRect(127, 24, 3, 5, C_DIM);
    if (level > 0) {
        uint16_t c = level < 20 ? C_RED : C_MINT;
        canvas.fillRoundRect(100, 22, 24 * level / 100, 9, 2, c);
    }
    if (charging) {  // eclair
        canvas.fillTriangle(109, 18, 117, 18, 111, 27, C_AMBER);
        canvas.fillTriangle(117, 25, 109, 34, 112, 25, C_AMBER);
    }
}

// Petit rond d'etat, sans nom : rempli de bas en haut
// proportionnellement a la valeur, couleur selon le niveau,
// contour toujours visible meme quand il est vide.
void drawStatDot(int cx, int cy, int r, float v) {
    v = std::max(0.0f, std::min(100.0f, v));
    uint16_t c = v < 25 ? C_RED : (v < 45 ? C_AMBER : C_MINT);
    int fillTop = cy + r - static_cast<int>(2 * r * v / 100);
    for (int y = cy - r; y <= cy + r; ++y) {
        if (y < fillTop) continue;
        int dy = y - cy;
        int half = static_cast<int>(sqrtf(static_cast<float>(r * r - dy * dy)));
        canvas.drawFastHLine(cx - half, y, 2 * half + 1, c);
    }
    canvas.drawCircle(cx, cy, r, C_DIM);
    canvas.drawCircle(cx, cy, r - 1, C_DIM);
}

void drawDrop(int x, int y, int r, uint16_t c) {
    canvas.fillTriangle(x, y - r, x - r * 2 / 3, y + r / 3,
                        x + r * 2 / 3, y + r / 3, c);
    canvas.fillCircle(x, y + r / 3, r * 2 / 3, c);
}
void drawApple(int x, int y, int r) {
    canvas.fillCircle(x - r / 3, y, r * 2 / 3, C_RED);
    canvas.fillCircle(x + r / 3, y, r * 2 / 3, C_RED);
    canvas.fillCircle(x, y + r / 3, r * 2 / 3, C_RED);
    canvas.fillCircle(x - r / 3, y - r / 3, std::max(2, r / 4), C_WHITE);
    // Tige et feuille contenues dans le rayon : l'icone de statut ne
    // doit pas remonter jusqu'au rond de niveau au-dessus d'elle.
    canvas.drawLine(x, y - r + 2, x + r / 3, y - r - 1, C_MINT);
    canvas.fillEllipse(x + r / 2, y - r, r / 2, r / 4, C_MINT);
}

// Nourritures de l'animation de nourrissage, dessinees en code avec
// des formes simples et des couleurs franches pour rester lisibles
// entre 10 et 17 px de rayon sur le petit ecran.
void drawCherries(int x, int y, int r) {
    int joinX = x + r / 3, joinY = y - r;
    // Tiges doublees : un trait d'un pixel disparaitrait presque.
    for (int o = 0; o <= 1; ++o) {
        canvas.drawLine(x - r / 2 + o, y, joinX + o, joinY, C_MINT);
        canvas.drawLine(x + r / 2 + o, y + r / 3, joinX + o, joinY, C_MINT);
    }
    canvas.fillEllipse(joinX + r / 3, joinY, r / 2, r / 4, C_MINT);
    canvas.fillCircle(x - r / 2, y + r / 4, r / 2, C_RED);
    canvas.fillCircle(x + r / 2, y + r / 2, r / 2, C_RED);
    canvas.fillCircle(x - r / 2 - r / 6, y + r / 8, std::max(2, r / 6),
                      C_WHITE);
    canvas.fillCircle(x + r / 2 - r / 6, y + r / 3, std::max(2, r / 6),
                      C_WHITE);
}

void drawBurger(int x, int y, int r) {
    uint16_t bun = canvas.color565(245, 170, 75);
    uint16_t patty = canvas.color565(130, 72, 38);
    uint16_t cheese = canvas.color565(255, 205, 55);
    // Pain du bas, steak, fromage, salade puis pain du haut.
    canvas.fillEllipse(x, y + r * 2 / 3, r, std::max(3, r / 3), bun);
    canvas.fillRoundRect(x - r, y + r / 5, 2 * r, std::max(4, r / 2),
                         std::max(2, r / 5), patty);
    canvas.fillTriangle(x - r, y + r / 6, x + r, y + r / 6, x,
                        y + r * 2 / 3, cheese);
    canvas.fillRoundRect(x - r, y - r / 5, 2 * r, std::max(3, r / 3),
                         std::max(2, r / 6), C_MINT);
    canvas.fillEllipse(x, y - r / 3, r, std::max(4, r * 2 / 3), bun);
    // Graines de sesame.
    canvas.fillEllipse(x - r / 2, y - r * 2 / 3, 2, 1, C_WHITE);
    canvas.fillEllipse(x, y - r * 5 / 6, 2, 1, C_WHITE);
    canvas.fillEllipse(x + r / 2, y - r * 2 / 3, 2, 1, C_WHITE);
}

void drawBanana(int x, int y, int r) {
    uint16_t peel = canvas.color565(255, 215, 55);
    uint16_t shade = canvas.color565(235, 175, 35);
    uint16_t stem = canvas.color565(120, 80, 35);
    // Croissant epais : disques jaunes le long d'un arc en sourire,
    // plus fins aux extremites. Pas de disque noir pour creuser le
    // centre, sinon il masquerait l'animal derriere.
    for (int i = 0; i <= 12; ++i) {
        float a = 3.14159f * (1.0f - i / 12.0f);
        int cx = x + static_cast<int>(cosf(a) * r * 0.78f);
        int cy = y - r / 3 + static_cast<int>(sinf(a) * r * 0.72f);
        float taper = 1.0f - fabsf(i - 6) / 18.0f;
        int cr = std::max(3, static_cast<int>(r * 0.34f * taper));
        canvas.fillCircle(cx, cy, cr, peel);
    }
    // Reflet pale sur le bord interieur et petit bout de tige.
    for (int i = 2; i <= 10; i += 2) {
        float a = 3.14159f * (1.0f - i / 12.0f);
        int cx = x + static_cast<int>(cosf(a) * r * 0.62f);
        int cy = y - r / 3 + static_cast<int>(sinf(a) * r * 0.58f);
        canvas.fillCircle(cx, cy, std::max(1, r / 8), shade);
    }
    canvas.fillRoundRect(x + r * 3 / 4, y - r * 2 / 3,
                         std::max(3, r / 4), std::max(4, r / 3), 1, stem);
}

void drawHotDog(int x, int y, int r) {
    uint16_t bun = canvas.color565(245, 180, 85);
    uint16_t sausage = canvas.color565(190, 65, 45);
    // Pain allonge, saucisse qui depasse aux deux bouts, moutarde
    // en zigzag bien visible.
    canvas.fillEllipse(x, y, r + r / 5, std::max(4, r * 3 / 5), bun);
    canvas.fillRoundRect(x - r, y - r / 3, 2 * r, std::max(4, r * 2 / 3),
                         std::max(2, r / 3), sausage);
    canvas.fillEllipse(x, y + r / 3, r, std::max(3, r / 3), bun);
    for (int i = 0; i < 4; ++i) {
        int x0 = x - r * 3 / 4 + i * r * 3 / 8;
        int x1 = x0 + r * 3 / 16;
        int x2 = x0 + r * 3 / 8;
        canvas.drawLine(x0, y, x1, y - r / 5, C_AMBER);
        canvas.drawLine(x0, y + 1, x1, y - r / 5 + 1, C_AMBER);
        canvas.drawLine(x1, y - r / 5, x2, y, C_AMBER);
        canvas.drawLine(x1, y - r / 5 + 1, x2, y + 1, C_AMBER);
    }
}

void drawFood(int x, int y, int r, int kind) {
    switch (kind) {
        case 1: drawCherries(x, y, r); break;
        case 2: drawBurger(x, y, r); break;
        case 3: drawBanana(x, y, r); break;
        case 4: drawHotDog(x, y, r); break;
        default: drawApple(x, y, r); break;
    }
}

const char* petName() {
    return (pet.nameIdx >= 0 && pet.nameIdx < kNameCount)
               ? kNames[pet.nameIdx] : "Pico";
}

// Icones sous les ronds pour identifier chaque statut :
// coeur = sante, pomme = faim, cerveau = intelligence,
// eclair = energie, goutte = proprete. Dessinees proprement,
// lisibles en petit.
void drawBrain(int x, int y, int r) {
    // Petit cerveau en pixel art 17x15, choisi apres comparaison de
    // plusieurs variantes a taille reelle : deux hemispheres roses
    // bien bombes, contour magenta epais, sillon central et quelques
    // circonvolutions courtes en rose fonce, sans detail fin ni
    // silhouette d'oeuf. En animation (r = 10), la meme grille est
    // etiree en 24x21 px par rectangles, sans lissage.
    static const char* rows[15] = {
        "....ooo...ooo....",
        "..oopppooopppoo..",
        ".oopppppopppppoo.",
        "ooppWpppopppWppoo",
        "opppppppopppppppo",
        "opppddppopppddppo",
        "ooppppppoppppppoo",
        ".opppddpopddpppo.",
        ".oppppppoppppppo.",
        "ooppppppoppppppoo",
        "opppddppopppddppo",
        ".oppppppoppppppo.",
        "..ooppppoppppoo..",
        "..ooopppopppooo..",
        "....ooo.o.ooo....",
    };
    const uint16_t outline = canvas.color565(145, 35, 95);
    const uint16_t pink = canvas.color565(248, 130, 190);
    const uint16_t groove = canvas.color565(170, 55, 120);
    const uint16_t highlight = canvas.color565(255, 225, 240);
    const int targetW = r <= 7 ? 17 : 24;
    const int targetH = r <= 7 ? 15 : 21;
    const int left = x - targetW / 2;
    const int top = y - targetH / 2;
    for (int row = 0; row < 15; ++row) {
        const int y0 = top + row * targetH / 15;
        const int y1 = top + (row + 1) * targetH / 15;
        for (int col = 0; col < 17; ++col) {
            const char cell = rows[row][col];
            if (cell == '.') continue;
            const uint16_t color = cell == 'o' ? outline
                                   : cell == 'd' ? groove
                                   : cell == 'W' ? highlight : pink;
            const int x0 = left + col * targetW / 17;
            const int x1 = left + (col + 1) * targetW / 17;
            canvas.fillRect(x0, y0, std::max(1, x1 - x0),
                            std::max(1, y1 - y0), color);
        }
    }
}
void drawBolt(int x, int y) {
    // Eclair jaune en deux triangles, comme celui de la batterie.
    // Tient dans x-4..x+4, y-7..y+7 : meme bande que les autres
    // icones (206-221 pour y = 213).
    uint16_t yellow = canvas.color565(255, 215, 0);
    canvas.fillTriangle(x - 4, y - 7, x + 4, y - 7, x - 1, y + 1, yellow);
    canvas.fillTriangle(x + 4, y - 1, x - 4, y + 7, x - 1, y - 1, yellow);
}
// Icones alignees sur leurs boites reelles, pas sur un centre commun :
// le coeur descend plus bas que son y, la pomme monte plus haut.
// Avec y = 213, toutes tiennent entre 205 et 222 px, donc separees
// des ronds (190-204) et de l'aide (centre 231).
void drawStatIcons(int y) {
    drawHeart(19, y - 2, 6, C_RED);
    drawApple(43, y + 2, 6);
    drawBrain(67, y, 7);
    drawBolt(91, y);
    drawDrop(115, y, 7, C_BLUE);
}

// Croix medicale lisible en petit (maladie, soin).
void drawMedCross(int x, int y, int r, uint16_t c) {
    canvas.fillRoundRect(x - r / 3, y - r, 2 * r / 3 + 1, 2 * r, 2, c);
    canvas.fillRoundRect(x - r, y - r / 3, 2 * r, 2 * r / 3 + 1, 2, c);
}

// Thermometre vertical : tube blanc, colonne et bulbe rouges dont la
// hauteur monte et descend lentement, comme une fievre qui oscille.
void drawThermometer(int x, int y) {
    canvas.fillRoundRect(x - 4, y - 24, 9, 38, 4, C_WHITE);
    canvas.fillCircle(x, y + 18, 8, C_WHITE);
    int col = 18 + static_cast<int>((sinf(millis() / 450.0f) + 1.0f) * 6);
    canvas.fillRoundRect(x - 2, y + 16 - col, 5, col, 2, C_RED);
    canvas.fillCircle(x, y + 18, 5, C_RED);
    for (int i = 0; i < 3; ++i)
        canvas.drawFastHLine(x + 2, y - 16 + i * 8, 3, C_DIM);
}

// En-tete commun accueil / animation / dodo (retour de Juju :
// "Jour XX" un tout petit peu plus petit, prenom un tout petit
// peu plus gros). Jour en Font4 reduite a 0,85 (~22 px au lieu
// de 26), prenom en Font2 agrandie a 1,25 (~20 px au lieu de
// 16). Largeurs mesurees et taille reduite si besoin pour ne
// jamais toucher la batterie a droite (icone a partir de x=98),
// meme avec un prenom long et un jour a deux chiffres. Bandes :
// Jour centre a 13 (environ 2-24), prenom centre a 35 (environ
// 25-45), animal a partir de ~52 : aucun chevauchement.
void drawHomeHeader() {
    fontTitle();
    canvas.setTextSize(0.85f);
    canvas.setTextColor(pet.dead ? C_DIM : C_PINK, C_BLACK);
    canvas.setTextDatum(middle_left);
    char jour[16];
    snprintf(jour, sizeof(jour), "Jour %lu",
             static_cast<unsigned long>(dayCount()));
    float jourScale = 0.85f;
    while (jourScale > 0.6f && canvas.textWidth(jour) > 90) {
        jourScale -= 0.05f;
        canvas.setTextSize(jourScale);
    }
    canvas.drawString(jour, 4, 13);
    fontBody();
    canvas.setTextSize(1.25f);
    canvas.setTextColor(C_WHITE, C_BLACK);
    float nameScale = 1.25f;
    while (nameScale > 0.9f && canvas.textWidth(petName()) > 88) {
        nameScale -= 0.05f;
        canvas.setTextSize(nameScale);
    }
    canvas.drawString(petName(), 5, 35);
    canvas.setTextDatum(top_left);
    canvas.setTextSize(1);
    drawBattery();
}

void drawHome() {
    canvas.fillScreen(C_BLACK);
    drawHomeHeader();
    if (pet.dead) {
        // Pierre tombale derriere la bestiole en niveaux de gris.
        uint16_t stone = canvas.color565(90, 95, 105);
        canvas.fillRoundRect(92, 58, 40, 74, 18, stone);
        canvas.fillRect(88, 126, 48, 8, stone);
        fontBody();
        canvas.setTextColor(C_WHITE, stone);
        canvas.setTextDatum(middle_center);
        canvas.drawString("RIP", 112, 82);
        canvas.setTextDatum(top_left);
        drawPico(52, 140);
        textCenter("Il est mort", 158, C_RED, true);
        char line[40];
        snprintf(line, sizeof(line), "%s le %s", petName(),
                 kSpeciesNames[pet.species]);
        textCenter(line, pet.deadBySickness ? 184 : 190, C_DIM);
        if (pet.deadBySickness)
            textCenter("Mort de maladie", 204, C_RED);
        if ((millis() / 500) % 2)
            textCenter("A : nouvel oeuf", 222, C_WHITE);
        canvas.pushSprite(0, 0);
        return;
    }
    // Accueil epure : juste l'animal en grand, sans le detail de son etat.
    // Animal remonte de 4 px pour laisser respirer le bas de l'ecran :
    // avertissement, ronds, icones et aide chacun dans leur bande.
    int bob = (millis() / 450) % 2 ? -2 : 0;  // respiration
    int homeCx = 67, homeBottom = 164;
    if (pet.sick) {
        // Animation de maladie en continu (demande de Juju) :
        // frissons rapides gauche/droite, tete basse qui oscille
        // lentement, gouttes de sueur qui tombent des deux cotes et
        // thermometre a gauche. L'animal reste dans sa bande, les
        // ronds/icones/aide du bas ne sont jamais recouverts.
        uint32_t t = millis();
        homeCx = 70 + ((t / 90) % 2 ? -2 : 2) +
                 static_cast<int>(sinf(t / 380.0f) * 2);
        homeBottom = 168 + static_cast<int>(sinf(t / 300.0f) * 2);
        bob = 0;
    }
    int homeH = pet.sick ? 104 : 112;  // place pour le thermometre
    if (pet.species == 0 && stage() >= 1 &&
        (mood() == Mood::Sad || mood() == Mood::Sick)) {
        drawSprite(kSpriteSad, homeCx, homeBottom, bob, homeH, false, 126);
    } else if (pet.species == 0 && stage() >= 1 && mood() == Mood::Tired) {
        drawSprite(kSpriteTired, homeCx, homeBottom, bob, homeH, false, 126);
    } else {
        drawSprite(kSpeciesSprites[pet.species][stage()], homeCx, homeBottom,
                   bob, homeH, false, 126);
        drawMoodBubble(113, 52);
    }
    if (pet.sick) {
        if (pet.species == 0 && stage() >= 1)
            drawMoodBubble(113, 52);  // bulle croix aussi pour le rose
        drawThermometer(11, 92);
        for (int i = 0; i < 4; ++i) {
            int x = (i % 2 ? 108 : 28) + ((i / 2) ? 5 : -3);
            int y = 62 + static_cast<int>(
                             fmodf(millis() / 18.0f + i * 29, 82));
            drawDrop(x, y, 6, C_BLUE);  // sueur
        }
    }
    float vals[5] = {pet.health, pet.hunger, pet.intel, pet.energy, pet.clean};
    int worst = 1;
    for (int i = 2; i < 5; ++i) if (vals[i] < vals[worst]) worst = i;
    // Avertissements sante en gros, impossibles a rater, avant la mort.
    // Maladie prioritaire : "Malade !" alterne avec l'action a faire,
    // encadre de croix rouges, dans la bande d'avertissement (178).
    if (pet.sick) {
        bool showAction = (millis() / 800) % 2;
        fontTitle();
        const char* warn = showAction ? "Soigne-le !" : "Malade !";
        float warnScale = 0.9f;
        canvas.setTextSize(warnScale);
        while (warnScale > 0.6f && canvas.textWidth(warn) > 98) {
            warnScale -= 0.05f;  // tient entre les croix, mesure reelle
            canvas.setTextSize(warnScale);
        }
        canvas.setTextColor(C_RED, C_BLACK);
        canvas.setTextDatum(middle_center);
        canvas.drawString(warn, 67, 178);
        canvas.setTextDatum(top_left);
        canvas.setTextSize(1);
        drawMedCross(9, 178, 6, C_RED);
        drawMedCross(126, 178, 6, C_RED);
    } else if (pet.health < 25) {
        if ((millis() / 400) % 2) textCenter("Danger !", 178, C_RED, true);
        else textCenter("Il va mourir", 178, C_RED, true);
    } else if (pet.health < 50) {
        textCenter("Il va mal !", 178, C_AMBER, true);
    } else if (pet.intel <= 0 && stage() >= 1) {
        // Intelligence a zero : la sante baisse, il faut un jeu serieux.
        textCenter("Intel. zero !", 178, C_RED, true);
    } else if (millis() < sadUntilMs) {
        textCenter("Oh non...", 178, C_AMBER, true);
    } else if (vals[worst] < 35) {
        const char* msg[5] = {"", "J'ai faim !", "Joue malin !", "Fatigue...",
                              "Je suis sale"};
        textCenter(msg[worst], 178, C_AMBER, true);
    }
    // Pas de stade ici (il est sur l'ecran Etat) : seuls les
    // avertissements occupent cet emplacement quand ils sont actifs.
    // Bas de l'ecran en bandes separees (retour photo de Juju : les
    // icones etaient sur les ronds) : ronds 190-204, icones 206-221,
    // aide centree a 231. A = etat detaille, B (bouton du cote) =
    // menu direct.
    for (int i = 0; i < 5; ++i) drawStatDot(19 + i * 24, 197, 7, vals[i]);
    drawStatIcons(213);
    drawHints("A etat", "B menu", 231);
    canvas.pushSprite(0, 0);
}

// Etat detaille : accueil -> A -> etat -> A -> menu. Depuis
// l'accueil, B ouvre directement le menu. PWR ramene toujours a
// l'accueil (depuis l'etat comme depuis le menu) : un seul retour,
// simple et previsible.
// Mise en page mesuree : nom a gauche, pourcentage a droite avec un
// vrai espace entre les deux (largeurs mesurees, taille reduite si
// besoin), barre sous le texte sans chevauchement, lignes regulieres.
void drawStats() {
    canvas.fillScreen(C_BLACK);
    textCenter("Etat", 14, C_PINK, true);
    const char* st[4] = {"Naiss.", "Bebe", "Enfant", "Adulte"};
    char sub[40];
    if (pet.sick) {
        int sickH = static_cast<int>(pet.sickSec / 3600);
        if (sickH < 1) snprintf(sub, sizeof(sub), "Malade (<1 h)");
        else snprintf(sub, sizeof(sub), "Malade (%d h)", sickH);
        textCenter(sub, 35, C_RED);
        drawMedCross(8, 35, 5, C_RED);
        drawMedCross(127, 35, 5, C_RED);
    } else {
        snprintf(sub, sizeof(sub), "%s - Jour %lu", st[stage()],
                 static_cast<unsigned long>(dayCount()));
        textCenter(sub, 35, C_DIM);
    }
    float vals[5] = {pet.health, pet.hunger, pet.intel, pet.energy, pet.clean};
    const char* labels[5] = {"Sante", "Faim", "Intel.", "Energie", "Propre"};
    for (int i = 0; i < 5; ++i) {
        int y = 56 + i * 34;  // centre du texte, barre a y+12
        char buf[8];
        snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(vals[i]));
        // Font4 reduite a 0,8 (~21 px) : "Energie" + "100%" tiennent
        // dans les 123 px utiles avec un espace entre les deux.
        canvas.setFont(&lgfx::fonts::Font4);
        float scale = 0.8f;
        canvas.setTextSize(scale);
        while (scale > 0.55f &&
               canvas.textWidth(labels[i]) + canvas.textWidth(buf) > 108) {
            scale -= 0.05f;
            canvas.setTextSize(scale);
        }
        canvas.setTextColor(C_WHITE, C_BLACK);
        canvas.setTextDatum(middle_left);
        canvas.drawString(labels[i], 6, y);
        canvas.setTextDatum(middle_right);
        canvas.drawString(buf, 129, y);
        canvas.setTextDatum(top_left);
        canvas.setTextSize(1);
        canvas.drawRoundRect(6, y + 12, 123, 8, 4, C_DIM);
        uint16_t c = vals[i] < 25 ? C_RED : (vals[i] < 45 ? C_AMBER : C_MINT);
        if (vals[i] > 2)
            canvas.fillRoundRect(8, y + 14,
                                 static_cast<int>(119 * vals[i] / 100), 4, 2, c);
    }
    drawHints("A menu", "PWR retour");
    canvas.pushSprite(0, 0);
}

// Pas de Repartir tant que l'animal est vivant : on ne recommence pas
// volontairement. Seule la mort permet un nouvel oeuf.
const char* kMenuItems[] = {"Nourrir", "Jouer", "Laver", "Dormir",
                            "Soigner", "Eteindre"};
const char* kDeadMenuItems[] = {"Repartir", "Eteindre"};
int menuCount() { return pet.dead ? 2 : 6; }
const char* menuItem(int i) {
    return pet.dead ? kDeadMenuItems[i] : kMenuItems[i];
}

void drawMenu() {
    // Menu en gros caracteres Font4 : les 6 items sur un seul ecran,
    // sans defilement (6 lignes de 31 px sous le titre).
    canvas.fillScreen(C_BLACK);
    textCenter(pet.dead ? "Adieu..." : "S'occuper", 15,
               pet.dead ? C_DIM : C_PINK, true);
    for (int i = 0; i < menuCount(); ++i) {
        int y = 33 + i * 31;
        if (i == menuIndex) canvas.fillRoundRect(6, y, 123, 29, 8, C_PINK);
        fontTitle();  // Font4 26 px, gros et lisible
        canvas.setTextColor(i == menuIndex ? C_BLACK : C_WHITE,
                            i == menuIndex ? C_PINK : C_BLACK);
        canvas.setTextDatum(middle_left);
        canvas.drawString(menuItem(i), 16, y + 15);
        canvas.setTextDatum(top_left);
    }
    drawHints("B suiv.", "A ok PWR ret");
    canvas.pushSprite(0, 0);
}

// Ecran Parametres : deux reglages, luminosite et age de l'enfant,
// en cartes comme la maquette validee par Juju. La carte choisie
// est encadree de rose ; appui long B change de parametre, B court
// diminue, A augmente, PWR court revient a l'accueil. L'age adapte
// Calcul et Mot mystere mais n'est jamais affiche dans les jeux.
// Rien d'autre, aucun reglage sensible.
void drawSettings() {
    canvas.fillScreen(C_BLACK);
    fontTitle();
    float titleScale = 0.85f;
    canvas.setTextSize(titleScale);
    while (titleScale > 0.6f && canvas.textWidth("Parametres") > 126) {
        titleScale -= 0.05f;
        canvas.setTextSize(titleScale);
    }
    canvas.setTextColor(C_PINK, C_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString("Parametres", 67, 17);
    canvas.setTextDatum(top_left);
    canvas.setTextSize(1);
    uint16_t cardBg = canvas.color565(28, 28, 34);
    uint16_t selBg = canvas.color565(60, 25, 45);
    // Carte luminosite.
    bool selBright = settingsIndex == 0;
    canvas.fillRoundRect(7, 34, 121, 68, 8, selBright ? selBg : cardBg);
    if (selBright) {
        canvas.drawRoundRect(7, 34, 121, 68, 8, C_PINK);
        canvas.drawRoundRect(8, 35, 119, 66, 7, C_PINK);
        canvas.drawRoundRect(9, 36, 117, 64, 6, C_PINK);
    } else {
        canvas.drawRoundRect(7, 34, 121, 68, 8, C_DIM);
    }
    fontTitle();
    canvas.setTextSize(0.85f);  // tient dans la carte
    canvas.setTextColor(C_WHITE, selBright ? selBg : cardBg);
    canvas.setTextDatum(middle_center);
    canvas.drawString("Luminosite", 67, 50);
    canvas.setTextDatum(top_left);
    canvas.setTextSize(1);
    for (int i = 0; i < 10; ++i) {
        int x = 15 + i * 11;
        if (brightnessPct >= (i + 1) * 10)
            canvas.fillRoundRect(x, 66, 8, 14, 2, C_AMBER);
        else
            canvas.drawRoundRect(x, 66, 8, 14, 2, C_DIM);
    }
    char buf[16];
    snprintf(buf, sizeof(buf), "%d%%", brightnessPct);
    textCenter(buf, 92, selBright ? C_AMBER : C_DIM);
    // Carte age de l'enfant.
    bool selAge = settingsIndex == 1;
    canvas.fillRoundRect(7, 110, 121, 78, 8, selAge ? selBg : cardBg);
    if (selAge) {
        canvas.drawRoundRect(7, 110, 121, 78, 8, C_PINK);
        canvas.drawRoundRect(8, 111, 119, 76, 7, C_PINK);
        canvas.drawRoundRect(9, 112, 117, 74, 6, C_PINK);
    } else {
        canvas.drawRoundRect(7, 110, 121, 78, 8, C_DIM);
    }
    textCenter("Age", 128, C_WHITE, true);
    snprintf(buf, sizeof(buf), "%d ans", childAge);
    fontTitle();
    float ageScale = 1.35f;  // "15 ans" doit tenir dans la carte
    canvas.setTextSize(ageScale);
    while (ageScale > 0.9f && canvas.textWidth(buf) > 112) {
        ageScale -= 0.05f;
        canvas.setTextSize(ageScale);
    }
    canvas.setTextColor(C_AMBER, selAge ? selBg : cardBg);
    canvas.setTextDatum(middle_center);
    canvas.drawString(buf, 67, 164);
    canvas.setTextDatum(top_left);
    canvas.setTextSize(1);
    textCenter("B long : choix", 202, C_DIM);
    textCenter("B -     A +", 219, C_DIM);
    textCenter("PWR retour", 234, C_DIM);
    canvas.pushSprite(0, 0);
}

// ---------- Animation de retour a l'accueil ----------
// Apres un soin ou un jeu, on revient sur la page d'accueil (meme
// en-tete Jour/batterie et memes ronds) avec ~3,5 s d'animation :
// animal en grand qui bouge franchement, particules selon l'action,
// gros libelle. A ou PWR l'interrompt, mais seulement apres 800 ms :
// avant, un appui reflexe ou un rebond du bouton de validation
// coupait l'animation avant meme qu'on la remarque (retour de Juju :
// "y'a pas d'animation quand on nourrit l'animal ?").
constexpr uint32_t kHomeAnimMs = 3500;
constexpr uint32_t kHomeAnimGuardMs = 800;
void drawCross(int x, int y, int r, uint16_t c) {
    canvas.fillRoundRect(x - r / 3, y - r, 2 * r / 3 + 1, 2 * r, 2, c);
    canvas.fillRoundRect(x - r, y - r / 3, 2 * r, 2 * r / 3 + 1, 2, c);
}

// Animal en grand comme sur l'accueil, avec decalage horizontal
// (balancement/secousse) et vertical (rebonds) propres a l'animation.
void drawAnimAnimal(int cx, int bottomY, int bob, bool sad) {
    if (pet.species == 0 && stage() >= 1 && sad) {
        drawSprite(kSpriteSad, cx, bottomY, bob, 112, false, 126);
    } else if (pet.species == 0 && stage() >= 1 && animKind == 2) {
        drawSprite(kSpriteTired, cx, bottomY, bob, 112, false, 126);
    } else {
        drawSprite(kSpeciesSprites[pet.species][stage()], cx, bottomY, bob,
                   112, false, 126);
    }
}

void drawHomeAnim() {
    canvas.fillScreen(C_BLACK);
    uint32_t t = millis() - screenSinceMs;
    float ph = t / 1000.0f;                       // secondes ecoulees
    float fade = std::max(0.0f, 1.0f - ph / 3.5f);  // amplitude decroissante

    // Meme en-tete que l'accueil : Jour XX, prenom, batterie.
    drawHomeHeader();

    int cx = 67, bob = 0;
    const char* label = "";
    char overfeedLabel[16] = "";
    uint16_t labelColor = C_WHITE;
    if (animKind == 0 && overfedAnim) {
        // Trop-plein : il mange quand meme, mais mollement, tete
        // basse, avec la perte de sante en gros pour comprendre.
        bob = 3 - static_cast<int>(fabsf(sinf(ph * 5.0f)) * 5);
        cx += static_cast<int>(sinf(ph * 5.0f) * 2);
        snprintf(overfeedLabel, sizeof(overfeedLabel), "Trop ! -%d",
                 overfeedPenalty);
        label = overfeedLabel;
        labelColor = C_RED;
    } else if (animKind == 0) {   // Nourrir : machouille en rebondissant
        // Rebond franc et soutenu (12 px, pas d'estompage rapide) :
        // a 5 px decroissants, on ne voyait rien sur l'appareil.
        bob = -static_cast<int>(fabsf(sinf(ph * 8.0f)) * 12 *
                               (0.45f + 0.55f * fade));
        cx += static_cast<int>(sinf(ph * 8.0f) * 5);
        label = "Miam !";
        labelColor = C_AMBER;
    } else if (animKind == 1) {   // Laver : se secoue sous les bulles
        cx += static_cast<int>(sinf(ph * 22.0f) * 6 * (0.45f + 0.55f * fade));
        bob = -static_cast<int>(fabsf(sinf(ph * 11.0f)) * 6);
        label = "Propre !";
    } else if (animKind == 2) {   // Dormir : respiration lente
        bob = static_cast<int>(sinf(ph * 2.2f) * 2);
        label = "Dodo...";
        labelColor = C_BLUE;
    } else if (animKind == 3) {   // Soigner : se redresse peu a peu
        bob = static_cast<int>((1.0f - std::min(1.0f, ph / 1.6f)) * 9) -
              static_cast<int>(fabsf(sinf(ph * 6.0f)) * 6 *
                               (0.45f + 0.55f * fade));
        label = curedAnim ? "Gueri !" : "Mieux !";
        labelColor = C_MINT;
    } else if (animKind == 4) {   // Exercice reussi : grands sauts
        bob = -static_cast<int>(fabsf(sinf(ph * 7.0f)) * 11 * fade);
        cx += static_cast<int>(sinf(ph * 3.5f) * 4);
        label = "Bravo !";
        labelColor = C_MINT;
    } else {                      // Exercice rate : tete basse, larme
        bob = 4 + static_cast<int>(sinf(ph * 2.5f) * 1.5f);
        label = "Oh non...";
        labelColor = C_AMBER;
    }
    drawAnimAnimal(cx, 168, bob,
                   animKind == 5 || (animKind == 0 && overfedAnim));

    // Particules selon l'action (positions deterministes, bouclees).
    if (animKind == 0) {
        // Gros aliments qui convergent vers la bouche (centre de
        // l'animal) en retrecissant, puis disparaissent : on voit
        // clairement qu'il mange, meme sur le petit ecran. Le type
        // (pomme, cerises, burger, banane ou hot-dog) est tire au
        // hasard a chaque nourrissage, dans doCare().
        for (int i = 0; i < 4; ++i) {
            float cyc = fmodf(ph * 0.75f + i * 0.25f, 1.0f);
            int dir = (i % 2) ? 1 : -1;
            int x = 67 + static_cast<int>(dir * (1.0f - cyc) * 46);
            int y = 52 + static_cast<int>(cyc * 66);
            int r = 17 - static_cast<int>(cyc * 7);
            if (cyc < 0.94f) drawFood(x, y, r, foodKind);
        }
        for (int i = 0; i < 4; ++i) {
            int x = 22 + i * 31;
            int y = 140 - static_cast<int>(fmodf(ph * 34 + i * 23, 76));
            if (overfedAnim) drawBrokenHeart(x, y, 9);
            else drawHeart(x, y, 9, C_PINK);
        }
    } else if (animKind == 1) {
        for (int i = 0; i < 12; ++i) {
            int x = 14 + (i * 37) % 108;
            int y = 168 - static_cast<int>(fmodf(ph * 42 + i * 23, 132));
            int r = 5 + i % 6;
            canvas.drawCircle(x, y, r, C_BLUE);
            canvas.drawCircle(x - r / 3, y - r / 3, std::max(1, r / 4),
                              C_WHITE);
        }
        for (int i = 0; i < 4; ++i) {
            int x = 30 + i * 26;
            int y = 52 + static_cast<int>(fmodf(ph * 55 + i * 31, 104));
            drawDrop(x, y, 8, C_BLUE);
        }
    } else if (animKind == 2) {
        // Zzz de plus en plus grands qui montent en diagonale.
        for (int i = 0; i < 3; ++i) {
            float cyc = fmodf(ph * 0.45f + i * 0.34f, 1.0f);
            int x = 92 + static_cast<int>(cyc * 26);
            int y = 104 - static_cast<int>(cyc * 62);
            if (i == 0) fontBody(); else fontTitle();
            canvas.setTextColor(C_BLUE, C_BLACK);
            canvas.setTextDatum(middle_center);
            canvas.drawString("Z", x, y);
            canvas.setTextDatum(top_left);
        }
        for (int i = 0; i < 6; ++i)  // petites etoiles douces
            if ((t / 350 + i) % 2)
                drawStar(16 + (i * 41) % 104, 44 + (i * 29) % 70, 4, C_DIM);
    } else if (animKind == 3) {
        for (int i = 0; i < 5; ++i) {
            int x = 22 + i * 23;
            int y = 150 - static_cast<int>(fmodf(ph * 34 + i * 27, 104));
            if (i % 2) drawHeart(x, y, 9, C_MINT);
            else drawCross(x, y, 10, C_MINT);
        }
    } else if (animKind == 4) {
        for (int i = 0; i < 6; ++i) {
            int x = 18 + (i * 43) % 102;
            int y = 150 - static_cast<int>(fmodf(ph * 48 + i * 21, 112));
            if (i % 2) drawBrain(x, y, 10);  // intelligence qui monte
            else drawDrop(x, y, 8, C_BLUE);  // gouttes de sueur
        }
    } else {
        // Larmes qui tombent apres une defaite rapide.
        for (int i = 0; i < 2; ++i) {
            int x = cx + (i ? 24 : -24);
            int y = 104 + static_cast<int>(fmodf(ph * 46 + i * 26, 52));
            drawDrop(x, y, 7, C_BLUE);
        }
    }

    textCenter(label, animKind >= 4 ? 176 : 184, labelColor, true);
    if (animKind >= 4) {  // score puis cout d'effort, en icones
        char buf[32];
        snprintf(buf, sizeof(buf), "Score %d", gameScore);
        fontBody();
        canvas.setTextColor(C_DIM, C_BLACK);
        canvas.setTextDatum(middle_left);
        canvas.drawString(buf, 4, 193);
        // Cerveau = intelligence gagnee/perdue, a cote du score.
        drawBrain(94, 193, 7);
        canvas.setTextColor(lastIntelDelta < 0 ? C_RED : C_AMBER, C_BLACK);
        snprintf(buf, sizeof(buf), "%+d", lastIntelDelta);
        canvas.drawString(buf, 102, 193);
        canvas.setTextColor(C_WHITE, C_BLACK);
        // Eclair = energie, pomme = faim, goutte = proprete. Un cout
        // nul ne s'affiche pas : les jeux serieux (Mot, Calcul) ne
        // consomment aucune energie, pas d'eclair "-0" trompeur, et
        // une sortie PWR immediate n'affiche aucun cout. Les icones
        // restantes sont recentrees.
        int costCount = (lastEnergyCost > 0) + (lastHungerCost > 0) +
                        (lastCleanCost > 0);
        int costX = costCount >= 3 ? 14 : (costCount == 2 ? 36 : 58);
        if (lastEnergyCost > 0) {
            drawBolt(costX, 207);
            snprintf(buf, sizeof(buf), "-%d", lastEnergyCost);
            canvas.drawString(buf, costX + 8, 207);
            costX += 44;
        }
        if (lastHungerCost > 0) {
            drawApple(costX, 209, 6);
            snprintf(buf, sizeof(buf), "-%d", lastHungerCost);
            canvas.drawString(buf, costX + 8, 207);
            costX += 40;
        }
        if (lastCleanCost > 0) {
            drawDrop(costX, 207, 6, C_BLUE);
            snprintf(buf, sizeof(buf), "-%d", lastCleanCost);
            canvas.drawString(buf, costX + 8, 207);
        }
        canvas.setTextDatum(top_left);
    }
    // Memes ronds d'etat qu'a l'accueil, meme rayon reduit : apres un
    // jeu ils restent separes des icones de cout d'effort (207).
    float vals[5] = {pet.health, pet.hunger, pet.intel, pet.energy, pet.clean};
    for (int i = 0; i < 5; ++i)
        drawStatDot(19 + i * 24, animKind >= 4 ? 228 : 219, 7, vals[i]);
    canvas.pushSprite(0, 0);
}

// Mode dodo : apres l'animation Dormir, l'animal reste endormi
// jusqu'a un appui sur n'importe quelle touche. Meme mise en page
// que l'accueil (bandes separees en bas), respiration lente, Zzz.
void drawSleep() {
    canvas.fillScreen(C_BLACK);
    drawHomeHeader();
    float ph = millis() / 1000.0f;
    int bob = static_cast<int>(sinf(ph * 2.2f) * 2);  // respiration lente
    // Sprite fatigue pour le monstre rose, espece courante sinon.
    int savedAnimKind = animKind;
    animKind = 2;
    drawAnimAnimal(67, 164, bob, false);
    animKind = savedAnimKind;
    // Zzz de plus en plus grands qui montent en diagonale.
    for (int i = 0; i < 3; ++i) {
        float cyc = fmodf(ph * 0.45f + i * 0.34f, 1.0f);
        int x = 92 + static_cast<int>(cyc * 26);
        int y = 104 - static_cast<int>(cyc * 62);
        if (i == 0) fontBody(); else fontTitle();
        canvas.setTextColor(C_BLUE, C_BLACK);
        canvas.setTextDatum(middle_center);
        canvas.drawString("Z", x, y);
        canvas.setTextDatum(top_left);
    }
    if (pet.sick) {
        textCenter("Malade !", 178, C_RED, true);
        drawMedCross(9, 178, 6, C_RED);
        drawMedCross(126, 178, 6, C_RED);
    } else {
        textCenter("Dodo...", 178, C_BLUE, true);
    }
    float vals[5] = {pet.health, pet.hunger, pet.intel, pet.energy, pet.clean};
    for (int i = 0; i < 5; ++i) drawStatDot(19 + i * 24, 197, 7, vals[i]);
    drawStatIcons(213);
    textCenter("Touche : reveil", 231, C_DIM);
    canvas.pushSprite(0, 0);
}


// ---------- Reglage de l'heure/date et nuit forcee ----------
// Ecran de reglage : heures, minutes, puis jour, mois, annee, en
// tres gros. B ajoute 1 (maintenu : defilement), PWR retire 1, A
// valide et passe au champ suivant puis enregistre. Heure au format
// 24 h, date JJ/MM/AAAA : la date reelle est necessaire pour que
// « Jour XX » avance a chaque minuit reel et survive aux extinctions.
void drawClockSetup() {
    canvas.fillScreen(C_BLACK);
    bool dateField = setupField >= 2;
    textCenter(dateField ? "Date" : "Heure", 22, C_PINK, true);
    const char* labels[5] = {"Les heures", "Les minutes", "Le jour",
                             "Le mois", "L'annee"};
    textCenter(labels[setupField], 52, C_DIM);
    char buf[16];
    if (dateField)
        snprintf(buf, sizeof(buf), "%02d/%02d/%04d", setupDay, setupMonth,
                 setupYear);
    else
        snprintf(buf, sizeof(buf), "%02d:%02d", setupHour, setupMinute);
    fontTitle();
    float scale = dateField ? 1.05f : 1.55f;
    canvas.setTextSize(scale);
    while (scale > 0.7f && canvas.textWidth(buf) > 124) {
        scale -= 0.05f;
        canvas.setTextSize(scale);
    }
    int totalW = canvas.textWidth(buf);
    int x0 = 67 - totalW / 2;
    int selX = x0, selW = canvas.textWidth("00");
    if (!dateField) {
        if (setupField == 1)
            selX = x0 + canvas.textWidth("00") + canvas.textWidth(":");
    } else if (setupField == 3) {
        selX = x0 + canvas.textWidth("00") + canvas.textWidth("/");
    } else if (setupField == 4) {
        selX = x0 + canvas.textWidth("00/00/");
        selW = canvas.textWidth("0000");
    }
    // Cadre autour du champ en cours, clignotant doucement.
    if ((millis() / 450) % 2 == 0)
        canvas.drawRoundRect(selX - 4, 78, selW + 8, 48, 8, C_AMBER);
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString(buf, 67, 102);
    canvas.setTextDatum(top_left);
    canvas.setTextSize(1);
    if (setupRtcError) {
        textCenter("Erreur RTC, reessaie", 150, C_RED);
    } else if (dateField) {
        char timeBuf[8];
        snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", setupHour,
                 setupMinute);
        textCenter(timeBuf, 150, C_BLUE);
        textCenter("Jour a minuit", 176, C_DIM);
    } else {
        textCenter("Nuit 21:30-7:00", 150, C_BLUE);
        textCenter("Puis la date", 176, C_DIM);
    }
    drawHints("B +  PWR -", "A ok", 231);
    canvas.pushSprite(0, 0);
}

// Ecran de nuit forcee (21 h 30 - 7 h) : animal endormi, heure
// actuelle en gros, message clair, aucune action possible. Un appui
// rallume juste l'ecran quelques secondes pour voir l'heure.
void drawNight() {
    canvas.fillScreen(C_BLACK);
    textCenter("Nuit", 16, C_BLUE, true);
    drawBattery();
    char buf[8];
    snprintf(buf, sizeof(buf), "%02d:%02d", clockHour, clockMinute);
    fontTitle();
    canvas.setTextSize(1.35f);
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString(buf, 67, 48);
    canvas.setTextDatum(top_left);
    canvas.setTextSize(1);
    float ph = millis() / 1000.0f;
    int bob = static_cast<int>(sinf(ph * 2.2f) * 2);  // respiration lente
    if (!pet.hatched) {
        drawSprite(kSpriteEgg, 67, 152, bob, 82, false, 110);
    } else if (pet.species == 0 && stage() >= 1) {
        drawSprite(kSpriteTired, 67, 152, bob, 88, false, 116);
    } else {
        drawSprite(kSpeciesSprites[pet.species][stage()], 67, 152, bob,
                   88, false, 116);
    }
    for (int i = 0; i < 3; ++i) {  // Zzz qui montent
        float cyc = fmodf(ph * 0.45f + i * 0.34f, 1.0f);
        int x = 98 + static_cast<int>(cyc * 20);
        int y = 110 - static_cast<int>(cyc * 44);
        if (i == 0) fontBody(); else fontTitle();
        canvas.setTextColor(C_BLUE, C_BLACK);
        canvas.setTextDatum(middle_center);
        canvas.drawString("Z", x, y);
        canvas.setTextDatum(top_left);
    }
    if (pet.hatched && pet.sick) {
        textCenter("Malade !", 168, C_RED, true);
        drawMedCross(9, 168, 6, C_RED);
        drawMedCross(126, 168, 6, C_RED);
    } else {
        textCenter("Il dort !", 168, C_BLUE, true);
    }
    // Avant minuit on revient demain, apres minuit c'est ce matin.
    const char* line = clockHour >= 21 ? "Reviens demain" : "Reviens";
    fontTitle();
    float scale = 0.85f;
    canvas.setTextSize(scale);
    while (scale > 0.6f && canvas.textWidth(line) > 126) {
        scale -= 0.05f;
        canvas.setTextSize(scale);
    }
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString(line, 67, 196);
    canvas.setTextDatum(top_left);
    canvas.setTextSize(1);
    textCenter("a 7h", 220, C_AMBER, true);
    canvas.pushSprite(0, 0);
}

void drawEgg() {
    canvas.fillScreen(C_BLACK);
    textCenter("Un oeuf...", 24, C_PINK, true);
    textCenter("Qui est dedans ?", 52, C_DIM);
    int wob = (millis() / 180) % 2 ? 3 : -3;  // il bouge
    drawSprite(kSpriteEgg, 67 + wob, 176);
    if ((millis() / 500) % 2) textCenter("A : eclore !", 206, C_WHITE, true);
    canvas.pushSprite(0, 0);
}

void drawHatch() {
    // Surprise : l'espece tiree au hasard a l'eclosion, en gros.
    canvas.fillScreen(C_BLACK);
    textCenter("Surprise !", 22, C_PINK, true);
    drawSprite(kSpeciesSprites[pet.species][0], 67, 158,
               (millis() / 300) % 2 ? -3 : 0);
    char line[40];
    snprintf(line, sizeof(line), "C'est un %s", kSpeciesNames[pet.species]);
    textCenter(line, 178, C_DIM, true);
    char name[24];
    snprintf(name, sizeof(name), "%s !", petName());
    textCenter(name, 208, C_PINK, true);
    drawHints("", "A ok");
    canvas.pushSprite(0, 0);
}

void drawConfirmReset() {
    canvas.fillScreen(C_BLACK);
    textCenter("Repartir", 44, C_RED, true);
    textCenter("Nouvelle", 92, C_WHITE, true);
    textCenter("creature ?", 122, C_WHITE, true);
    textCenter("A : oui", 172, C_AMBER, true);
    textCenter("PWR : non", 206, C_DIM, true);
    canvas.pushSprite(0, 0);
}

void drawBye() {
    canvas.fillScreen(C_BLACK);
    if (pet.dead) drawPico(67, 140);
    else if (pet.species == 0) drawSprite(kSpriteTired, 67, 140);
    else drawSprite(kSpeciesSprites[pet.species][stage()], 67, 140);
    textCenter("A bientot !", 164, C_PINK, true);
    textCenter("Sauvegarde", 200, C_DIM, true);
    textCenter("faite", 228, C_DIM, true);
    canvas.pushSprite(0, 0);
}

const char* kGameNames[] = {"Course", "Pommes", "Flappy", "Etoiles",
                            "Sauts", "Missiles", "Tetris", "Calcul",
                            "Mot"};
const char* kGameHelp[] = {"A saut, B bas", "Penche !", "A : ailes",
                           "Evite bombes", "Rebond auto", "Penche !",
                           "B ->, secoue", "Penche, A ok",
                           "B lettre, A ok"};

// Deblocages selon le stade (decision finale de Juju) : Tetris et
// Mot mystere au stade bebe ; Flappy et Calcul eclair au stade
// enfant ; Missiles a l'age adulte. Les jeux pas encore debloques
// n'apparaissent pas du tout dans le menu : ni cadenas, ni mention
// du stade requis. gameIndex est donc la position dans la liste
// visible (4 jeux naissance, 6 bebe, 8 enfant, 9 adulte), et
// availableGameId() la traduit en GameId en gardant un ordre stable.
int availableGameCount() {
    if (stage() >= 3) return 9;  // adulte : tout est debloque
    if (stage() >= 2) return 8;  // enfant : + Flappy, Calcul
    if (stage() >= 1) return 6;  // bebe : + Tetris, Mot
    return 4;                    // naissance : jeux de base
}

GameId availableGameId(int position) {
    static const GameId kBirth[] = {GameId::Run, GameId::Apples,
                                    GameId::Stars, GameId::Jump};
    static const GameId kBaby[] = {GameId::Run, GameId::Apples,
                                   GameId::Stars, GameId::Jump,
                                   GameId::Tetris, GameId::Word};
    static const GameId kChild[] = {GameId::Run, GameId::Apples,
                                    GameId::Flappy, GameId::Stars,
                                    GameId::Jump, GameId::Tetris,
                                    GameId::Calcul, GameId::Word};
    static const GameId kAdult[] = {GameId::Run, GameId::Apples,
                                    GameId::Flappy, GameId::Stars,
                                    GameId::Jump, GameId::Tetris,
                                    GameId::Calcul, GameId::Word,
                                    GameId::Missiles};
    int count = availableGameCount();
    if (position < 0) position = 0;
    if (position >= count) position = count - 1;
    if (stage() >= 3) return kAdult[position];
    if (stage() >= 2) return kChild[position];
    if (stage() >= 1) return kBaby[position];
    return kBirth[position];
}

void drawGameSelect() {
    canvas.fillScreen(C_BLACK);
    // Tous les jeux debloques sur un seul ecran, noms en Font4 ;
    // moins il y en a, plus les lignes respirent. A 8 et 9 jeux,
    // lignes resserrees et noms reduits (Font4 a 0,8 / 0,74, soit
    // environ 21 / 19 px de haut) pour rester lisibles sans se
    // toucher, description du jeu selectionne en bas.
    int count = availableGameCount();
    if (gameIndex < 0 || gameIndex >= count) gameIndex = 0;
    textCenter("Jouer", count >= 6 ? 11 : 14, C_PINK, true);
    int startY = count == 4 ? 34 : count == 6 ? 26 : count == 8 ? 24 : 22;
    int rowStep = count == 4 ? 40 : count == 6 ? 29 : count == 8 ? 22 : 21;
    int rowH = count == 4 ? 36 : count == 6 ? 27 : count == 8 ? 20 : 19;
    float nameScale = count == 8 ? 0.8f : count == 9 ? 0.74f : 1.0f;
    for (int i = 0; i < count; ++i) {
        int id = static_cast<int>(availableGameId(i));
        int y = startY + i * rowStep;
        if (i == gameIndex)
            canvas.fillRoundRect(6, y, 123, rowH, 8, C_PINK);
        fontTitle();
        canvas.setTextSize(nameScale);
        // "Missiles" en Font4 pleine taille depasserait presque :
        // on le reduit un peu pour garder une marge a droite.
        if (strlen(kGameNames[id]) > 7)
            canvas.setTextSize(nameScale * 0.92f);
        canvas.setTextColor(i == gameIndex ? C_BLACK : C_WHITE,
                            i == gameIndex ? C_PINK : C_BLACK);
        canvas.setTextDatum(middle_left);
        canvas.drawString(kGameNames[id], 14, y + rowH / 2);
        canvas.setTextSize(1);
        canvas.setTextDatum(top_left);
    }
    int selectedId = static_cast<int>(availableGameId(gameIndex));
    if (count >= 6) {
        fontBody();
        canvas.setTextSize(0.9f);
        canvas.setTextColor(C_AMBER, C_BLACK);
        canvas.setTextDatum(middle_center);
        canvas.drawString(kGameHelp[selectedId], 67, 224);
        canvas.setTextDatum(top_left);
        canvas.setTextSize(1);
        drawHints("B suiv.", "A ok PWR ret", 236);
    } else {
        textCenter(kGameHelp[selectedId], 208, C_AMBER);
        drawHints("B suiv.", "A ok PWR ret");
    }
    canvas.pushSprite(0, 0);
}

// ---------- Mini-jeux paysage ----------
struct Obstacle { float x; int w, h, y; bool bird; };
std::vector<Obstacle> obstacles;
float runY = 0, runVy = 0, runSpeed = 70, runDist = 0, nextSpawn = 190, groundOff = 0;
bool ducking = false, runOver = false;
int runLevel = 0; uint32_t fasterUntilMs = 0;
float picoX = 120, picoY = 70;
struct Drop { float x, y, vy; bool star; };
struct Bomb { float x, y; uint32_t untilMs; };
std::vector<Bomb> bombs;
uint32_t nextBombMs = 0;
std::vector<Drop> drops;
float spawnTimer = 0, starX = 180, starY = 40;
// Flappy Pico : tuyaux haut/bas, passage centre sur gapY.
struct Pipe { float x; int gapY; bool scored; };
std::vector<Pipe> pipes;
float flapY = 58, flapVy = 0, flapDist = 0;
bool flapOver = false;
int flapLevel = 0; uint32_t flapFasterUntilMs = 0, flapWingUntilMs = 0;
uint32_t flapCountdownUntilMs = 0, flapGoUntilMs = 0;
int flapCountdownLast = 0;
// Sauts (Doodle Jump vertical) : coordonnees monde, y croissant vers le haut.
// kind : 0 fixe, 1 mobile, 2 cassante. item : 0 rien, 1 ressort, 2 crotte,
// pose a itemOff du centre de la plateforme. Les objets sont a usage
// unique, sauf le ressort obligatoire sous une cassante : il est
// reutilisable pour ne jamais bloquer le joueur sous le bloc jaune.
struct Platform {
    float x, y, w, phase;
    int kind;
    bool broken;
    int item;
    float itemOff;
    bool itemUsed;
    bool itemReusable;
};
std::vector<Platform> platforms;
float jumpX = 67, jumpY = 0, jumpVy = 0, jumpCamY = 0, jumpMaxY = 0, nextPlatY = 0;
float jumpSlipVx = 0;              // glissade laterale apres une crotte
// Filet anti-blocage des cassantes : quand le joueur utilise le
// ressort obligatoire sous une cassante (ou casse la cassante en
// retombant dessus), on memorise la plateforme a ressort. Tant
// qu'il n'a pas atterri sur une solide au-dessus de la cassante, la
// camera peut redescendre jusqu'a elle et la ligne de mort reste
// sous elle : il peut toujours retomber sur le ressort et
// recommencer, au lieu de mourir 203 px au-dessus (ancien bug : la
// camera montait avec le grand saut, effacait la plateforme a
// ressort et rendait le ressort "reutilisable" inatteignable).
float jumpRescueY = -1e9f;         // y de la plateforme a ressort
float jumpRescueBreakY = -1e9f;    // y de la cassante au-dessus
// Missiles (vertical, type Space Invaders) : petit vaisseau
// conceptuel en bas, tir automatique, on penche pour se placer.
// Aliens petits en formation qui descendent en zigzag, vagues de
// plus en plus rapides, tirs ennemis puis rouges a deux impacts.
// 3 vies en coeurs, plafond 5 : un alien qui franchit la ligne du
// bas, touche le vaisseau, ou un tir ennemi qui touche = -1 vie.
// Un coeur bonus tombe parfois du haut, a attraper avec le vaisseau.
struct Alien { float x, y; int hp; bool red; bool alive; };
struct Shot { float x, y; bool enemy; };
struct Boom { float x, y; uint32_t untilMs; uint16_t color; };
std::vector<Alien> aliens;
std::vector<Shot> shots;
std::vector<Boom> booms;
float shipX = 67, formOff = 0, formDir = 1;
int shipLives = 3, wave = 1;
uint32_t nextShotMs = 0, nextEnemyShotMs = 0, invulnUntilMs = 0;
uint32_t waveMsgUntilMs = 0, nextBonusMs = 0;
float bonusX = -50, bonusY = -50;  // coeur bonus, hors ecran si absent
bool bonusActive = false;
void spawnWave() {
    aliens.clear();
    float startY = 58 + std::min(30, (wave - 1) * 4);  // sous score/coeurs
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 5; ++col) {
            // Rouges a deux impacts a partir de la vague 3, de plus
            // en plus frequents.
            bool red = wave >= 3 &&
                       random(100) < std::min(45, 10 + wave * 5);
            aliens.push_back({27.0f + col * 20.0f, startY + row * 17.0f,
                              red ? 2 : 1, red, true});
        }
    formOff = 0; formDir = 1;
    waveMsgUntilMs = millis() + 1400;
}
uint32_t jumpFxUntilMs = 0;        // libelle Boing/Beurk affiche jusqu'a
int jumpFxKind = 0;                // 1 ressort, 2 crotte

// Tetris (portrait, debloque au stade bebe) : grille 10x20 en
// pleine largeur, score seul en tres gros dans la bande du haut
// avec la piece suivante, rien d'autre a l'ecran (demande de
// Juju : pas de panneau lateral, pas de lignes/niveau/aides
// permanents). Controles (demande de Juju : inclinaison puis PWR
// incontrolables) : B seul deplace a droite, au bord droit la
// piece complete reapparait a gauche, A tourner, secouer le
// stick = chute rapide, PWR court sortir.
constexpr int kTetrisCols = 10, kTetrisRows = 20;
int8_t tetrisBoard[kTetrisRows][kTetrisCols];
int tetrisPiece = 0, tetrisNext = 1, tetrisRot = 0;
int tetrisX = 4, tetrisY = 1;
int tetrisLines = 0;               // interne : niveau et vitesse
int tetrisBag[7], tetrisBagPos = 7;
float tetrisFallAccumMs = 0;
uint32_t tetrisGroundedSinceMs = 0;  // delai avant verrouillage
bool tetrisBPressed = false;         // B enfonce dans Tetris
uint32_t tetrisNextRightMs = 0;      // repetition du deplacement droite
uint32_t tetrisHelpUntilMs = 0;      // aides affichees au lancement
bool tetrisFastDrop = false;         // secousse : chute rapide piece en cours
bool tetrisShakeArmed = true;        // re-arme seulement quand ca se calme
uint32_t tetrisShakeCooldownMs = 0;  // anti-rebond secousse
uint32_t tetrisShakeIgnoreMs = 0;    // ignore juste apres l'apparition

// Les 7 pieces classiques, cellules relatives a l'origine.
const int8_t kTetrisCells[7][4][2] = {
    {{-1, 0}, {0, 0}, {1, 0}, {2, 0}},    // I
    {{0, 0}, {1, 0}, {0, 1}, {1, 1}},     // O
    {{-1, 0}, {0, 0}, {1, 0}, {0, 1}},    // T
    {{0, 0}, {1, 0}, {-1, 1}, {0, 1}},    // S
    {{-1, 0}, {0, 0}, {0, 1}, {1, 1}},    // Z
    {{-1, 0}, {-1, 1}, {0, 1}, {1, 1}},   // J
    {{1, 0}, {-1, 1}, {0, 1}, {1, 1}},    // L
};

void tetrisCell(int piece, int rot, int i, int& cx, int& cy) {
    cx = kTetrisCells[piece][i][0];
    cy = kTetrisCells[piece][i][1];
    if (piece == 1) return;  // O ne tourne pas
    for (int r = 0; r < (rot & 3); ++r) {
        int nx = -cy, ny = cx;  // rotation horaire
        cx = nx; cy = ny;
    }
}

bool tetrisCollides(int piece, int rot, int px, int py) {
    for (int i = 0; i < 4; ++i) {
        int cx, cy;
        tetrisCell(piece, rot, i, cx, cy);
        int x = px + cx, y = py + cy;
        if (x < 0 || x >= kTetrisCols || y >= kTetrisRows) return true;
        if (y >= 0 && tetrisBoard[y][x] >= 0) return true;
    }
    return false;
}

int tetrisDrawPiece() {
    // Sac de 7 pieces melange : chaque piece revient regulierement,
    // jamais de longue disette de I.
    if (tetrisBagPos >= 7) {
        for (int i = 0; i < 7; ++i) tetrisBag[i] = i;
        for (int i = 6; i > 0; --i) {
            int j = random(i + 1);
            int tmp = tetrisBag[i]; tetrisBag[i] = tetrisBag[j];
            tetrisBag[j] = tmp;
        }
        tetrisBagPos = 0;
    }
    return tetrisBag[tetrisBagPos++];
}

bool tetrisSpawn() {
    tetrisPiece = tetrisNext;
    tetrisNext = tetrisDrawPiece();
    tetrisRot = 0;
    tetrisX = 4;
    tetrisY = 1;
    tetrisFallAccumMs = 0;
    tetrisGroundedSinceMs = 0;
    tetrisFastDrop = false;  // la chute rapide ne passe pas a la suivante
    tetrisShakeIgnoreMs = millis() + 500;
    return !tetrisCollides(tetrisPiece, tetrisRot, tetrisX, tetrisY);
}

void resetTetris() {
    for (int y = 0; y < kTetrisRows; ++y)
        for (int x = 0; x < kTetrisCols; ++x) tetrisBoard[y][x] = -1;
    tetrisLines = 0;
    tetrisBagPos = 7;
    tetrisNext = tetrisDrawPiece();
    tetrisBPressed = false;
    tetrisNextRightMs = 0;
    tetrisShakeArmed = true;
    tetrisShakeCooldownMs = 0;
    tetrisHelpUntilMs = millis() + 2600;
    tetrisSpawn();
}

int tetrisLevel() { return tetrisLines / 10 + 1; }

void resetCalcul();  // definis plus bas, avec les jeux
void resetWord();

void startGame(GameId id) {
    gameId = id;
    gameScore = 0; gameLost = false; bombs.clear(); nextBombMs = 0;
    gameStartMs = millis();
    obstacles.clear(); drops.clear();
    runY = runVy = runDist = groundOff = 0;
    runSpeed = 70; nextSpawn = 190; runOver = false; ducking = false;
    runLevel = 0; fasterUntilMs = 0;
    picoX = 120; picoY = 95; spawnTimer = 0;
    pipes.clear(); flapY = 58; flapVy = 0; flapDist = 0;
    flapOver = false; flapLevel = 0; flapFasterUntilMs = 0;
    flapWingUntilMs = 0; flapCountdownUntilMs = 0; flapGoUntilMs = 0;
    flapCountdownLast = 0;
    starX = 60 + random(140); starY = 25 + random(70);
    if (id == GameId::Calcul) {
        resetCalcul();
        setPortrait();  // Calcul eclair se joue en vertical
    } else if (id == GameId::Word) {
        resetWord();
        setLandscape();  // Mot mystere en paysage, mot en tres gros
    } else if (id == GameId::Tetris) {
        resetTetris();
        setPortrait();  // Tetris se joue en vertical
    } else if (id == GameId::Missiles) {
        shots.clear(); booms.clear();
        shipX = 67; shipLives = 3; wave = 1;
        nextShotMs = 0; nextEnemyShotMs = millis() + 2500;
        invulnUntilMs = millis() + 800;
        bonusActive = false; bonusX = bonusY = -50;
        nextBonusMs = millis() + 12000 + random(8000);
        spawnWave();
        setPortrait();  // Missiles se joue en vertical
    } else if (id == GameId::Jump) {
        platforms.clear();
        jumpX = 67; jumpY = 0; jumpVy = 400; jumpCamY = -40; jumpMaxY = 0;
        jumpSlipVx = 0; jumpFxUntilMs = 0; jumpFxKind = 0;
        jumpRescueY = jumpRescueBreakY = -1e9f;
        platforms.push_back({67, 0, 70, 0, 0, false, 0, 0, false, false});  // depart
        nextPlatY = 0;
        setPortrait();  // Sauts se joue en vertical
    } else if (id == GameId::Flappy) {
        // Ecran de depart : premier tuyau deja visible mais immobile,
        // bestiole en vol stationnaire, compte a rebours 3-2-1 avant
        // toute chute ou collision (retour de Juju : elle tombait et
        // perdait immediatement au lancement).
        pipes.push_back({205.0f, 58, false});
        flapCountdownUntilMs = millis() + 3000;
        flapCountdownLast = 4;
        setLandscape();
    } else {
        setLandscape();
    }
    go(Screen::Game);
}

void endGame(bool toHome = false) {
    if (gameId == GameId::Run && gameScore > pet.hiRun) pet.hiRun = gameScore;
    if (gameId == GameId::Jump && gameScore > pet.hiJump) pet.hiJump = gameScore;
    if (gameId == GameId::Flappy && gameScore > pet.hiFlappy) pet.hiFlappy = gameScore;
    if (gameId == GameId::Missiles && gameScore > pet.hiMissiles) pet.hiMissiles = gameScore;
    if (gameId == GameId::Tetris && gameScore > pet.hiTetris) pet.hiTetris = gameScore;
    if (gameId == GameId::Calcul && gameScore > pet.hiCalcul) pet.hiCalcul = gameScore;
    if (gameId == GameId::Word && gameScore > pet.hiWord) pet.hiWord = gameScore;
    uint32_t elapsedMs = millis() - gameStartMs;
    float scoreNorm = 0;
    switch (gameId) {
        case GameId::Run: scoreNorm = gameScore / 300.0f; break;
        case GameId::Apples: scoreNorm = gameScore / 15.0f; break;
        case GameId::Flappy: scoreNorm = gameScore / 15.0f; break;
        case GameId::Stars: scoreNorm = gameScore / 10.0f; break;
        case GameId::Jump: scoreNorm = gameScore / 400.0f; break;
        case GameId::Missiles: scoreNorm = gameScore / 500.0f; break;
        case GameId::Tetris: scoreNorm = gameScore / 3000.0f; break;
        case GameId::Calcul: scoreNorm = gameScore / 200.0f; break;
        case GameId::Word: scoreNorm = gameScore / 200.0f; break;
    }
    // Intelligence (remplace la Joie) : tous les jeux la font monter
    // un peu, les jeux serieux beaucoup, selon le score. Jeu
    // ordinaire : +2 a +8 selon le score normalise (sortie PWR :
    // moitie, et rien si sortie immediate sans score). Jeu serieux
    // (Calcul, Mot) : +8 + score/4, plafonne a +60, donc un mot
    // complet (~110 a 130 points) donne +35 a +40 et une bonne session
    // de Calcul (~150 points) environ +45 : une bonne session
    // remonte plus de la moitie d'une journee de baisse. Defaite
    // tres rapide a un jeu serieux : -3 seulement. Defaite rapide
    // a un jeu ordinaire : aucun gain, expression triste 1 min.
    bool serious = gameId == GameId::Calcul || gameId == GameId::Word;
    lastIntelDelta = 0;
    if (gameLost && !toHome) {
        if (serious) lastIntelDelta = -3;
        sadUntilMs = millis() + 60000;
    } else if (serious) {
        if (gameScore > 0)
            lastIntelDelta = std::min(60, 8 + gameScore / 4);
    } else if (gameScore > 0 || elapsedMs >= 5000) {
        lastIntelDelta = static_cast<int>(
            lroundf(2 + 6 * std::min(1.0f, scoreNorm)));
        if (toHome) lastIntelDelta = (lastIntelDelta + 1) / 2;
    }
    pet.intel = clampGauge(pet.intel + lastIntelDelta);
    // Effort du jeu : jouer fatigue, salit et donne faim, proportionnel
    // a la duree et au score (le plus eleve des deux, plafonne).
    // Energie : -4 a -8 par partie, reduit le 25 decembre 2026 car
    // -6 a -12 empechait les enfants de jouer beaucoup. Exception
    // demandee le meme jour : les jeux serieux (Mot, Calcul), ceux
    // qui font beaucoup monter l'intelligence, ne consomment
    // aucune energie, quelle que soit la duree, le score ou la
    // sortie PWR. Faim et proprete restent dues comme les autres.
    // Sortie PWR avant 5 s : aucun cout ; apres, cout divise par deux.
    float effort = std::min(1.0f, std::max(elapsedMs / 30000.0f, scoreNorm));
    float costScale = toHome ? (elapsedMs < 5000 ? 0.0f : 0.5f) : 1.0f;
    lastEnergyCost = serious ? 0 : static_cast<int>(
        lroundf((4 + 4 * effort) * costScale));
    lastCleanCost = static_cast<int>(lroundf((4 + 4 * effort) * costScale));
    lastHungerCost = static_cast<int>(lroundf((5 + 5 * effort) * costScale));
    pet.energy = clampGauge(pet.energy - lastEnergyCost);
    pet.clean = clampGauge(pet.clean - lastCleanCost);
    pet.hunger = clampGauge(pet.hunger - lastHungerCost);
    save();
    setPortrait();  // retour automatique en portrait
    // Retour a l'accueil avec animation d'exercice : sauts et cerveaux
    // si reussi (ou sortie volontaire PWR, jamais punie), tete basse
    // et larmes si defaite rapide. A/PWR interrompt l'animation.
    animKind = (!toHome && gameLost) ? 5 : 4;
    go(Screen::HomeAnim);
    if (gameLost) { beep(160, 250); beep(110, 350); }
    else { beep(880, 90); beep(1180, 120); }
}

void drawSmallPico(int cx, int bottomY) {
    // Sprite de l'espece et du stade courants, reduit pour les jeux.
    drawSprite(kSpeciesSprites[pet.species][stage()], cx, bottomY, 0, 48);
}

void drawRunPico(int cx, int bottomY) {
    // Course aux cactus : sprite de PROFIL tourne vers la droite (le
    // sens de la course), jambes qui s'agitent en alternant les deux
    // poses au rythme de la distance parcourue, donc de la vitesse.
    // Naissance dans l'oeuf : sprite de face, pas de jambes, juste un
    // petit balancement. Saut : pose figee jambes repliees (sprite
    // dedie pour le monstre rose). Baisse : sprite ecrase, tete basse,
    // compatible avec le passage sous les corbeaux.
    int st = stage();
    if (st == 0) {
        // Naissance dans l'oeuf : pas de jambes, mais B baisse quand
        // meme, l'oeuf s'ecrase franchement (44 -> 26 px de haut,
        // elargi) pour passer visiblement sous les corbeaux. Sans
        // cet ecrasement, l'etat baisse etait invisible a ce stade
        // et on avait l'impression que B ne faisait rien.
        if (ducking) {
            drawSprite(kSpeciesSprites[pet.species][0], cx, bottomY, 0,
                       26, false, 160, 135);
            return;
        }
        int wob = runOver ? 0 : ((static_cast<int>(runDist / 18) % 2) ? -2 : 0);
        drawSprite(kSpeciesSprites[pet.species][0], cx, bottomY, wob, 44);
        return;
    }
    int h = st == 1 ? 42 : (st == 2 ? 46 : 50);
    if (ducking) {
        if (pet.species == 0) {
            drawSprite(st == 1 ? kRunRoseDuckChild : kRunRoseDuckAdult,
                       cx, bottomY, 0, 32);
        } else {
            drawSprite(kRunSprites[pet.species][st][1], cx, bottomY, 0,
                       h * 3 / 5);
        }
        return;
    }
    if (runY > 0) {  // en l'air : pose figee
        if (pet.species == 0) {
            drawSprite(st == 1 ? kRunRoseJumpChild : kRunRoseJumpAdult,
                       cx, bottomY, 0, h);
        } else {
            drawSprite(kRunSprites[pet.species][st][0], cx, bottomY, 0, h);
        }
        return;
    }
    int frame = runOver ? 0 : (static_cast<int>(runDist / 16) % 2);
    drawSprite(kRunSprites[pet.species][st][frame], cx, bottomY,
               frame ? -2 : 0, h);
}

void drawExitHint() {
    fontBody();
    canvas.setTextColor(C_AMBER, C_BLACK);
    canvas.setTextDatum(middle_right);
    canvas.drawString("PWR sortir", 236, 126);
    canvas.setTextDatum(top_left);
}

void drawCactus(int x, int h) {
    int y = 112 - h;
    canvas.fillRoundRect(x + 3, y, 4, h, 2, C_MINT);
    canvas.fillRoundRect(x, y + h / 3, 3, h / 3, 1, C_MINT);
    canvas.fillRoundRect(x + 7, y + h / 2, 3, h / 3, 1, C_MINT);
}

bool updateRun(float dt) {
    if (M5.BtnA.wasPressed()) {
        if (runOver) { endGame(); return true; }
        // Saut volontairement bas (apex ~38 px) : assez pour les
        // cactus (26 px max), jamais assez pour passer par-dessus
        // un corbeau, il faut se baisser avec B.
        if (runY <= 0) { runVy = 185; beep(660, 50); }
    }
    if (M5.BtnB.wasPressed() && runOver) { endGame(); return true; }
    if (exitClicked()) { endGame(true); return true; }
    if (!runOver) {
        ducking = M5.BtnB.isPressed() && runY <= 0;
        if (runY > 0 || runVy > 0) {
            runVy -= (M5.BtnB.isPressed() ? 1100.0f : 450.0f) * dt;
            runY += runVy * dt;
            if (runY <= 0) { runY = 0; runVy = 0; }
        }
        // Difficulte par paliers de score : un niveau tous les 50 points,
        // 8 niveaux max. Vitesse cible 70 -> 166 px/s, montee douce.
        int level = std::min(8, gameScore / 50);
        if (level > runLevel) {
            runLevel = level;
            fasterUntilMs = millis() + 1200;  // bref "Plus vite !"
            beep(990, 70);
        }
        float targetSpeed = 70.0f + runLevel * 12.0f;
        runSpeed += std::min(targetSpeed - runSpeed, dt * 14.0f);
        float dx = runSpeed * dt;
        runDist += dx; groundOff += dx;
        gameScore = static_cast<int>(runDist / 10);
        nextSpawn -= dx;
        if (nextSpawn <= 0) {
            Obstacle o; o.x = 250;
            // Corbeaux des le niveau 2 (rares), de plus en plus
            // frequents ensuite. A hauteur de tete (y 58 ou 64) :
            // debout on les prend, baisse avec B on passe dessous,
            // et le saut (apex 38 px, bas du personnage a 74 au plus
            // haut) ne passe jamais par-dessus : il faudrait un bas
            // a 65 ou 71 selon la hauteur du corbeau.
            o.bird = runLevel >= 2 && random(100) < 4 + runLevel * 3;
            if (o.bird) {
                o.w = 20; o.h = 12;
                o.y = random(2) ? 58 : 64;
            } else {
                // Cactus plus souvent doubles, un peu plus larges et
                // plus hauts avec le niveau (plafonds verifies : pire
                // obstacle 21x26, il faut monter de 19 px, le saut
                // reste au-dessus pendant 0,58 s, largement plus que
                // les 0,21 s de traversee a vitesse max).
                int doubleChance = 25 + runLevel * 5;  // 25 % -> 65 %
                o.w = random(100) < doubleChance
                          ? std::min(21, 17 + runLevel / 2) : 9;
                o.h = std::min(26, 14 + static_cast<int>(random(8 + runLevel)));
                o.y = 112 - o.h;
            }
            obstacles.push_back(o);
            // Intervalles tres irreguliers : parfois rapproches,
            // parfois longues pauses, avec un minimum garanti
            // jouable selon la vitesse (le temps d'atterrir et de
            // reagir, saut de 0,82 s). Minimum ~1,95 s au debut,
            // ~1,08 s a vitesse max ; maximum ~5,1 s au debut,
            // ~2,1 s a vitesse max. Un seul obstacle a la fois dans
            // la file, donc jamais de combinaison cactus + corbeau
            // impossible : ils arrivent toujours l'un apres l'autre
            // avec cet intervalle minimum entre les deux.
            float minGap = 105.0f + runSpeed * 0.45f;
            int roll = random(100);
            float extra;
            if (roll < 30) extra = random(35);              // rapproche
            else if (roll < 75) extra = 35 + random(90);    // normal
            else extra = 125 + random(96);                  // longue pause
            extra *= 1.0f - runLevel * 0.03f;               // resserre un peu
            nextSpawn = minGap + extra;
        }
        for (auto& o : obstacles) o.x -= dx;
        obstacles.erase(std::remove_if(obstacles.begin(), obstacles.end(),
                                       [](const Obstacle& o) { return o.x + o.w < -4; }),
                        obstacles.end());
        int bottom = 112 - static_cast<int>(runY);
        int top = bottom - (ducking ? 26 : 46);
        for (auto& o : obstacles) {
            if (34 < o.x + o.w - 3 && 54 > o.x + 3 && top < o.y + o.h - 2 && bottom - 3 > o.y + 4) {
                runOver = true;
                if (gameScore < 30) gameLost = true;  // crash trop tot
                beep(220, 180);
            }
        }
    }
    canvas.fillScreen(C_BLACK);
    canvas.drawFastHLine(0, 113, 240, C_DIM);
    for (int x = -14; x < 240; x += 14)
        canvas.drawFastHLine(x - static_cast<int>(groundOff) % 14, 118, 8, C_DIM);
    for (auto& o : obstacles) {
        if (o.bird) {
            // Corbeau de profil, ailes qui battent.
            int x = static_cast<int>(o.x);
            int flap = (millis() / 150) % 2 ? -5 : 3;
            uint16_t crow = canvas.color565(45, 45, 60);
            canvas.fillEllipse(x + 11, o.y + 7, 8, 4, crow);       // corps
            canvas.fillCircle(x + 3, o.y + 5, 4, crow);            // tete
            canvas.fillTriangle(x - 2, o.y + 5, x + 2, o.y + 3,
                                x + 2, o.y + 7, C_AMBER);          // bec
            canvas.fillTriangle(x + 17, o.y + 6, x + 22, o.y + 3,
                                x + 21, o.y + 9, crow);            // queue
            canvas.fillTriangle(x + 8, o.y + 6, x + 15, o.y + flap,
                                x + 16, o.y + 8, crow);            // aile
            canvas.fillCircle(x + 2, o.y + 4, 1, C_WHITE);         // oeil
        } else {
            drawCactus(static_cast<int>(o.x), o.h);
            if (o.w > 12) drawCactus(static_cast<int>(o.x) + o.w - 10, o.h - 4);
        }
    }
    drawRunPico(44, 112 - static_cast<int>(runY));
    fontTitle();
    canvas.setTextColor(C_DIM, C_BLACK);
    canvas.setCursor(6, 2); canvas.printf("HI %d", pet.hiRun);
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setTextDatum(top_right);
    canvas.drawString(String(gameScore), 234, 2);
    canvas.setTextDatum(top_left);
    if (!runOver && millis() < fasterUntilMs)
        textCenter("Plus vite !", 34, C_AMBER, true);
    if (runOver) {
        textCenter("AIE !", 42, C_PINK, true);
        char buf[32]; snprintf(buf, sizeof(buf), "Score %d", gameScore);
        textCenter(buf, 72, C_WHITE, true);
        textCenter("A : fin", 98, C_DIM);
    }
    if (!runOver) {  // rappel des commandes, B baisse sous les corbeaux
        fontBody();
        canvas.setTextColor(C_AMBER, C_BLACK);
        canvas.setTextDatum(middle_left);
        canvas.drawString("A saut  B baisse", 4, 126);
        canvas.setTextDatum(top_left);
    }
    drawExitHint();
    canvas.pushSprite(0, 0);
    return false;
}

float tiltX() {  // inclinaison horizontale en paysage
    float ax, ay, az;
    if (!M5.Imu.getAccel(&ax, &ay, &az)) return 0;
    return ay;  // axe lateral une fois l'appareil tourne
}
float tiltY() {
    float ax, ay, az;
    if (!M5.Imu.getAccel(&ax, &ay, &az)) return 0;
    return ax;
}

bool updateApples(float dt) {
    if (exitClicked()) { endGame(true); return true; }
    uint32_t elapsed = millis() - gameStartMs;
    picoX += tiltX() * 260 * dt;
    if (M5.BtnA.isPressed()) picoX += 130 * dt;   // secours boutons
    if (M5.BtnB.isPressed()) picoX -= 130 * dt;
    picoX = std::max(24.0f, std::min(216.0f, picoX));
    spawnTimer -= dt;
    if (spawnTimer <= 0 && elapsed < 26000) {
        drops.push_back({20.0f + random(200), -8, 55.0f + random(35), false});
        spawnTimer = 0.85f;
    }
    for (auto& d : drops) {
        d.y += d.vy * dt;
        if (d.y > 78 && d.y < 96 && std::fabs(d.x - picoX) < 24) {
            d.y = 999; gameScore++; beep(990, 60);
        }
    }
    drops.erase(std::remove_if(drops.begin(), drops.end(),
                               [](const Drop& d) { return d.y > 130; }), drops.end());
    if (elapsed > 30000) { if (gameScore <= 3) gameLost = true; endGame(); return true; }
    canvas.fillScreen(C_BLACK);
    canvas.fillCircle(20, 8, 16, C_MINT); canvas.fillCircle(220, 8, 16, C_MINT);
    canvas.drawFastHLine(0, 113, 240, C_DIM);
    for (auto& d : drops) {
        canvas.fillCircle(static_cast<int>(d.x), static_cast<int>(d.y), 6, C_RED);
        canvas.drawLine(d.x, d.y - 6, d.x + 3, d.y - 11, C_MINT);
    }
    drawSmallPico(static_cast<int>(picoX), 112);
    fontTitle();
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setCursor(6, 2); canvas.printf("Pommes %d", gameScore);
    canvas.setTextDatum(top_right);
    canvas.drawString(String((30000 - elapsed) / 1000) + "s", 234, 2);
    canvas.setTextDatum(top_left);
    drawExitHint();
    canvas.pushSprite(0, 0);
    return false;
}

// Flappy Pico (remplace Souffle, debloque au stade enfant) : A pour
// battre des ailes, tuyaux verts haut/bas, score = tuyaux passes.
// Ecran de depart avec compte a rebours 3-2-1 : bestiole en vol
// stationnaire et tuyau visible mais immobile, aucun risque avant
// le depart, A ignore pendant le compte a rebours, PWR sort.
// Difficulte par paliers de 5 tuyaux, 8 niveaux : vitesse 50 ->
// 98 px/s, passage 66 -> 46 px, centres de passage qui sautent de
// plus en plus loin. Debut doux (premier tuyau loin, passage large),
// fin inevitable quand vitesse et passage resserre se combinent.
// Physique : gravite 500 px/s2, impulsion -168 px/s (montee ~28 px).
// Bestiole reduite le 25 decembre (trop grosse au test) : sprite
// 24 a 30 px de haut selon la posture (27 au neutre, contre 32 a 40
// avant), hitbox 20x16 (contre 28x22), donc plus petite que le
// dessin des especes larges et indulgente aux bords des tuyaux.
void drawFlapPico(int cx, int cy) {
    // Sprite de profil de l'espece/stade courants (enfant ou adulte,
    // jamais l'oeuf : le jeu est verrouille avant). Inclinaison
    // simulee par la posture : etire en montee, ecrase en chute,
    // aile qui bat juste apres un appui.
    int st = stage();
    bool rising = flapVy < -40;
    bool falling = flapVy > 90;
    int h = rising ? 30 : (falling ? 24 : 27);
    int stretch = rising ? 88 : (falling ? 112 : 100);
    if (millis() < flapWingUntilMs) {
        uint16_t wing = canvas.color565(255, 220, 130);
        canvas.fillEllipse(cx - 10, cy + (rising ? 6 : -5), 8, 4, wing);
    }
    const SpriteDef& def = pet.species == 0
        ? (st == 2 ? kRunRoseJumpChild : kRunRoseJumpAdult)
        : kRunSprites[pet.species][st][0];
    drawSprite(def, cx, cy + h / 2, 0, h, false, 54, stretch);
}

bool updateFlappy(float dt) {
    if (exitClicked()) { endGame(true); return true; }  // PWR jamais puni
    bool countingDown = flapCountdownUntilMs != 0 &&
                        millis() < flapCountdownUntilMs;
    if (flapCountdownUntilMs != 0 && !countingDown) {
        // Depart : petite impulsion automatique pour ne pas tomber
        // d'un coup, et horloge de partie remise a zero pour que le
        // compte a rebours ne compte ni dans l'effort ni ailleurs.
        flapCountdownUntilMs = 0;
        flapVy = -120;
        flapWingUntilMs = millis() + 180;
        flapGoUntilMs = millis() + 550;
        gameStartMs = millis();
        beep(1180, 110);
    }
    if (M5.BtnA.wasPressed()) {
        if (flapOver) { endGame(); return true; }
        if (!countingDown) {
            flapVy = -168;
            flapWingUntilMs = millis() + 180;
            beep(760, 45);
        }
        // Pendant le compte a rebours, A est ignore (consomme sans
        // effet) : le premier battement est l'impulsion du depart.
    }
    if (M5.BtnB.wasPressed() && flapOver) { endGame(); return true; }
    const int kGroundY = 112, kPipeW = 28, kBirdX = 48;
    int level = std::min(8, gameScore / 5);
    float speed = 50.0f + level * 6.0f;          // 50 -> 98 px/s
    int gapH = 66 - level * 2 - level / 2;       // 66 -> 46 px
    if (countingDown) {
        // Vol stationnaire : leger balancement, tuyaux immobiles,
        // aucune physique ni collision avant le depart.
        uint32_t remainMs = flapCountdownUntilMs - millis();
        int count = static_cast<int>((remainMs + 999) / 1000);
        if (count != flapCountdownLast) {
            flapCountdownLast = count;
            beep(660, 70);
        }
        flapY = 58.0f + std::sin(millis() / 240.0f) * 3.0f;
        flapVy = 0;
    } else if (!flapOver) {
        if (level > flapLevel) {
            flapLevel = level;
            flapFasterUntilMs = millis() + 1200;
            beep(990, 70);
        }
        flapVy = std::min(245.0f, flapVy + 500.0f * dt);
        flapY += flapVy * dt;
        flapDist += speed * dt;
        // Generation : premier tuyau loin, puis tous les ~112 px.
        if (pipes.empty() || pipes.back().x < 240 - 112) {
            int prevGap = pipes.empty() ? 58 : pipes.back().gapY;
            int maxShift = 34 + level * 4;       // sauts de centre croissants
            int gapY = prevGap + static_cast<int>(random(2 * maxShift + 1)) - maxShift;
            gapY = std::max(gapH / 2 + 8,
                            std::min(kGroundY - gapH / 2 - 6, gapY));
            float x = pipes.empty() ? 205.0f : pipes.back().x + 112.0f;
            pipes.push_back({x, gapY, false});
        }
        for (auto& pipe : pipes) {
            pipe.x -= speed * dt;
            if (!pipe.scored && pipe.x + kPipeW < kBirdX - 10) {
                pipe.scored = true;
                gameScore++;
                beep(1180, 60);
            }
        }
        pipes.erase(std::remove_if(pipes.begin(), pipes.end(),
                                   [](const Pipe& pipe) { return pipe.x + kPipeW < -4; }),
                    pipes.end());
        // Collisions : sol, plafond, tuyaux (hitbox 20x16 indulgente).
        bool hit = flapY + 8 >= kGroundY || flapY - 8 <= 0;
        for (auto& pipe : pipes) {
            if (kBirdX + 10 > pipe.x + 2 && kBirdX - 10 < pipe.x + kPipeW - 2 &&
                (flapY - 8 < pipe.gapY - gapH / 2 + 2 ||
                 flapY + 8 > pipe.gapY + gapH / 2 - 2))
                hit = true;
        }
        if (hit) {
            flapOver = true;
            flapY = std::max(9.0f, std::min(static_cast<float>(kGroundY - 8), flapY));
            if (gameScore < 3) gameLost = true;  // defaite tres rapide
            beep(220, 180);
        }
    }
    canvas.fillScreen(C_BLACK);
    // Petits nuages qui defilent lentement, fond noir preserve.
    uint16_t cloud = canvas.color565(45, 55, 75);
    for (int i = 0; i < 4; ++i) {
        int x = 230 - static_cast<int>(std::fmod(flapDist * 0.35f + i * 67, 280.0f));
        canvas.fillEllipse(x, 24 + (i % 3) * 26, 15, 5, cloud);
    }
    uint16_t pipeGreen = canvas.color565(45, 190, 105);
    uint16_t pipeLight = canvas.color565(110, 235, 155);
    uint16_t pipeDark = canvas.color565(25, 120, 65);
    for (auto& pipe : pipes) {
        int x = static_cast<int>(pipe.x);
        int topH = pipe.gapY - gapH / 2;
        int botY = pipe.gapY + gapH / 2;
        canvas.fillRect(x, 0, kPipeW, topH, pipeGreen);
        canvas.fillRect(x, botY, kPipeW, kGroundY - botY, pipeGreen);
        canvas.fillRect(x + 4, 0, 5, topH, pipeLight);
        canvas.fillRect(x + 4, botY, 5, kGroundY - botY, pipeLight);
        canvas.fillRect(x + kPipeW - 5, 0, 5, topH, pipeDark);
        canvas.fillRect(x + kPipeW - 5, botY, 5, kGroundY - botY, pipeDark);
        // Collerettes aux bouches des tuyaux.
        canvas.fillRect(x - 3, topH - 10, kPipeW + 6, 10, pipeGreen);
        canvas.drawRect(x - 3, topH - 10, kPipeW + 6, 10, pipeLight);
        canvas.fillRect(x - 3, botY, kPipeW + 6, 10, pipeGreen);
        canvas.drawRect(x - 3, botY, kPipeW + 6, 10, pipeLight);
    }
    canvas.drawFastHLine(0, kGroundY + 1, 240, C_DIM);
    for (int x = -14; x < 240; x += 14)
        canvas.drawFastHLine(x - static_cast<int>(flapDist) % 14, 118, 8, C_DIM);
    drawFlapPico(kBirdX, static_cast<int>(flapY));
    fontTitle();
    canvas.setTextColor(C_DIM, C_BLACK);
    canvas.setCursor(6, 2); canvas.printf("HI %d", pet.hiFlappy);
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setTextDatum(top_center);
    canvas.drawString(String(gameScore), 120, 2);
    canvas.setTextDatum(top_left);
    if (!flapOver && millis() < flapFasterUntilMs)
        textCenter("Plus vite !", 34, C_AMBER, true);
    if (countingDown) {
        // Compte a rebours en tres gros au centre, par-dessus le
        // decor immobile : on voit la bestiole et le premier tuyau
        // avant de devoir jouer.
        int count = static_cast<int>(
            (flapCountdownUntilMs - millis() + 999) / 1000);
        fontTitle();
        canvas.setTextSize(2.2f);
        canvas.setTextColor(C_AMBER, C_BLACK);
        canvas.setTextDatum(middle_center);
        canvas.drawString(String(count), 126, 58);
        canvas.setTextDatum(top_left);
        canvas.setTextSize(1);
    } else if (!flapOver && millis() < flapGoUntilMs) {
        textCenter("GO !", 42, C_AMBER, true);
    }
    if (flapOver) {
        textCenter("AIE !", 42, C_PINK, true);
        char buf[32]; snprintf(buf, sizeof(buf), "Score %d", gameScore);
        textCenter(buf, 72, C_WHITE, true);
        textCenter("A : fin", 98, C_DIM);
    } else {
        // Consigne et sortie en gros, reduites juste assez pour tenir
        // toutes les deux sur la ligne du bas.
        fontBody();
        canvas.setTextSize(0.85f);
        canvas.setTextColor(C_AMBER, C_BLACK);
        canvas.setTextDatum(middle_left);
        canvas.drawString(countingDown ? "Pret ? A : ailes"
                                       : "A : battre des ailes", 4, 126);
        canvas.setTextDatum(middle_right);
        canvas.drawString("PWR sortir", 236, 126);
        canvas.setTextDatum(top_left);
        canvas.setTextSize(1);
    }
    if (flapOver) drawExitHint();
    canvas.pushSprite(0, 0);
    return false;
}

bool updateStars(float dt) {
    if (exitClicked()) { endGame(true); return true; }
    uint32_t elapsed = millis() - gameStartMs;
    picoX += tiltX() * 240 * dt;
    picoY += tiltY() * 200 * dt;
    if (M5.BtnA.isPressed()) picoX += 120 * dt;
    if (M5.BtnB.isPressed()) picoX -= 120 * dt;
    picoX = std::max(22.0f, std::min(218.0f, picoX));
    picoY = std::max(30.0f, std::min(112.0f, picoY));
    if (std::fabs(picoX - starX) < 24 && std::fabs(picoY - 25 - starY) < 30) {
        gameScore++; beep(1320, 70);
        starX = 30 + random(180); starY = 22 + random(75);
    }
    // Bombes pieges : loin du joueur et de l'etoile, 2 a 3 s de vie,
    // 1 au debut, jusqu'a 3 quand le score monte. Touchee = perdu.
    bombs.erase(std::remove_if(bombs.begin(), bombs.end(),
                               [](const Bomb& b) { return millis() > b.untilMs; }),
                bombs.end());
    int maxBombs = std::min(3, 1 + gameScore / 4);
    if (millis() >= nextBombMs && static_cast<int>(bombs.size()) < maxBombs) {
        nextBombMs = millis() + 1400 + random(900);
        for (int tries = 0; tries < 12; ++tries) {
            float bx = 28 + random(184), by = 38 + random(62);
            float dp = std::hypot(bx - picoX, by - (picoY - 24));
            float ds = std::hypot(bx - starX, by - starY);
            if (dp > 75 && ds > 50) {
                bombs.push_back({bx, by, millis() + 2000 + random(1000)});
                break;
            }
        }
    }
    for (auto& b : bombs) {
        if (std::hypot(b.x - picoX, b.y - (picoY - 24)) < 26) {
            gameLost = true; endGame(); return true;
        }
    }
    if (elapsed > 30000 || gameScore >= 10) { endGame(); return true; }
    canvas.fillScreen(C_BLACK);
    for (int i = 0; i < 24; ++i)
        canvas.drawPixel((i * 47) % 240, (i * 29) % 120, C_DIM);
    drawStar(static_cast<int>(starX), static_cast<int>(starY), 13, C_AMBER);
    for (auto& b : bombs) {
        // Clignotement d'avertissement sur la derniere demi-seconde.
        if (b.untilMs - millis() < 600 && (millis() / 120) % 2) continue;
        int bx = static_cast<int>(b.x), by = static_cast<int>(b.y);
        canvas.fillCircle(bx, by, 11, canvas.color565(35, 35, 45));
        canvas.drawCircle(bx, by, 11, C_DIM);
        canvas.fillCircle(bx - 4, by - 4, 3, C_WHITE);  // reflet
        canvas.fillRect(bx - 3, by - 15, 6, 5, C_DIM);  // chapeau
        canvas.drawLine(bx, by - 15, bx + 5, by - 20, C_AMBER);  // meche
        if ((millis() / 90) % 2) drawStar(bx + 7, by - 22, 4, C_AMBER);  // etincelle
    }
    drawSmallPico(static_cast<int>(picoX), static_cast<int>(picoY));
    fontTitle();
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setCursor(6, 2); canvas.printf("Etoiles %d/10", gameScore);
    canvas.setTextDatum(top_right);
    canvas.drawString(String((30000 - elapsed) / 1000) + "s", 234, 2);
    canvas.setTextDatum(top_left);
    fontBody();
    canvas.setTextColor(C_RED, C_BLACK);
    canvas.setTextDatum(middle_left);
    canvas.drawString("Evite les bombes !", 6, 126);
    canvas.setTextDatum(top_left);
    drawExitHint();
    canvas.pushSprite(0, 0);
    return false;
}


float tiltPortraitX() {  // inclinaison horizontale en portrait
    float ax, ay, az;
    if (!M5.Imu.getAccel(&ax, &ay, &az)) return 0;
    // Verifie sur l'appareil par Juju : ax brut donne le sens inverse
    // en portrait. On inverse pour pencher a gauche = aller a gauche.
    return -ax;
}

// Sauts : rebond automatique, aucun bouton, on penche pour viser la
// plateforme du dessus. Difficulte sans plafond confortable : ecart
// vertical/horizontal croissant, plateformes plus courtes, mobiles et
// cassantes de plus en plus frequentes, jusqu'a des sauts limites
// (ecart > hauteur de saut ~123 px) qui finissent par faire chuter.
//
// Garantie anti-blocage des cassantes (blocs orange), corrigee le
// 23/12/2026 apres le signalement des enfants de Juju ("des
// plateformes oranges sans ressort en dessous, on est bloques").
// L'invariant de generation tenait, mais pas en partie reelle :
// le ressort pouvait etre decale de 78 px lateralement par rapport
// a la cassante (invisible "en dessous"), son declenchement ne
// couvrait qu'une partie de la plateforme (rebonds en boucle en
// dessous quand l'ecart depassait le rebond normal de 123 px), et
// la camera effacait la plateforme a ressort pendant le grand saut
// (ligne de mort 203 px au-dessus d'elle : ressort reutilisable
// inatteignable en retombant). Garantie complete desormais :
// - jamais deux cassantes consecutives, chacune isolee entre deux
//   plateformes solides ;
// - la cassante est generee presque au-dessus de la solide du
//   dessous (decalage <= 28 px), qui est elargie a 44 px minimum et
//   porte le ressort obligatoire reutilisable, bien visible sous
//   l'orange ;
// - ecarts plafonnes a 86 px de part et d'autre de la cassante
//   (total <= 172 px, tres sous l'apex ressort de ~377 px) ;
// - atterrir N'IMPORTE OU sur la plateforme a ressort declenche le
//   ressort : impossible de rebondir en boucle en le ratant ;
// - filet camera/mort (jumpRescueY) : tant que le joueur n'a pas
//   atterri au-dessus de la cassante, la plateforme a ressort n'est
//   pas effacee, la camera redescend jusqu'a elle et la ligne de
//   mort reste sous elle. Retomber = retrouver le ressort.
bool updateJump(float dt) {
    if (exitClicked()) { endGame(true); return true; }  // PWR jamais puni
    int level = gameScore / 50;  // un palier tous les 50 points
    // Generation des plateformes au-dessus de la camera.
    while (nextPlatY < jumpCamY + 320) {
        bool prevBreakable = !platforms.empty() && platforms.back().kind == 2;
        // Le type est decide AVANT l'ecart et la position, pour
        // pouvoir contraindre les deux autour d'une cassante.
        int kind = 0;
        int roll = random(100);
        int movingChance = level < 2 ? 0 : std::min(45, 8 + level * 3);
        // Jamais deux cassantes de suite : si la precedente est orange,
        // celle-ci est forcement solide (fixe ou mobile).
        int breakChance = (level < 4 || prevBreakable || platforms.empty())
            ? 0 : std::min(35, 5 + level * 2);
        if (roll < movingChance) kind = 1;
        else if (roll < movingChance + breakChance) kind = 2;
        float gap = 44 + std::min(84.0f, level * 5.0f) + random(13) - 6;
        // Autour d'une cassante, ecart plafonne : le rebond normal
        // (123 px) atteint toujours le niveau de l'orange, et le
        // total ressort -> solide suivante reste <= 172 px.
        if (kind == 2 || prevBreakable) gap = std::min(gap, 86.0f);
        nextPlatY += gap;
        float w = std::max(18.0f, 54.0f - level * 2.0f);
        float lastX = platforms.empty() ? 67 : platforms.back().x;
        float shift = std::min(78.0f, 34.0f + level * 4.0f);
        // La cassante reste presque au-dessus de la plateforme a
        // ressort, et la solide suivante proche de son axe : le
        // ressort se voit "en dessous" de l'orange et la cible du
        // grand saut reste visable en penchant.
        if (kind == 2) shift = std::min(shift, 28.0f);
        if (prevBreakable) shift = std::min(shift, 40.0f);
        float x = lastX + (random(2001) / 1000.0f - 1.0f) * shift;
        x = std::max(w / 2 + 2, std::min(133 - w / 2, x));
        // Bonus et pieges, jamais sur une cassante : ressort occasionnel
        // (~7 %), crottes de plus en plus frequentes avec le score
        // (des 50 points, ~6 % puis +1,5 % par palier, plafond 24 %).
        int item = 0;
        if (kind != 2) {
            int itemRoll = random(1000);
            int poopChance = level < 1 ? 0
                : std::min(240, 60 + (level - 1) * 15);
            if (itemRoll < 70) item = 1;                    // ressort
            else if (itemRoll < 70 + poopChance) item = 2;  // crotte
        }
        float itemRange = std::max(0.0f, w / 2 - 9);
        float itemOff = itemRange > 0
            ? (random(2001) / 1000.0f - 1.0f) * itemRange : 0;
        if (kind == 2) {
            // Ressort obligatoire sur la plateforme solide en dessous,
            // rendue fixe pour un depart stable, aligne au mieux sous
            // la cassante et reutilisable : meme rate une fois, on peut
            // retomber dessus et recommencer le grand saut.
            Platform& below = platforms.back();
            below.kind = 0;
            // Elargie pour un atterrissage facile et un ressort bien
            // visible sous l'orange, meme aux niveaux eleves.
            below.w = std::max(below.w, 44.0f);
            below.x = std::max(below.w / 2 + 2,
                               std::min(133 - below.w / 2, below.x));
            below.item = 1;
            below.itemUsed = false;
            below.itemReusable = true;
            float belowRange = std::max(0.0f, below.w / 2 - 9);
            below.itemOff = std::max(-belowRange,
                                     std::min(belowRange, x - below.x));
        }
        platforms.push_back({x, nextPlatY, w,
                             static_cast<float>(random(628)) / 100.0f, kind,
                             false, item, itemOff, false, false});
    }
    // Effacement sous la camera, sauf filet anti-blocage : la
    // plateforme a ressort obligatoire survit tant que sa cassante
    // est intacte et proche, et pendant tout le filet de secours.
    for (size_t i = 0; i < platforms.size();) {
        const Platform& pl = platforms[i];
        bool keep = pl.y >= jumpCamY - 30 ||
                    (jumpRescueY > -1e8f && pl.y >= jumpRescueY - 5) ||
                    (pl.itemReusable && i + 1 < platforms.size() &&
                     platforms[i + 1].kind == 2 && !platforms[i + 1].broken &&
                     platforms[i + 1].y >= jumpCamY - 420);
        if (keep) ++i;
        else platforms.erase(platforms.begin() + i);
    }
    // Deplacement horizontal uniquement a l'inclinaison, bord a bord.
    // Apres une crotte, la glissade laterale s'ajoute et s'estompe en
    // ~0,7 s ; l'inclinaison reste active pour tenter de corriger.
    jumpX += tiltPortraitX() * 230 * dt + jumpSlipVx * dt;
    jumpSlipVx *= std::max(0.0f, 1.0f - 2.6f * dt);
    if (std::fabs(jumpSlipVx) < 4) jumpSlipVx = 0;
    if (jumpX < -14) jumpX = 149;
    if (jumpX > 149) jumpX = -14;
    float prevY = jumpY;
    jumpVy -= 650 * dt;
    jumpY += jumpVy * dt;
    // Atterrissage : seulement en tombant, pieds qui traversent le dessus.
    if (jumpVy < 0) {
        for (size_t pi = 0; pi < platforms.size(); ++pi) {
            Platform& pl = platforms[pi];
            if (pl.broken) continue;
            float px = pl.x + (pl.kind == 1 ? sinf(millis() / 450.0f + pl.phase) * 26 : 0);
            if (prevY >= pl.y && jumpY <= pl.y && std::fabs(jumpX - px) < pl.w / 2 + 10) {
                if (pl.kind == 2) {  // cassante : elle cede, pas de rebond
                    pl.broken = true;
                    beep(300, 90);
                    // Filet : la plateforme a ressort juste en dessous
                    // reste atteignable en retombant, camera comprise.
                    if (pi > 0 && platforms[pi - 1].itemReusable) {
                        jumpRescueY = platforms[pi - 1].y;
                        jumpRescueBreakY = pl.y;
                    }
                } else {
                    jumpY = pl.y;
                    jumpVy = 400;  // rebond automatique, impulsion fixe
                    beep(760, 40);
                    // Filet anti-blocage : atterrir au-dessus de la
                    // cassante le desactive ; atterrir sur la
                    // plateforme a ressort l'active (ou le maintient).
                    if (jumpRescueY > -1e8f && pl.y > jumpRescueBreakY)
                        jumpRescueY = jumpRescueBreakY = -1e9f;
                    if (pl.itemReusable) {
                        jumpRescueY = pl.y;
                        jumpRescueBreakY = pl.y;
                        for (size_t pj = pi + 1; pj < platforms.size(); ++pj)
                            if (platforms[pj].kind == 2) {
                                jumpRescueBreakY = platforms[pj].y;
                                break;
                            }
                    } else if (jumpRescueY > -1e8f && pl.y < jumpRescueY) {
                        jumpRescueY = jumpRescueBreakY = -1e9f;
                    }
                    // Atterrissage sur l'objet pose sur la plateforme ?
                    // Le ressort obligatoire se declenche sur TOUTE la
                    // largeur : impossible de le rater et de rebondir
                    // en boucle sous l'orange.
                    float itemX = px + pl.itemOff;
                    float itemTol = pl.itemReusable ? pl.w / 2 + 10 : 11;
                    if (pl.item != 0 && !pl.itemUsed &&
                        std::fabs(jumpX - itemX) < itemTol) {
                        // Le ressort obligatoire sous une cassante reste
                        // actif apres usage, les autres objets non.
                        if (!pl.itemReusable) pl.itemUsed = true;
                        jumpFxKind = pl.item;
                        jumpFxUntilMs = millis() + 900;
                        if (pl.item == 1) {  // ressort : tres haut saut
                            jumpVy = 700;     // ~377 px au lieu de ~123
                            beep(520, 70);
                            beep(1040, 120);
                        } else {              // crotte : glissade laterale
                            float dir = jumpX >= itemX ? 1.0f : -1.0f;
                            if (std::fabs(jumpX - itemX) < 2)
                                dir = random(2) ? 1.0f : -1.0f;
                            jumpSlipVx = dir * 165;
                            beep(220, 110);
                            beep(150, 150);
                        }
                    }
                }
                break;
            }
        }
    }
    jumpMaxY = std::max(jumpMaxY, jumpY);
    gameScore = static_cast<int>(jumpMaxY / 10);
    // Camera : suit la montee, ne redescend jamais... sauf filet
    // anti-blocage : en retombant d'un grand saut rate, elle
    // redescend jusqu'a la plateforme a ressort pour qu'on la voie
    // et qu'on retombe dessus, au lieu de mourir hors ecran.
    float camTarget = jumpY - 150;
    if (camTarget > jumpCamY) jumpCamY = camTarget;
    if (jumpRescueY > -1e8f && jumpVy < 0) {
        float camFloor = jumpRescueY - 40;
        if (jumpCamY > camFloor)
            jumpCamY = std::max(camFloor, camTarget);
    }
    // Ligne de mort : sous l'ecran, mais jamais au-dessus de la
    // plateforme a ressort tant que le filet est actif.
    float deathY = jumpRescueY > -1e8f ? jumpRescueY - 34
                                       : jumpCamY - 24;
    if (jumpY < deathY) {  // chute sous l'ecran : perdu
        if (gameScore < 30) gameLost = true;  // chute trop tot
        endGame();
        return true;
    }
    canvas.fillScreen(C_BLACK);
    for (int i = 0; i < 18; ++i)  // etoiles de fond qui defilent
        canvas.drawPixel((i * 37) % 135,
                         (i * 53 + static_cast<int>(jumpCamY) / 3) % 240, C_DIM);
    for (auto& pl : platforms) {
        int sy = 240 - static_cast<int>(pl.y - jumpCamY);
        if (sy < -8 || sy > 248) continue;
        float px = pl.x + (pl.kind == 1 ? sinf(millis() / 450.0f + pl.phase) * 26 : 0);
        int x0 = static_cast<int>(px - pl.w / 2);
        if (pl.broken) {  // deux morceaux qui tombent
            canvas.fillRoundRect(x0, sy + 10, static_cast<int>(pl.w / 2) - 2, 5, 2, C_AMBER);
            canvas.fillRoundRect(x0 + static_cast<int>(pl.w / 2) + 2, sy + 16,
                                 static_cast<int>(pl.w / 2) - 2, 5, 2, C_AMBER);
        } else {
            uint16_t c = pl.kind == 1 ? C_BLUE : (pl.kind == 2 ? C_AMBER : C_MINT);
            canvas.fillRoundRect(x0, sy, static_cast<int>(pl.w), 7, 3, c);
            if (pl.kind == 2)  // fissure
                canvas.drawLine(static_cast<int>(px), sy, static_cast<int>(px) - 3, sy + 6, C_BLACK);
            // Objet pose sur la plateforme, lisible en petit.
            int ix = static_cast<int>(px + pl.itemOff);
            if (pl.item == 1) {  // ressort : plateau rouge, spire metal
                // Le ressort obligatoire est dessine large comme sa
                // plateforme : il se declenche sur toute la largeur,
                // autant que ca se voie sous la cassante orange.
                int half = pl.itemReusable
                    ? static_cast<int>(pl.w / 2) - 2 : 9;
                int top = sy - (pl.itemUsed ? 6 : 15);
                canvas.fillRect(ix - half + 1, sy - 2, half * 2 - 2, 3, C_DIM);
                for (int s = 0; s < 3; ++s) {
                    int y1 = sy - 2 - s * (sy - 2 - top) / 3;
                    int y2 = sy - 2 - (s + 1) * (sy - 2 - top) / 3;
                    canvas.drawLine(ix - half + 3, y1, ix + half - 3, y2, C_WHITE);
                    canvas.drawLine(ix + half - 3, y1, ix - half + 3, y2, C_DIM);
                }
                canvas.fillRoundRect(ix - half, top - 4, half * 2, 5, 2,
                                     pl.itemUsed ? C_DIM : C_RED);
            } else if (pl.item == 2) {  // crotte brune en spirale
                uint16_t brown = canvas.color565(150, 92, 46);
                uint16_t darkBrown = canvas.color565(105, 62, 30);
                if (pl.itemUsed) {  // ecrasee apres la glissade
                    canvas.fillEllipse(ix, sy - 1, 10, 3, darkBrown);
                } else {
                    canvas.fillEllipse(ix, sy - 2, 9, 4, darkBrown);
                    canvas.fillEllipse(ix, sy - 6, 7, 4, brown);
                    canvas.fillEllipse(ix + 1, sy - 10, 4, 3, brown);
                    canvas.fillCircle(ix + 2, sy - 13, 2, darkBrown);
                    canvas.fillCircle(ix - 3, sy - 6, 1, C_AMBER);
                }
            }
        }
    }
    int playerSy = 240 - static_cast<int>(jumpY - jumpCamY);
    drawSprite(kSpeciesSprites[pet.species][stage()],
               static_cast<int>(jumpX), playerSy, 0, 42);
    fontTitle();
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setCursor(6, 2);
    canvas.printf("%d", gameScore);
    fontBody();
    canvas.setTextColor(C_DIM, C_BLACK);
    canvas.setTextDatum(top_right);
    canvas.drawString(String("HI ") + pet.hiJump, 131, 6);
    canvas.setTextDatum(top_left);
    if (millis() - gameStartMs < 3000)
        textCenter("Penche !", 44, C_AMBER, true);
    if (millis() < jumpFxUntilMs)  // effet ressort ou crotte
        textCenter(jumpFxKind == 1 ? "Boing !" : "Beurk !", 44,
                   jumpFxKind == 1 ? C_MINT : C_AMBER, true);
    fontBody();
    canvas.setTextColor(C_AMBER, C_BLACK);
    canvas.setTextDatum(middle_right);
    canvas.drawString("PWR sortir", 131, 229);
    canvas.setTextDatum(top_left);
    canvas.pushSprite(0, 0);
    return false;
}


// Missiles : petit vaisseau conceptuel en bas (soucoupe aux couleurs
// de l'espece, pas l'animal en entier, demande de Juju), aliens
// petits pour laisser de l'espace sur les cotes. Commande unique :
// pencher a gauche/droite (meme sens corrige que Sauts), tir
// automatique, aucun bouton, PWR court sort sans punition.
bool updateMissiles(float dt) {
    if (exitClicked()) { endGame(true); return true; }  // PWR jamais puni
    uint32_t now = millis();
    const float shipY = 208, lineY = 222;
    // Vaisseau : inclinaison seule, bien degage sur les cotes.
    shipX += tiltPortraitX() * 200 * dt;
    shipX = std::max(13.0f, std::min(122.0f, shipX));
    // Tir automatique a cadence reguliere, missiles fins.
    if (now >= nextShotMs) {
        nextShotMs = now + 280;
        shots.push_back({shipX, shipY - 10, false});
        beep(1500, 25);
    }
    // Formation : zigzag lateral, descente de plus en plus rapide
    // a chaque vague, jusqu'a l'inevitable.
    float descend = std::min(30.0f, 4.5f + wave * 1.6f);
    float zigSpeed = std::min(42.0f, 12.0f + wave * 3.0f);
    formOff += formDir * zigSpeed * dt;
    if (formOff > 10) { formOff = 10; formDir = -1; }
    if (formOff < -10) { formOff = -10; formDir = 1; }
    for (auto& a : aliens) if (a.alive) a.y += descend * dt;
    // Tirs ennemis a partir de la vague 2, de plus en plus frequents.
    if (wave >= 2 && now >= nextEnemyShotMs) {
        nextEnemyShotMs = now + std::max(520, 1500 - wave * 110) + random(500);
        std::vector<Alien*> alive;
        for (auto& a : aliens) if (a.alive) alive.push_back(&a);
        if (!alive.empty()) {
            Alien* a = alive[random(alive.size())];
            shots.push_back({a->x + formOff, a->y + 7, true});
            beep(420, 40);
        }
    }
    // Coeur bonus : tombe lentement du haut de temps en temps, a
    // attraper avec le vaisseau pour +1 vie (plafond 5).
    if (!bonusActive && now >= nextBonusMs && shipLives < 5) {
        bonusActive = true;
        bonusX = 18 + random(100);
        bonusY = 30;
    }
    if (bonusActive) {
        bonusY += 34 * dt;
        if (std::fabs(bonusX - shipX) < 15 && std::fabs(bonusY - shipY) < 13) {
            bonusActive = false;
            shipLives = std::min(5, shipLives + 1);
            nextBonusMs = now + 16000 + random(10000);
            beep(880, 70); beep(1320, 110);
        } else if (bonusY > lineY) {
            bonusActive = false;
            nextBonusMs = now + 12000 + random(8000);
        }
    }
    // Missiles et collisions.
    bool hurt = false;
    for (auto& sh : shots) {
        sh.y += (sh.enemy ? (95.0f + wave * 7.0f) : -270.0f) * dt;
        if (!sh.enemy) {
            for (auto& a : aliens) {
                if (!a.alive) continue;
                if (std::fabs(sh.x - (a.x + formOff)) < 8 &&
                    std::fabs(sh.y - a.y) < 8) {
                    sh.y = -50;  // missile consomme
                    if (--a.hp <= 0) {
                        a.alive = false;
                        gameScore += a.red ? 25 : 10;
                        booms.push_back({a.x + formOff, a.y, now + 260,
                                         a.red ? C_RED : C_MINT});
                        beep(980, 45);
                    } else {
                        beep(650, 35);  // rouge touche, encore un impact
                    }
                    break;
                }
            }
        } else if (now >= invulnUntilMs &&
                   std::fabs(sh.x - shipX) < 10 &&
                   std::fabs(sh.y - shipY) < 9) {
            sh.y = 300;
            hurt = true;
        }
    }
    shots.erase(std::remove_if(shots.begin(), shots.end(),
                               [](const Shot& sh) {
                                   return sh.y < -12 || sh.y > 252;
                               }),
                shots.end());
    booms.erase(std::remove_if(booms.begin(), booms.end(),
                               [now](const Boom& b) { return now > b.untilMs; }),
                booms.end());
    // Alien qui franchit la ligne du bas ou touche le vaisseau :
    // -1 vie, formation repoussee vers le haut pour ne pas enchainner.
    for (auto& a : aliens) {
        if (!a.alive) continue;
        bool crossed = a.y + 6 >= lineY;
        bool touched = std::fabs(a.x + formOff - shipX) < 14 &&
                       std::fabs(a.y - shipY) < 12;
        if (crossed || touched) {
            a.alive = false;
            booms.push_back({a.x + formOff, a.y, now + 320, C_RED});
            if (now >= invulnUntilMs) hurt = true;
            for (auto& o : aliens) if (o.alive) o.y -= 20;
            break;
        }
    }
    if (hurt) {
        shipLives--;
        invulnUntilMs = now + 1500;
        shots.erase(std::remove_if(shots.begin(), shots.end(),
                                   [](const Shot& sh) { return sh.enemy; }),
                    shots.end());
        beep(220, 140); beep(140, 220);
        if (shipLives <= 0) {
            if (gameScore < 50) gameLost = true;  // defaite rapide
            endGame();
            return true;
        }
    }
    // Vague nettoyee : bonus, vague suivante plus rapide et plus basse.
    bool anyAlive = false;
    for (auto& a : aliens) if (a.alive) anyAlive = true;
    if (!anyAlive) {
        gameScore += 50;
        wave++;
        shots.clear();
        spawnWave();
        beep(880, 70); beep(1175, 90); beep(1560, 120);
    }
    // ---- Dessin ----
    canvas.fillScreen(C_BLACK);
    for (int i = 0; i < 22; ++i)  // etoiles de fond
        canvas.drawPixel((i * 41) % 135, (i * 67 + (int)(now / 90)) % 240,
                         C_DIM);
    // Ligne de defense en bas.
    for (int x = 2; x < 133; x += 10)
        canvas.drawFastHLine(x, (int)lineY, 6, C_RED);
    // Aliens petits : corps, antennes, yeux, pattes.
    const uint16_t rowColors[3] = {C_MINT, C_BLUE, C_PINK};
    for (auto& a : aliens) {
        if (!a.alive) continue;
        int x = (int)(a.x + formOff), y = (int)a.y;
        uint16_t c = a.red ? C_RED : rowColors[std::max(0, std::min(2, (int)((a.y - 58) / 17) % 3))];
        canvas.drawLine(x - 4, y - 7, x - 6, y - 10, c);  // antennes
        canvas.drawLine(x + 4, y - 7, x + 6, y - 10, c);
        canvas.fillCircle(x - 6, y - 10, 1, c);
        canvas.fillCircle(x + 6, y - 10, 1, c);
        canvas.fillRoundRect(x - 7, y - 6, 14, 11, 4, c);  // corps
        if (a.red && a.hp == 1)  // rouge fissure apres un impact
            canvas.drawLine(x - 3, y - 5, x + 2, y + 4, C_BLACK);
        canvas.fillCircle(x - 3, y - 1, 2, C_BLACK);       // yeux
        canvas.fillCircle(x + 3, y - 1, 2, C_BLACK);
        canvas.drawFastHLine(x - 5, y + 7, 3, c);          // pattes
        canvas.drawFastHLine(x + 3, y + 7, 3, c);
    }
    // Explosions.
    for (auto& b : booms) {
        int x = (int)b.x, y = (int)b.y;
        drawStar(x, y, 8, b.color);
        canvas.fillCircle(x, y, 2, C_WHITE);
    }
    // Missiles fins : jaunes vers le haut, rouges vers le bas.
    for (auto& sh : shots) {
        int x = (int)sh.x, y = (int)sh.y;
        if (sh.enemy) {
            canvas.fillRect(x - 1, y - 4, 3, 8, C_RED);
            canvas.fillCircle(x, y + 5, 2, C_AMBER);
        } else {
            canvas.fillRect(x - 1, y - 4, 3, 8, C_AMBER);
            canvas.fillCircle(x, y - 5, 2, C_WHITE);
        }
    }
    // Coeur bonus qui tombe, bien distinct, halo clignotant.
    if (bonusActive) {
        if ((now / 220) % 2) canvas.drawCircle((int)bonusX, (int)bonusY, 12, C_PINK);
        drawHeart((int)bonusX, (int)bonusY - 4, 9, C_RED);
        canvas.fillCircle((int)bonusX - 3, (int)bonusY - 6, 2, C_WHITE);
    }
    // Petit vaisseau conceptuel : soucoupe aux couleurs de l'espece,
    // juste un dome, pas l'animal en entier. Clignote si invulnerable.
    if (now >= invulnUntilMs || (now / 130) % 2) {
        const uint16_t shipColors[kSpeciesCount] = {
            C_PINK, canvas.color565(240, 130, 60), C_WHITE,
            canvas.color565(250, 200, 90), canvas.color565(220, 140, 70),
            C_WHITE, C_PINK, C_DIM, C_BLUE,
            canvas.color565(240, 160, 80)};
        uint16_t sc = shipColors[pet.species];
        int x = (int)shipX, y = (int)shipY;
        canvas.fillEllipse(x, y - 4, 7, 6, C_BLUE);       // dome
        canvas.fillCircle(x, y - 5, 3, sc);               // tete suggeree
        canvas.fillEllipse(x, y + 2, 13, 5, sc);          // soucoupe
        canvas.fillEllipse(x, y + 4, 9, 3, C_DIM);
        canvas.fillCircle(x - 8, y + 2, 2, C_AMBER);      // hublots
        canvas.fillCircle(x, y + 3, 2, C_AMBER);
        canvas.fillCircle(x + 8, y + 2, 2, C_AMBER);
        if ((now / 90) % 2)  // flamme
            canvas.fillTriangle(x - 3, y + 7, x + 3, y + 7, x, y + 13,
                                C_AMBER);
    }
    // Score en gros, record et vies en coeurs en haut.
    fontTitle();
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setCursor(6, 2);
    canvas.printf("%d", gameScore);
    fontBody();
    canvas.setTextColor(C_DIM, C_BLACK);
    canvas.setTextDatum(top_right);
    canvas.drawString(String("HI ") + pet.hiMissiles, 131, 4);
    canvas.setTextDatum(top_left);
    for (int i = 0; i < shipLives; ++i)
        drawHeart(14 + i * 18, 34, 7, C_RED);
    fontBody();
    canvas.setTextColor(C_DIM, C_BLACK);
    canvas.setTextDatum(top_right);
    canvas.drawString(String("Vague ") + wave, 131, 30);
    canvas.setTextDatum(top_left);
    if (now < waveMsgUntilMs)
        textCenter(wave == 1 ? "Penche !" : "Vague !", 120, C_AMBER, true);
    fontBody();
    canvas.setTextColor(C_AMBER, C_BLACK);
    canvas.setTextDatum(middle_right);
    canvas.drawString("PWR sortir", 131, 232);
    canvas.setTextDatum(top_left);
    canvas.pushSprite(0, 0);
    return false;
}

// Tetris : plus aucune inclinaison (Juju la trouvait
// incontrolable), et PWR ne deplace plus (peu jouable au test).
// B seul deplace a droite (appui court immediat, maintenu =
// repetition) ; piece collee au bord droit + B = la piece
// complete reapparait collee au bord gauche, jamais de
// demi-piece, refuse si la pile occupe la destination. A tourne
// avec petits recalages contre les murs. Secouer franchement le
// stick declenche la chute rapide de la piece en cours (pas de
// verrouillage instantane : le delai au sol reste). PWR court
// sort du jeu sans punition, comme les autres jeux. Vitesse
// croissante
// tous les 10 lignes, score
// bonifie pour les lignes multiples. Affichage radicalement
// simple : bande du haut = score en tres gros + piece suivante,
// grille 10x20 en pleine largeur dessous, rien d'autre. Les
// aides de controle ne s'affichent qu'au lancement.
uint16_t tetrisColor(int piece) {
    switch (piece) {
        case 0: return canvas.color565(0, 220, 235);    // I cyan
        case 1: return canvas.color565(250, 210, 0);    // O jaune
        case 2: return canvas.color565(175, 85, 245);   // T violet
        case 3: return canvas.color565(60, 220, 90);    // S vert
        case 4: return canvas.color565(240, 60, 70);    // Z rouge
        case 5: return canvas.color565(60, 110, 250);   // J bleu
        default: return canvas.color565(250, 140, 30);  // L orange
    }
}

bool updateTetris(float dt) {
    uint32_t now = millis();

    // PWR appui court : sortie du jeu, jamais punie, comme les
    // autres jeux. L'appui long reste l'extinction materielle.
    if (exitClicked()) { endGame(true); return true; }

    // Deplacement horizontal : B seul, vers la droite. Appui
    // court = une colonne des l'appui, maintenu = repetition
    // toutes les 140 ms apres un premier delai de 320 ms.
    // Transfert au bord (demande de Juju) : si la piece est deja
    // collee au bord droit, B la transfere complete, collee au
    // bord gauche, a la meme hauteur, jamais de demi-piece. Si
    // la pile occupe la destination a gauche, le transfert est
    // refuse et la piece reste a droite (bip grave). Si la pile
    // bloque un deplacement normal avant le bord, rien ne bouge :
    // le transfert ne part que depuis le bord droit.
    auto tetrisMoveRight = [&]() {
        int minCx = 9, maxCx = -9;
        for (int i = 0; i < 4; ++i) {
            int cx, cy;
            tetrisCell(tetrisPiece, tetrisRot, i, cx, cy);
            minCx = std::min(minCx, cx);
            maxCx = std::max(maxCx, cx);
        }
        if (tetrisX + maxCx >= kTetrisCols - 1) {
            int wrapX = -minCx;  // cellule la plus a gauche en colonne 0
            if (!tetrisCollides(tetrisPiece, tetrisRot, wrapX,
                                tetrisY)) {
                tetrisX = wrapX;
                tetrisGroundedSinceMs = 0;  // bouger rouvre le delai
                beep(990, 30);  // transfert : bip plus aigu
            } else {
                beep(220, 40);  // pile a gauche : transfert refuse
            }
            return;
        }
        if (!tetrisCollides(tetrisPiece, tetrisRot, tetrisX + 1,
                            tetrisY)) {
            tetrisX += 1;
            tetrisGroundedSinceMs = 0;
            beep(700, 18);
        }
    };
    if (M5.BtnB.wasPressed()) {
        tetrisBPressed = true;
        tetrisNextRightMs = now + 320;
        tetrisMoveRight();
    } else if (tetrisBPressed && M5.BtnB.isPressed()) {
        if (now >= tetrisNextRightMs) {
            tetrisMoveRight();
            tetrisNextRightMs = now + 140;
        }
    }
    if (M5.BtnB.wasReleased()) tetrisBPressed = false;

    // Secousse franche = chute rapide de la piece en cours.
    // Seuil haut : norme d'acceleration > 2,2 g (au repos 1 g,
    // jouer normalement reste tres en dessous). Anti-rebond :
    // re-armement seulement quand la norme retombe sous 1,4 g,
    // delai de 900 ms entre deux secousses, et secousses ignorees
    // 500 ms apres l'apparition d'une piece, donc une secousse ne
    // peut pas enclencher la chute de la piece suivante.
    {
        float ax, ay, az;
        if (M5.Imu.getAccel(&ax, &ay, &az)) {
            float norm = sqrtf(ax * ax + ay * ay + az * az);
            if (norm < 1.4f) tetrisShakeArmed = true;
            if (tetrisShakeArmed && norm > 2.2f &&
                now >= tetrisShakeCooldownMs &&
                now >= tetrisShakeIgnoreMs && !tetrisFastDrop) {
                tetrisFastDrop = true;
                tetrisShakeArmed = false;
                tetrisShakeCooldownMs = now + 900;
                tetrisFallAccumMs = 0;
                beep(520, 35);
            }
        }
    }

    // A : rotation horaire, avec recalages simples contre les murs
    // et le sol pour ne pas rester coince.
    if (M5.BtnA.wasPressed()) {
        int newRot = (tetrisRot + 1) & 3;
        static const int kKicks[6][2] = {{0, 0}, {-1, 0}, {1, 0},
                                         {-2, 0}, {2, 0}, {0, -1}};
        for (auto& k : kKicks) {
            if (!tetrisCollides(tetrisPiece, newRot,
                                tetrisX + k[0], tetrisY + k[1])) {
                tetrisRot = newRot;
                tetrisX += k[0];
                tetrisY += k[1];
                tetrisGroundedSinceMs = 0;
                beep(880, 25);
                break;
            }
        }
    }

    // Chute : intervalle selon le niveau (10 lignes par niveau).
    // Secousse : 40 ms par ligne pour la piece en cours, mais le
    // delai de verrouillage au sol (450 ms) reste, donc on peut
    // encore glisser/tourner a l'arrivee, pas de pose brutale.
    int level = tetrisLevel();
    float intervalMs = std::max(90.0f, 800.0f - (level - 1) * 65.0f);
    if (tetrisFastDrop) intervalMs = std::min(intervalMs, 40.0f);
    tetrisFallAccumMs += dt * 1000.0f;
    while (tetrisFallAccumMs >= intervalMs) {
        tetrisFallAccumMs -= intervalMs;
        if (!tetrisCollides(tetrisPiece, tetrisRot, tetrisX, tetrisY + 1)) {
            tetrisY++;
            tetrisGroundedSinceMs = 0;
        } else {
            tetrisFallAccumMs = 0;
            break;
        }
    }
    // Pose : petit delai au sol pour glisser/rotater au dernier
    // moment, puis la piece se verrouille.
    if (tetrisCollides(tetrisPiece, tetrisRot, tetrisX, tetrisY + 1)) {
        if (tetrisGroundedSinceMs == 0) tetrisGroundedSinceMs = now;
        if (now - tetrisGroundedSinceMs >= 450) {
            for (int i = 0; i < 4; ++i) {
                int cx, cy;
                tetrisCell(tetrisPiece, tetrisRot, i, cx, cy);
                int x = tetrisX + cx, y = tetrisY + cy;
                if (y < 0) {  // pile jusqu'en haut : partie terminee
                    if (gameScore < 300 && tetrisLines < 2)
                        gameLost = true;  // defaite tres rapide
                    endGame();
                    return true;
                }
                tetrisBoard[y][x] = static_cast<int8_t>(tetrisPiece);
            }
            beep(330, 45);
            // Lignes completes : score bonifie selon le nombre.
            int cleared = 0;
            for (int y = kTetrisRows - 1; y >= 0; --y) {
                bool full = true;
                for (int x = 0; x < kTetrisCols; ++x)
                    if (tetrisBoard[y][x] < 0) full = false;
                if (!full) continue;
                cleared++;
                for (int yy = y; yy > 0; --yy)
                    for (int x = 0; x < kTetrisCols; ++x)
                        tetrisBoard[yy][x] = tetrisBoard[yy - 1][x];
                for (int x = 0; x < kTetrisCols; ++x)
                    tetrisBoard[0][x] = -1;
                y++;  // reexaminer la ligne descendue
            }
            if (cleared > 0) {
                static const int kLineScore[5] = {0, 100, 300, 500, 800};
                gameScore += kLineScore[cleared] * level;
                tetrisLines += cleared;
                beep(990, 60); beep(1320, 80);
                if (cleared == 4) beep(1760, 140);  // Tetris !
            }
            if (!tetrisSpawn()) {  // plus de place pour la suivante
                if (gameScore < 300 && tetrisLines < 2)
                    gameLost = true;
                endGame();
                return true;
            }
        }
    } else {
        tetrisGroundedSinceMs = 0;
    }

    // ---- Dessin : bande du haut + grille pleine largeur ----
    canvas.fillScreen(C_BLACK);
    const int gridX = 2, gridY = 40, cellW = 13, cellH = 10;
    // Score seul, en tres gros, a gauche de la bande.
    fontTitle();
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setTextDatum(middle_left);
    canvas.drawString(String(gameScore), 4, 20);
    canvas.setTextDatum(top_left);
    // Piece suivante dans la meme bande, a droite, sans libelle.
    {
        int minX = 9, maxX = -9, minY = 9, maxY = -9;
        for (int i = 0; i < 4; ++i) {
            int cx, cy;
            tetrisCell(tetrisNext, 0, i, cx, cy);
            minX = std::min(minX, cx); maxX = std::max(maxX, cx);
            minY = std::min(minY, cy); maxY = std::max(maxY, cy);
        }
        const int mini = 8;
        int ox = 112 - (maxX - minX + 1) * mini / 2;
        int oy = 20 - (maxY - minY + 1) * mini / 2;
        for (int i = 0; i < 4; ++i) {
            int cx, cy;
            tetrisCell(tetrisNext, 0, i, cx, cy);
            int x = ox + (cx - minX) * mini;
            int y = oy + (cy - minY) * mini;
            canvas.fillRect(x + 1, y + 1, mini - 2, mini - 2,
                            tetrisColor(tetrisNext));
        }
    }
    canvas.drawFastHLine(0, 39, 135, C_DIM);
    // Grille : fond quadrille discret, cases pleines avec relief.
    uint16_t gridLine = canvas.color565(35, 40, 48);
    for (int x = 0; x <= kTetrisCols; ++x)
        canvas.drawFastVLine(gridX + x * cellW, gridY,
                             kTetrisRows * cellH, gridLine);
    for (int y = 0; y <= kTetrisRows; ++y)
        canvas.drawFastHLine(gridX, gridY + y * cellH,
                             kTetrisCols * cellW, gridLine);
    auto drawCell = [&](int bx, int by, uint16_t color, bool ghost) {
        if (by < 0) return;
        int x = gridX + bx * cellW, y = gridY + by * cellH;
        if (ghost) {
            canvas.drawRect(x + 1, y + 1, cellW - 2, cellH - 2, color);
        } else {
            canvas.fillRect(x + 1, y + 1, cellW - 2, cellH - 2, color);
            canvas.drawFastHLine(x + 2, y + 2, cellW - 4, C_WHITE);
        }
    };
    for (int y = 0; y < kTetrisRows; ++y)
        for (int x = 0; x < kTetrisCols; ++x)
            if (tetrisBoard[y][x] >= 0)
                drawCell(x, y, tetrisColor(tetrisBoard[y][x]), false);
    // Fantome d'atterrissage, puis piece en chute.
    int ghostY = tetrisY;
    while (!tetrisCollides(tetrisPiece, tetrisRot, tetrisX, ghostY + 1))
        ghostY++;
    if (ghostY > tetrisY)
        for (int i = 0; i < 4; ++i) {
            int cx, cy;
            tetrisCell(tetrisPiece, tetrisRot, i, cx, cy);
            drawCell(tetrisX + cx, ghostY + cy,
                     tetrisColor(tetrisPiece), true);
        }
    for (int i = 0; i < 4; ++i) {
        int cx, cy;
        tetrisCell(tetrisPiece, tetrisRot, i, cx, cy);
        drawCell(tetrisX + cx, tetrisY + cy,
                 tetrisColor(tetrisPiece), false);
    }
    // Aides de controle : seulement au lancement, puis disparues.
    if (now < tetrisHelpUntilMs) {
        canvas.fillRoundRect(4, 74, 127, 112, 10, C_BLACK);
        canvas.drawRoundRect(4, 74, 127, 112, 10, C_AMBER);
        // Font4 a 0,75, lignes courtes : tout tient dans l'encadre
        // ("A tourner" a 0,85 remplissait deja la largeur).
        fontTitle();
        canvas.setTextSize(0.75f);
        canvas.setTextDatum(middle_center);
        canvas.setTextColor(C_AMBER, C_BLACK);
        canvas.drawString("B droite", 67, 92);
        canvas.setTextColor(C_WHITE, C_BLACK);
        canvas.drawString("bord=gauche", 67, 116);
        canvas.drawString("A tourner", 67, 140);
        canvas.drawString("Secoue chute", 67, 164);
        canvas.setTextSize(1);
        canvas.setTextDatum(top_left);
    }
    canvas.pushSprite(0, 0);
    return false;
}


// ---------- Calcul eclair (portrait, debloque au stade enfant) ----------
// Operation en tres gros, quatre reponses, pencher a gauche/droite
// par crans pour choisir (B en secours), A pour valider, barre de
// temps qui se resserre avec les bonnes reponses. Trois erreurs
// (mauvaise reponse ou temps ecoule) terminent la partie. Le
// niveau suit l'age de l'enfant regle dans les Parametres, jamais
// affiche ici : 4-6 ans additions jusqu'a 10 ; 7-8 ans additions
// et soustractions jusqu'a 100 et debut des tables ; 9-12 ans
// multiplications, divisions exactes et operations plus corsees ;
// 13-15 ans multiplications a deux chiffres, grandes divisions
// exactes, additions/soustractions jusqu'a 1000, carres,
// pourcentages de nombres ronds et operations en deux etapes.
int calcA = 0, calcB = 0, calcAnswer = 0;
char calcOp = '+';
char calcQuestion[24] = "";  // texte affiche, formats ado inclus
int calcChoices[4] = {0, 0, 0, 0};
int calcSelected = 1;
int calcLives = 3, calcCorrect = 0;
uint32_t calcQuestionStartMs = 0, calcQuestionLimitMs = 10000;
uint32_t calcFeedbackUntilMs = 0;
int calcFeedback = 0;  // 0 aucun, 1 juste, 2 faux/temps ecoule
int calcTiltDir = 0;
uint32_t calcNextTiltMs = 0;

int calcRand(int lo, int hi) {  // inclusif
    return lo + static_cast<int>(random(hi - lo + 1));
}

void newCalcQuestion() {
    int band = childAge <= 6 ? 0 : childAge <= 8 ? 1 : childAge <= 12 ? 2 : 3;
    if (band == 0) {
        calcOp = '+';
        calcA = calcRand(1, 9);
        calcB = calcRand(1, 10 - calcA);  // somme <= 10
        calcAnswer = calcA + calcB;
    } else if (band == 1) {
        int kind = calcRand(0, 2);
        if (kind == 0) {
            calcOp = '+';
            calcA = calcRand(6, 89);
            calcB = calcRand(4, 100 - calcA);  // somme <= 100
            calcAnswer = calcA + calcB;
        } else if (kind == 1) {
            calcOp = '-';
            calcA = calcRand(11, 100);
            calcB = calcRand(3, calcA - 1);  // jamais negatif
            calcAnswer = calcA - calcB;
        } else {
            calcOp = 'x';  // debut des tables
            calcA = calcRand(2, 5);
            calcB = calcRand(2, 9);
            calcAnswer = calcA * calcB;
        }
    } else if (band == 2) {
        int kind = calcRand(0, 3);
        if (kind == 0) {
            calcOp = 'x';
            calcA = calcRand(3, 12);
            calcB = calcRand(3, 12);
            calcAnswer = calcA * calcB;
        } else if (kind == 1) {
            calcOp = ':';  // division exacte par construction
            calcB = calcRand(2, 12);
            calcAnswer = calcRand(3, 12);
            calcA = calcB * calcAnswer;
        } else if (kind == 2) {
            calcOp = '+';
            calcA = calcRand(37, 489);
            calcB = calcRand(28, 500 - calcA);
            calcAnswer = calcA + calcB;
        } else {
            calcOp = '-';
            calcA = calcRand(63, 500);
            calcB = calcRand(27, calcA - 5);
            calcAnswer = calcA - calcB;
        }
    } else {
        // Tranche ado 13-15 ans (demande de Juju) : calcul mental
        // plus corse mais toujours faisable de tete, reponses
        // entieres, texte court pour rester en tres gros.
        int kind = calcRand(0, 6);
        if (kind == 0) {
            calcOp = 'x';  // deux chiffres par un chiffre
            calcA = calcRand(13, 49);
            calcB = calcRand(3, 9);
            calcAnswer = calcA * calcB;
        } else if (kind == 1) {
            calcOp = ':';  // grande division exacte
            calcB = calcRand(3, 15);
            calcAnswer = calcRand(11, 35);
            calcA = calcB * calcAnswer;
        } else if (kind == 2) {
            calcOp = '+';  // jusqu'a 1000
            calcA = calcRand(137, 849);
            calcB = calcRand(58, 1000 - calcA);
            calcAnswer = calcA + calcB;
        } else if (kind == 3) {
            calcOp = '-';  // jusqu'a 1000, jamais negatif
            calcA = calcRand(213, 1000);
            calcB = calcRand(67, calcA - 25);
            calcAnswer = calcA - calcB;
        } else if (kind == 4) {
            calcOp = '^';  // carre simple, affiche "9^2 = ?"
            calcA = calcRand(6, 20);
            calcB = 2;
            calcAnswer = calcA * calcA;
        } else if (kind == 5) {
            // Pourcentage simple d'un nombre rond, reponse entiere.
            static const int kPct[] = {10, 20, 25, 50, 75};
            calcOp = '%';
            calcA = kPct[calcRand(0, 4)];
            calcB = calcRand(2, 20) * 20;  // 40 a 400, multiple de 20
            calcAnswer = calcA * calcB / 100;
        } else {
            // Deux etapes courtes, parentheses pour la priorite :
            // "(7 x 8) + 5 = ?" ou "(9 x 6) - 13 = ?".
            calcOp = calcRand(0, 1) ? '+' : '-';
            calcA = calcRand(3, 12);
            calcB = calcRand(3, 9);
            int prod = calcA * calcB;
            int c = calcOp == '+' ? calcRand(4, 30)
                                  : calcRand(4, prod - 5);
            calcAnswer = calcOp == '+' ? prod + c : prod - c;
            snprintf(calcQuestion, sizeof(calcQuestion),
                     "(%d x %d) %c %d = ?", calcA, calcB, calcOp, c);
        }
        if (kind == 4)
            snprintf(calcQuestion, sizeof(calcQuestion),
                     "%d^2 = ?", calcA);
        else if (kind == 5)
            snprintf(calcQuestion, sizeof(calcQuestion),
                     "%d%% de %d = ?", calcA, calcB);
        else if (kind != 6)
            snprintf(calcQuestion, sizeof(calcQuestion),
                     "%d %c %d = ?", calcA, calcOp, calcB);
    }
    if (band < 3)
        snprintf(calcQuestion, sizeof(calcQuestion),
                 "%d %c %d = ?", calcA, calcOp, calcB);
    // Trois reponses fausses plausibles, distinctes et jamais
    // negatives. Les ecarts grandissent avec la tranche d'age :
    // petites erreurs de comptage chez les petits, erreurs de
    // retenue, de table ou de dizaine/centaine chez les grands.
    int wrong[3];
    int found = 0;
    static const int kOffsets[4][16] = {
        {1, -1, 2, -2, 3, -3, 4, -4, 5, -5, 6, -6, 7, -7, 8, -8},
        {1, -1, 2, -2, 10, -10, 3, -3, 5, -5, 20, -20, 4, -4, 9, -9},
        {1, -1, 2, -2, 10, -10, 20, -20, 5, -5, 100, -100, 3, -3, 9, -9},
        {1, -1, 2, -2, 10, -10, 20, -20, 50, -50, 100, -100, 5, -5, 9, -9},
    };
    int start = calcRand(0, 15);
    for (int i = 0; i < 16 && found < 3; ++i) {
        int cand = calcAnswer + kOffsets[band][(start + i) % 16];
        if (cand < 0 || cand == calcAnswer) continue;
        bool duplicate = false;
        for (int j = 0; j < found; ++j)
            if (cand == wrong[j]) duplicate = true;
        if (!duplicate) wrong[found++] = cand;
    }
    for (int extra = 11; found < 3; extra += 7) {
        int cand = calcAnswer + extra;
        bool duplicate = false;
        for (int j = 0; j < found; ++j)
            if (cand == wrong[j]) duplicate = true;
        if (!duplicate) wrong[found++] = cand;
    }
    // Position de la bonne reponse uniformement aleatoire parmi
    // les 4. Selection initiale tiree independamment parmi les
    // 3 mauvaises positions : jamais sur la bonne reponse au
    // depart, pour obliger a reflechir et a naviguer.
    int pos = calcRand(0, 3);
    int wi = 0;
    for (int i = 0; i < 4; ++i)
        calcChoices[i] = (i == pos) ? calcAnswer : wrong[wi++];
    int wrongPos[3];
    int wp = 0;
    for (int i = 0; i < 4; ++i)
        if (i != pos) wrongPos[wp++] = i;
    calcSelected = wrongPos[calcRand(0, 2)];
    // Temps par question : plus court pour les grands, et il se
    // resserre a chaque bonne reponse, avec un plancher jouable.
    // Tranche ado : operations plus longues, temps plus genereux.
    int baseMs = band == 0 ? 12000 : band == 1 ? 10000
                 : band == 2 ? 8000 : 12000;
    int floorMs = band == 0 ? 6000 : band == 1 ? 5000
                  : band == 2 ? 4000 : 7000;
    calcQuestionLimitMs = static_cast<uint32_t>(
        std::max(floorMs, baseMs - calcCorrect * 300));
    calcQuestionStartMs = millis();
    calcFeedback = 0;
    calcTiltDir = 0;
}

void resetCalcul() {
    calcLives = 3;
    calcCorrect = 0;
    newCalcQuestion();
}

bool updateCalcul(float dt) {
    (void)dt;
    if (exitClicked()) { endGame(true); return true; }  // PWR jamais puni
    uint32_t now = millis();
    if (calcFeedback != 0) {
        if (now >= calcFeedbackUntilMs) {
            if (calcLives <= 0) {
                if (calcCorrect < 3) gameLost = true;
                endGame();
                return true;
            }
            newCalcQuestion();
        }
    } else {
        // Pencher a gauche/droite par crans pour choisir la
        // reponse, B en secours pour passer a la suivante.
        float tilt = tiltPortraitX();
        int dir = tilt > 0.28f ? 1 : tilt < -0.28f ? -1 : 0;
        if (dir == 0 && calcTiltDir != 0 && std::fabs(tilt) > 0.18f)
            dir = calcTiltDir;
        if (dir != calcTiltDir) {
            calcTiltDir = dir;
            calcNextTiltMs = now;
        }
        if (calcTiltDir != 0 && now >= calcNextTiltMs) {
            int next = calcSelected + calcTiltDir;
            if (next >= 0 && next <= 3) {
                calcSelected = next;
                beep(700, 15);
            }
            calcNextTiltMs = now + 240;
        }
        if (M5.BtnB.wasPressed()) {
            calcSelected = (calcSelected + 1) % 4;
            beep(700, 15);
        }
        bool timeout = now - calcQuestionStartMs >= calcQuestionLimitMs;
        if (M5.BtnA.wasPressed() || timeout) {
            bool ok = !timeout &&
                      calcChoices[calcSelected] == calcAnswer;
            if (ok) {
                calcCorrect++;
                uint32_t elapsed = now - calcQuestionStartMs;
                int bonus = static_cast<int>(
                    10 * (calcQuestionLimitMs - elapsed) /
                    calcQuestionLimitMs);
                gameScore += 10 + bonus;
                calcFeedback = 1;
                beep(990, 60); beep(1320, 80);
            } else {
                calcLives--;
                calcFeedback = 2;
                beep(220, 140);
            }
            calcFeedbackUntilMs = now + 900;
        }
    }
    // Dessin portrait, comme la maquette validee, sans age affiche.
    canvas.fillScreen(C_BLACK);
    for (int i = 0; i < 3; ++i)
        drawHeart(12 + i * 15, 13, 6,
                  i < calcLives ? C_RED
                                : canvas.color565(70, 70, 75));
    fontTitle();
    canvas.setTextSize(0.75f);
    canvas.setTextColor(C_BLUE, C_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString("Calcul", 76, 15);
    canvas.setTextDatum(top_left);
    canvas.setTextSize(1);
    fontBody();
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setTextDatum(middle_right);
    canvas.drawString(String(gameScore), 131, 15);
    canvas.setTextDatum(top_left);
    // Barre de temps restante.
    uint32_t elapsed = now - calcQuestionStartMs;
    float frac = calcFeedback != 0 ? 0.0f
                 : 1.0f - std::min(1.0f, static_cast<float>(elapsed) /
                                              calcQuestionLimitMs);
    canvas.drawRoundRect(10, 30, 115, 9, 4, C_DIM);
    if (frac > 0)
        canvas.fillRoundRect(11, 31, static_cast<int>(113 * frac), 7, 3,
                             frac > 0.3f ? canvas.color565(95, 220, 130)
                                         : C_RED);
    // Operation en tres gros, reduite si elle est longue.
    fontTitle();
    float qScale = strlen(calcQuestion) <= 9 ? 1.0f : 0.8f;
    canvas.setTextSize(qScale);
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString(calcQuestion, 67, 58);
    canvas.setTextDatum(top_left);
    canvas.setTextSize(1);
    // Quatre reponses en cartes, selection verte. Hauteur reduite
    // juste assez pour tenir en portrait sans reduire les chiffres,
    // qui restent en Font4 pleine taille.
    for (int i = 0; i < 4; ++i) {
        int y = 76 + i * 36;
        bool sel = i == calcSelected;
        uint16_t bg = canvas.color565(28, 28, 34);
        uint16_t border = C_DIM;
        uint16_t fg = C_WHITE;
        if (calcFeedback != 0 &&
            calcChoices[i] == calcAnswer) {
            bg = canvas.color565(20, 55, 32);
            border = canvas.color565(95, 220, 130);
            fg = border;
        } else if (calcFeedback == 2 && sel) {
            bg = canvas.color565(60, 22, 26);
            border = C_RED;
            fg = C_RED;
        } else if (sel) {
            bg = canvas.color565(20, 55, 32);
            border = canvas.color565(95, 220, 130);
            fg = border;
        }
        canvas.fillRoundRect(22, y, 91, 31, 8, bg);
        canvas.drawRoundRect(22, y, 91, 31, 8, border);
        if (sel || (calcFeedback != 0 &&
                    calcChoices[i] == calcAnswer)) {
            canvas.drawRoundRect(23, y + 1, 89, 29, 7, border);
            canvas.drawRoundRect(24, y + 2, 87, 27, 6, border);
        }
        fontTitle();
        canvas.setTextColor(fg, bg);
        canvas.setTextDatum(middle_center);
        canvas.drawString(String(calcChoices[i]), 67, y + 16);
        canvas.setTextDatum(top_left);
    }
    fontBody();
    canvas.setTextColor(C_DIM, C_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString("Penche   A ok", 67, 228);
    canvas.setTextDatum(top_left);
    canvas.pushSprite(0, 0);
    return false;
}


// ---------- Mot mystere (paysage, debloque au stade bebe) ----------
// Mot a trous en tres gros sur la largeur, boutons uniquement :
// B court = lettre suivante, B maintenu = defilement rapide,
// A court = proposer, A maintenu = reculer, lettres deja
// essayees sautees, 8 erreurs en coeurs par mot. Aucun point pour
// une lettre trouvee : les points ne tombent qu'au mot complet
// (20 par lettre + 15 par tranche de difficulte + 6 par coeur
// restant). Mots trouves enchaines, score cumule ; mot perdu =
// zero point pour ce mot, mot revele puis fin de partie. Niveau
// selon l'age regle dans les Parametres, jamais
// affiche ici. Mots francais sans accents, concrets pour enfants.
const char* const kWordsSmall[] = {
    "CHAT", "LUNE", "PAIN", "LAIT", "OEUF", "LOUP", "OURS",
    "LION", "VELO", "MER", "LAC", "PONT", "RUE", "PARC",
    "MAIN", "PIED", "NEZ", "DENT", "ROBE", "JUPE", "LIT",
    "BOL", "CLE", "SAC", "AUTO", "MOTO", "POIS", "RIZ",
    "THE", "JUS", "MUR", "SOL", "TOIT", "JEU", "DES",
    "COR", "BEC", "AILE", "POIL", "BRAS", "TETE", "YEUX",
    "BLEU", "ROSE", "VERT", "NOIR", "GRIS", "BOIS", "VENT",
    "FEU", "EAU", "SEL", "MIEL", "NOIX", "PATE", "BLE",
    "MAIS", "FEVE", "NID", "FER",
};
const char* const kWordsMid[] = {
    "CHIEN", "LAPIN", "PECHE", "PRUNE", "SUCRE", "ECOLE", "AVION",
    "TRAIN", "ROBOT", "NUAGE", "PLUIE", "NEIGE", "SOMBRES", "PLAGE",
    "LIVRE", "TABLE", "PORTE", "FLEUR", "ARBRE", "POMME", "POIRE",
    "MELON", "ZEBRE", "PANDA", "KOALA", "TIGRE", "SINGE", "VACHE",
    "POULE", "LOUP", "OURS", "LION", "CHAT", "LUNE", "BOTTE",
    "BALLE", "HERBE", "PLUME", "SABLE",
    "LAMPE", "SAVON", "TASSE", "VERRE", "DINDE", "CYGNE", "HIBOU", "AIGLE", "PIZZA", "PATES", "SOUPE", "STEAK", "OCEAN", "VAGUE",
};
const char* const kWordsBig[] = {
    "ELEPHANT", "GIRAFE", "PINGOUIN", "DAUPHIN", "BALEINE", "REQUIN", "PIEUVRE",
    "HOMARD", "ESCARGOT", "CHENILLE", "CHOCOLAT", "BAGUETTE", "FROMAGE", "YAOURT",
    "NOISETTE", "AMANDE", "MONTAGNE", "VOLCANS", "CASCADE", "GLACIER", "PRAIRIE",
    "VALLEE", "CHATEAU", "MOULIN", "PYRAMIDE", "THEATRE", "CINEMA", "CIRQUE",
    "GUITARE", "VIOLON", "TAMBOUR", "TONNERRE", "ECLAIR", "PLANETE", "GALAXIE",
    "POMPIER", "MEDECIN", "MAITRE", "JARDIN", "FENETRE", "ESCALIER", "CUISINE",
    "CHAMBRE", "CARTABLE", "PAPILLON", "ARAIGNEE", "HERISSON", "ECUREUIL", "BISCUIT",
};
const char* const kWordsTeen[] = {
    "LIBERTE", "JUSTICE", "COURAGE", "MYSTERE", "HORIZON", "SILENCE",
    "MEMOIRE", "MUSIQUE", "SCIENCE", "AVENTURE", "HISTOIRE", "VICTOIRE",
    "CULTURE", "NATUREL", "HUMAINE", "PATIENCE", "CONFIANT", "ESPOIRS",
    "BONHEUR", "REGRETS", "COLERES", "SURPRISE", "EMOTION", "PASSION",
    "FORTUNE", "DESTINS", "ENIGMES", "SECRETS", "LEGENDE", "UNIVERS",
    "GRAVITE", "CLIMATS", "MARINES", "MONTAGNE", "RIVIERE", "SOMBRES",
    "DESERTS", "VOLCANS", "TEMPETE", "ECLIPSE", "COMETES", "ETOILES",
    "LUMIERE", "TENEBRES", "MIRACLE", "PRODIGE", "TRESORS", "VOYAGES",
    "EXPLORER", "DECOUVRE",
};
constexpr int kWordsSmallCount =
    sizeof(kWordsSmall) / sizeof(kWordsSmall[0]);
constexpr int kWordsMidCount = sizeof(kWordsMid) / sizeof(kWordsMid[0]);
constexpr int kWordsBigCount = sizeof(kWordsBig) / sizeof(kWordsBig[0]);
constexpr int kWordsTeenCount = sizeof(kWordsTeen) / sizeof(kWordsTeen[0]);

constexpr int kWordMaxErrors = 8;  // coeurs par mot
const char* wordText = "CHAT";
int wordBand = 0, wordIndex = -1, lastWordIndex = -1, lastWordBand = -1;
bool wordGuessed[26] = {};
int wordErrors = 0, wordFoundCount = 0;
int wordLetter = 4;  // E, lettre frequente pour commencer
bool wordAPressed = false, wordAConsumed = false;
bool wordBPressed = false;
bool wordIgnoreARelease = false, wordIgnoreBRelease = false;
uint32_t wordAPressMs = 0, wordBPressMs = 0;
uint32_t wordNextBackMs = 0, wordNextForwardMs = 0;
uint32_t wordFeedbackUntilMs = 0;
int wordFeedback = 0;  // 0 aucun, 1 mot trouve, 2 mot perdu revele
int wordLastPoints = 0;  // points du mot qui vient de se terminer

bool wordComplete() {
    for (const char* p = wordText; *p; ++p)
        if (!wordGuessed[*p - 'A']) return false;
    return true;
}

void newWord() {
    wordBand = childAge <= 6 ? 0 : childAge <= 8 ? 1
               : childAge <= 12 ? 2 : 3;
    const char* const* list = wordBand == 0 ? kWordsSmall
                              : wordBand == 1 ? kWordsMid
                              : wordBand == 2 ? kWordsBig : kWordsTeen;
    int count = wordBand == 0 ? kWordsSmallCount
                : wordBand == 1 ? kWordsMidCount
                : wordBand == 2 ? kWordsBigCount : kWordsTeenCount;
    // Tirage sans repetition immediate du meme mot.
    int idx = calcRand(0, count - 1);
    int guard = 0;
    while (wordBand == lastWordBand && idx == lastWordIndex &&
           guard++ < 20)
        idx = calcRand(0, count - 1);
    wordIndex = idx;
    lastWordIndex = idx;
    lastWordBand = wordBand;
    wordText = list[idx];
    for (int i = 0; i < 26; ++i) wordGuessed[i] = false;
    wordErrors = 0;
    wordLetter = 4;
    wordAPressed = wordAConsumed = wordBPressed = false;
    wordFeedback = 0;
    wordLastPoints = 0;
}

void resetWord() {
    wordFoundCount = 0;
    newWord();
    // Le bouton qui a servi a lancer le jeu ne doit rien declencher.
    wordIgnoreARelease = M5.BtnA.isPressed();
    wordIgnoreBRelease = M5.BtnB.isPressed();
}

void moveWordLetter(int dir) {
    for (int step = 0; step < 26; ++step) {
        wordLetter = (wordLetter + dir + 26) % 26;
        if (!wordGuessed[wordLetter]) break;
    }
    beep(dir > 0 ? 700 : 620, 15);
}

bool updateWord(float dt) {
    (void)dt;
    if (exitClicked()) { endGame(true); return true; }  // PWR jamais puni
    uint32_t now = millis();
    if (wordFeedback != 0) {
        if (now >= wordFeedbackUntilMs) {
            if (wordFeedback == 2) {
                if (wordFoundCount == 0) gameLost = true;
                endGame();
                return true;
            }
            newWord();
        }
    } else {
        // Boutons uniquement, plus aucune inclinaison.
        // B court : lettre suivante des l'appui. B maintenu plus
        // de 450 ms : defilement rapide toutes les 110 ms.
        // A court : proposer au relachement. A maintenu plus de
        // 450 ms : reculer (repetition toutes les 160 ms), et le
        // relachement ne propose alors rien. Un appui ne peut donc
        // jamais declencher deux actions.
        if (wordIgnoreBRelease) {
            if (!M5.BtnB.isPressed()) wordIgnoreBRelease = false;
        } else if (M5.BtnB.wasPressed()) {
            wordBPressed = true;
            wordBPressMs = now;
            wordNextForwardMs = now + 450;
            moveWordLetter(1);
        } else if (wordBPressed && M5.BtnB.isPressed() &&
                   now >= wordNextForwardMs) {
            moveWordLetter(1);
            wordNextForwardMs = now + 110;
        }
        if (M5.BtnB.wasReleased()) wordBPressed = false;

        bool propose = false;
        if (wordIgnoreARelease) {
            if (!M5.BtnA.isPressed()) wordIgnoreARelease = false;
        } else if (M5.BtnA.wasPressed()) {
            wordAPressed = true;
            wordAConsumed = false;
            wordAPressMs = now;
            wordNextBackMs = now + 450;
        } else if (wordAPressed && M5.BtnA.isPressed() &&
                   now >= wordNextBackMs) {
            moveWordLetter(-1);
            wordAConsumed = true;
            wordNextBackMs = now + 160;
        }
        if (M5.BtnA.wasReleased()) {
            if (wordAPressed && !wordAConsumed) propose = true;
            wordAPressed = false;
            wordAConsumed = false;
        }
        if (propose && !wordGuessed[wordLetter]) {
            wordGuessed[wordLetter] = true;
            int hits = 0;
            for (const char* p = wordText; *p; ++p)
                if (*p - 'A' == wordLetter) hits++;
            if (hits > 0) {
                // Une lettre trouvee ne rapporte aucun point : seul
                // le mot complet paie, selon sa longueur, la
                // tranche de difficulte et les coeurs restants.
                beep(990, 60);
                if (wordComplete()) {
                    wordFoundCount++;
                    wordLastPoints = 20 * static_cast<int>(strlen(wordText)) +
                                     15 * wordBand +
                                     6 * (kWordMaxErrors - wordErrors);
                    gameScore += wordLastPoints;
                    wordFeedback = 1;
                    wordFeedbackUntilMs = now + 1800;
                    beep(1175, 90); beep(1568, 120);
                }
            } else {
                wordErrors++;
                beep(220, 140);
                if (wordErrors >= kWordMaxErrors) {
                    // Mot perdu : zero point pour ce mot, le score
                    // des mots complets precedents est conserve.
                    wordLastPoints = 0;
                    wordFeedback = 2;  // mot revele avant la fin
                    wordFeedbackUntilMs = now + 2600;
                }
            }
            // Avancer jusqu'a une lettre pas encore essayee.
            for (int step = 0; step < 26 && wordGuessed[wordLetter];
                 ++step)
                wordLetter = (wordLetter + 1) % 26;
        }
    }
    // Dessin paysage, comme la maquette validee, sans age affiche.
    canvas.fillScreen(C_BLACK);
    fontTitle();
    canvas.setTextSize(0.75f);
    canvas.setTextColor(C_PINK, C_BLACK);
    canvas.setTextDatum(middle_left);
    canvas.drawString("Mot", 6, 15);
    canvas.setTextDatum(top_left);
    canvas.setTextSize(1);
    fontBody();
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString(String(gameScore), 88, 15);
    canvas.setTextDatum(top_left);
    // 8 coeurs serres mais lisibles : 10 px de large, pas de 12 px,
    // de x=138 a x=232, sans toucher au score ni au bord droit.
    for (int i = 0; i < kWordMaxErrors; ++i)
        drawHeart(143 + i * 12, 13, 5,
                  i < kWordMaxErrors - wordErrors
                      ? C_RED
                      : canvas.color565(70, 70, 75));
    // Mot a trous en tres gros sur toute la largeur.
    int len = strlen(wordText);
    int step = std::min(42, 228 / len);
    float letterScale = len <= 4 ? 1.45f : len <= 6 ? 1.2f : 1.0f;
    int x0 = 120 - step * (len - 1) / 2;
    for (int i = 0; i < len; ++i) {
        int x = x0 + i * step;
        bool shown = wordGuessed[wordText[i] - 'A'] || wordFeedback == 2;
        if (shown) {
            char c[2] = {wordText[i], 0};
            fontTitle();
            canvas.setTextSize(letterScale);
            canvas.setTextColor(wordFeedback == 2 ? C_RED : C_WHITE,
                                C_BLACK);
            canvas.setTextDatum(middle_center);
            canvas.drawString(c, x, 52);
            canvas.setTextDatum(top_left);
            canvas.setTextSize(1);
        } else {
            canvas.fillRect(x - step / 3, 64, step * 2 / 3, 4, C_DIM);
        }
    }
    if (wordFeedback == 1) {
        char buf[24];
        snprintf(buf, sizeof(buf), "Bravo ! +%d", wordLastPoints);
        textCenter(buf, 104, canvas.color565(95, 220, 130), true);
    } else if (wordFeedback == 2) {
        textCenter("Perdu ! +0", 104, C_RED, true);
    } else {
        // Lettre en cours a gauche, boutons B et A de chaque cote.
        uint16_t cardBg = canvas.color565(28, 28, 34);
        canvas.fillRoundRect(18, 82, 54, 44, 9, cardBg);
        canvas.drawRoundRect(18, 82, 54, 44, 9, C_AMBER);
        canvas.drawRoundRect(19, 83, 52, 42, 8, C_AMBER);
        canvas.drawRoundRect(20, 84, 50, 40, 7, C_AMBER);
        char c[2] = {static_cast<char>('A' + wordLetter), 0};
        fontTitle();
        canvas.setTextSize(1.3f);
        canvas.setTextColor(C_AMBER, cardBg);
        canvas.setTextDatum(middle_center);
        canvas.drawString(c, 45, 104);
        canvas.setTextDatum(top_left);
        canvas.setTextSize(1);
        fontBody();
        canvas.setTextColor(C_BLUE, C_BLACK);
        canvas.setTextDatum(middle_center);
        canvas.drawString("A", 9, 104);   // A long : reculer
        canvas.drawString("B", 81, 104);  // B : lettre suivante
        canvas.setTextDatum(top_left);
        // Lettres fausses deja essayees, a droite, sans surcharge.
        char used[40] = "deja :";
        int pos = strlen(used);
        for (int i = 0; i < 26; ++i) {
            if (!wordGuessed[i]) continue;
            bool inWord = false;
            for (const char* p = wordText; *p; ++p)
                if (*p - 'A' == i) inWord = true;
            if (!inWord && pos < 36) {
                used[pos++] = ' ';
                used[pos++] = static_cast<char>('A' + i);
                used[pos] = 0;
            }
        }
        fontBody();
        canvas.setTextColor(C_DIM, C_BLACK);
        canvas.setTextDatum(middle_center);
        if (pos > 6) canvas.drawString(used, 162, 88);
        canvas.drawString("B lettre  A ok", 162, 106);
        canvas.drawString("A long retour", 162, 124);
        canvas.setTextDatum(top_left);
    }
    canvas.pushSprite(0, 0);
    return false;
}


// ---------- Actions et boucle ----------
void doCare(int kind) {
    if (pet.dead) return;
    careKind = kind;
    pet.care++;
    overfedAnim = false;
    overfeedPenalty = 0;
    curedAnim = false;
    float m = kCareMult[stage()];  // soins moins efficaces en grandissant
    if (kind == 0) {
        // Trop-plein : nourrir alors que la faim depasse deja 85
        // (il est plein) degrade la sante, sans bloquer l'action.
        // Penalite proportionnelle a l'exces : -3 juste au-dessus
        // de 85, jusqu'a -8 a 100. Faim plafonnee a 100 comme avant.
        if (pet.hunger > 85) {
            float penalty = 3.0f + (pet.hunger - 85.0f) / 3.0f;
            pet.health = clampGauge(pet.health - penalty);
            if (pet.health <= 0) {
                pet.dead = true;
                pet.deathRtc = rtcEpoch();
                pet.deadBySickness = pet.sick;
                pet.sick = false;
                pet.sleeping = false;
            }
            overfedAnim = true;
            overfeedPenalty = static_cast<int>(penalty + 0.5f);
        }
        pet.hunger = clampGauge(pet.hunger + 35 * m);
        // Manger donne de l'energie (retour de Juju : ca ne doit
        // surtout pas en faire perdre). Sauf trop-plein : repas
        // force, aucun gain d'energie, sante degradee ci-dessus.
        if (!overfedAnim)
            pet.energy = clampGauge(pet.energy + 8 * m);
        pet.clean = clampGauge(pet.clean - 5);
        foodKind = static_cast<int>(esp_random() % 5);  // menu surprise
    }
    if (kind == 1) pet.clean = clampGauge(pet.clean + 70 * m);
    if (kind == 2) {
        // Vrai sommeil : pas de +45 instantane. Apres l'animation,
        // l'animal reste endormi (ecran dodo) et l'energie remonte
        // progressivement dans decay() jusqu'au reveil par une touche.
        pet.sleeping = true;
    }
    if (kind == 3) {
        // Soigner = sante uniquement (demande de Juju) : +25 module
        // par le stade, aucun effet sur faim/intelligence/energie/
        // proprete. Si une maladie est en cours, elle est guerie et
        // un repit de 24 h evite de retomber malade aussitot.
        // Intelligence a zero : Soigner ne peut pas remonter la sante
        // au-dessus de 25, sinon enchainner les soins contournerait
        // durablement l'absence de jeux serieux. Il laisse juste le
        // temps de lancer un jeu serieux pour remonter l'intelligence.
        curedAnim = pet.sick;
        pet.health = clampGauge(pet.health + 25 * m);
        if (pet.intel <= 0 && stage() >= 1)
            pet.health = std::min(pet.health, 25.0f);
        if (pet.sick) {
            pet.sick = false;
            pet.sickSec = 0;
            pet.sickSinceRtc = 0;
            pet.sickCooldownSec = 24 * 3600;
        }
    }
    save();
    if (overfedAnim) { beep(392, 90); beep(311, 130); }  // son descendant
    else { beep(880, 70); beep(1175, 90); }
    animKind = kind;  // animation de retour a l'accueil selon le soin
    go(Screen::HomeAnim);
}

void powerOff() {
    save();
    go(Screen::Bye);
    drawBye();
    delay(1800);
    M5.Display.sleep();
    M5.Power.powerOff();
    // Si l'extinction complete echoue, on reste sur l'ecran d'au revoir.
    while (true) delay(1000);
}

// Reveil : n'importe quelle touche, sans declencher d'autre action.
void wakePet() {
    pet.sleeping = false;
    save();
    beep(660, 60); beep(880, 80);
    go(Screen::Home);
}


// ---------- Horaire : reglage et nuit forcee ----------
// Date civile depuis un nombre de jours depuis 1970 (inverse de
// epochFromDateTime), pour proposer la derniere date connue quand le
// RTC a tout perdu.
void civilFromDays(int64_t z, int& y, int& m, int& d) {
    z += 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = static_cast<unsigned>(z - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int64_t yy = static_cast<int64_t>(yoe) + era * 400;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
    m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
    y = static_cast<int>(yy + (m <= 2));
}

// Date de compilation (__DATE__ = "Mmm dd yyyy"), proposee par defaut
// au tout premier reglage : proche de la vraie date, moins de
// defilement que le 1er janvier. Toujours modifiable champ par champ.
void buildDate(int& y, int& m, int& d) {
    static const char* kMonths = "JanFebMarAprMayJunJulAugSepOctNovDec";
    const char* date = __DATE__;
    m = 1;
    for (int i = 0; i < 12; ++i) {
        if (date[0] == kMonths[i * 3] && date[1] == kMonths[i * 3 + 1] &&
            date[2] == kMonths[i * 3 + 2])
            m = i + 1;
    }
    d = (date[4] == ' ' ? 0 : (date[4] - '0') * 10) + (date[5] - '0');
    y = (date[7] - '0') * 1000 + (date[8] - '0') * 100 +
        (date[9] - '0') * 10 + (date[10] - '0');
}

// Seuls appels possibles : premier demarrage, RTC invalide/perdu,
// ou setup force une fois par un build de reset d'horloge
// (clockSetupPending). Aucun chemin depuis l'interface normale.
void startClockSetup() {
    setupField = 0;
    setupRtcError = false;
    setupHoldStartMs = setupLastRepeatMs = 0;
    updateClockState(true);
    if (clockValid) {
        setupHour = clockHour;
        setupMinute = clockMinute;
    } else if (dateConfigured && pet.lastRtc > 0) {
        // RTC perdu : on propose la derniere heure connue.
        setupHour = static_cast<int>((pet.lastRtc % 86400) / 3600);
        setupMinute = static_cast<int>((pet.lastRtc % 3600) / 60);
    } else {
        setupHour = 12;
        setupMinute = 0;
    }
    if (clockValid && dateConfigured) {
        setupYear = clockYear;
        setupMonth = clockMonth;
        setupDay = clockDay;
    } else if (dateConfigured && pet.lastRtc > 0) {
        // RTC perdu apres un vrai reglage : derniere date connue.
        civilFromDays(pet.lastRtc / 86400, setupYear, setupMonth, setupDay);
    } else {
        // Jamais reglee (ou ancienne date fictive v9) : date du build.
        buildDate(setupYear, setupMonth, setupDay);
    }
    setupDay = std::min(setupDay, daysInMonth(setupYear, setupMonth));
    go(Screen::ClockSetup);
    lastActivityMs = millis();
}

void routeAfterClockSetup() {
    if (nightForced && !pet.dead) {
        go(Screen::Night);
    } else if (!pet.hatched) {
        go(Screen::Egg);
    } else if (pet.sleeping && !pet.dead) {
        go(Screen::Sleep);
    } else {
        go(Screen::Home);
    }
    lastActivityMs = millis();
}

// Ecrit l'heure et la date reglees dans le RTC.
// - Premier reglage de la date avec un animal deja vivant (migration
//   de Doudou depuis v9, ou toute ancienne sauvegarde) : sa naissance
//   est deduite de l'age deja accumule, naissance = maintenant - age.
//   Approximation documentee : ageSec ne compte que le temps simule
//   (plafond 3 jours par absence, periodes RTC perdu ignorees), donc
//   la date deduite peut etre plus recente que la vraie eclosion si
//   une longue absence a ete plafonnee. Aucun reset, jauges intactes.
// - Correction d'une horloge dereglee (setup force par update) ou
//   RTC perdu puis regle : naissance, deces, debut de maladie et
//   derniere sauvegarde sont decales du meme delta que l'horloge.
//   Corriger la date ne change donc ni l'age ni le Jour affiche, et
//   la periode inconnue apres une batterie a plat reste ignoree.
bool applyClockSetup() {
    setupDay = std::min(setupDay, daysInMonth(setupYear, setupMonth));
    uint32_t oldReference = clockValid ? clockEpoch : pet.lastRtc;
    uint32_t newEpoch = epochFromDateTime(setupYear, setupMonth, setupDay,
                                          setupHour, setupMinute, 0);
    m5::rtc_date_t date(static_cast<int16_t>(setupYear),
                        static_cast<int8_t>(setupMonth),
                        static_cast<int8_t>(setupDay), -1);
    m5::rtc_time_t time(static_cast<int8_t>(setupHour),
                        static_cast<int8_t>(setupMinute), 0);
    if (!M5.Rtc.setDateTime(&date, &time) || !updateClockState(true) ||
        clockYear != setupYear || clockMonth != setupMonth ||
        clockDay != setupDay || clockHour != setupHour ||
        clockMinute != setupMinute) {
        setupRtcError = true;
        beep(196, 160);
        return false;
    }
    if (pet.hatched && pet.birthRtc == 0) {
        // Migration douce, sans reset : naissance deduite de l'age.
        pet.birthRtc = newEpoch > pet.ageSec ? newEpoch - pet.ageSec
                                             : newEpoch;
        if (pet.dead && pet.deathRtc == 0)
            pet.deathRtc = pet.birthRtc + pet.ageSec;
        if (pet.sickSinceRtc > 0 && oldReference > 0) {
            int64_t moved = static_cast<int64_t>(pet.sickSinceRtc) +
                            static_cast<int64_t>(newEpoch) -
                            static_cast<int64_t>(oldReference);
            if (moved > 0) pet.sickSinceRtc = static_cast<uint32_t>(moved);
        }
    } else if (oldReference > 0) {
        int64_t delta = static_cast<int64_t>(newEpoch) -
                        static_cast<int64_t>(oldReference);
        auto shift = [delta](uint32_t& ts) {
            if (ts == 0) return;
            int64_t moved = static_cast<int64_t>(ts) + delta;
            if (moved > 0) ts = static_cast<uint32_t>(moved);
        };
        shift(pet.birthRtc);
        shift(pet.deathRtc);
        shift(pet.sickSinceRtc);
        shift(pet.lastRtc);
    }
    clockConfigured = true;
    dateConfigured = true;
    // Setup valide : on enregistre la version exigee par ce build,
    // le setup force ne se representera plus aux demarrages suivants
    // ni lors des updates ordinaires (meme valeur exigee).
    clockSetupVersion = kRequiredClockSetupVersion;
    setupRtcError = false;
    save();  // pose aussi la nouvelle reference de temps ecoule
    beep(660, 70); beep(880, 90);
    routeAfterClockSetup();
    return true;
}

void recordGameScore() {
    if (gameId == GameId::Run && gameScore > pet.hiRun) pet.hiRun = gameScore;
    if (gameId == GameId::Jump && gameScore > pet.hiJump) pet.hiJump = gameScore;
    if (gameId == GameId::Flappy && gameScore > pet.hiFlappy) pet.hiFlappy = gameScore;
    if (gameId == GameId::Missiles && gameScore > pet.hiMissiles) pet.hiMissiles = gameScore;
    if (gameId == GameId::Tetris && gameScore > pet.hiTetris) pet.hiTetris = gameScore;
    if (gameId == GameId::Calcul && gameScore > pet.hiCalcul) pet.hiCalcul = gameScore;
    if (gameId == GameId::Word && gameScore > pet.hiWord) pet.hiWord = gameScore;
}

// Applique l'horaire a chaque frame : reglage si l'heure est perdue,
// nuit forcee de 21 h 30 a 7 h (aucune action, meme en pleine partie
// ou dans un menu), reveil automatique a 7 h.
void enforceSchedule() {
    if (screen == Screen::ClockSetup || screen == Screen::Bye) return;
    if (clockSetupPending() || !clockConfigured || !dateConfigured ||
        (!clockValid && invalidClockReads >= 3)) {
        if (screen == Screen::Game) {
            recordGameScore();
            setPortrait();
        }
        startClockSetup();
        return;
    }
    if (!clockValid) return;  // glitch passager : on ne change rien
    if (nightForced && !pet.dead) {
        if (screen != Screen::Night) {
            if (screen == Screen::Game) {
                recordGameScore();  // la partie s'arrete, record garde
                setPortrait();
            }
            save();
            go(Screen::Night);
            lastActivityMs = millis();
            if (!displayAsleep) beep(523, 90), beep(392, 140);
        }
    } else if (screen == Screen::Night) {
        // 7 h : reveil automatique, meme si le sommeil volontaire
        // avait commence avant la nuit.
        pet.sleeping = false;
        save();
        go(pet.hatched ? Screen::Home : Screen::Egg);
        lastActivityMs = millis();
        if (displayAsleep) {
            M5.Display.wakeup();
            displayAsleep = false;
            // L'appui qui coïnciderait avec le reveil ne doit pas
            // declencher d'action sur l'ecran du matin.
            M5.BtnA.wasPressed(); M5.BtnB.wasPressed(); exitClicked();
        }
        beep(660, 70); beep(880, 90); beep(1175, 110);
    }
}

void handleButtons() {
    switch (screen) {
        case Screen::ClockSetup: {
            auto bump = [&](int delta) {
                switch (setupField) {
                    case 0:
                        setupHour = (setupHour + delta + 24) % 24;
                        break;
                    case 1:
                        setupMinute = (setupMinute + delta + 60) % 60;
                        break;
                    case 2: {
                        int dim = daysInMonth(setupYear, setupMonth);
                        setupDay = (setupDay - 1 + delta + dim) % dim + 1;
                        break;
                    }
                    case 3:
                        setupMonth = (setupMonth - 1 + delta + 12) % 12 + 1;
                        setupDay = std::min(
                            setupDay, daysInMonth(setupYear, setupMonth));
                        break;
                    default:
                        setupYear = 2024 + (setupYear - 2024 + delta + 76) % 76;
                        setupDay = std::min(
                            setupDay, daysInMonth(setupYear, setupMonth));
                        break;
                }
                setupRtcError = false;
            };
            if (M5.BtnB.wasPressed()) {
                bump(1);
                setupHoldStartMs = setupLastRepeatMs = millis();
                beep(880, 35);
            } else if (M5.BtnB.isPressed()) {
                // Maintenu : defilement apres 450 ms, puis toutes
                // les 110 ms, pour ne pas appuyer 59 fois.
                uint32_t nowMs = millis();
                if (setupHoldStartMs != 0 &&
                    nowMs - setupHoldStartMs > 450 &&
                    nowMs - setupLastRepeatMs > 110) {
                    bump(1);
                    setupLastRepeatMs = nowMs;
                }
            } else {
                setupHoldStartMs = 0;
            }
            if (exitClicked()) { bump(-1); beep(660, 35); }
            if (M5.BtnA.wasPressed()) {
                if (setupField < 4) {
                    setupField++;
                    beep(880, 60);
                } else {
                    applyClockSetup();
                }
            }
            break;
        }
        case Screen::Night:
            // Aucune action la nuit : un appui rallume seulement
            // l'ecran quelques secondes (gere par lastActivityMs).
            break;
        case Screen::Egg:
            if (M5.BtnA.wasPressed()) {
                pet = Pet{};
                // Tirage aleatoire parmi les 10 especes, sauvegarde
                // immediatement en flash pour toute la vie de la creature.
                pet.species = static_cast<int>(esp_random() % kSpeciesCount);
                pet.nameIdx = static_cast<int>(esp_random() % kNameCount);
                pet.chosen = true;
                pet.hatched = true;
                // Date et heure reelles de l'eclosion : reference du
                // comptage calendaire « Jour XX » pour toute sa vie.
                pet.birthRtc = rtcEpoch();
                save();
                beep(660, 80); beep(880, 80); beep(1320, 140);
                go(Screen::Hatch);
            }
            break;
        case Screen::Hatch:
            if (M5.BtnA.wasPressed() || M5.BtnB.wasPressed() || exitClicked())
                go(Screen::Home);
            break;
        case Screen::Home:
            // Seul un appui B commence sur l'accueil compte : un B
            // maintenu depuis un autre ecran (reveil, retour...)
            // n'ouvre ni menu ni parametres en arrivant ici.
            if (M5.BtnB.wasPressed()) homeBPressArmed = true;
            if (M5.BtnA.wasPressed() && pet.dead) {
                pet = Pet{};
                save();
                go(Screen::Egg);  // nouvel oeuf = nouveau tirage
            } else if (M5.BtnA.wasPressed()) {
                go(Screen::Stats);
            } else if (homeBPressArmed && M5.BtnB.pressedFor(800)) {
                // Appui long sur B (bouton du cote, pas PWR) :
                // parametres, luminosite seulement. On ouvre des le
                // seuil de 800 ms, bouton encore enfonce ; l'action
                // courte (menu des soins) ne part qu'au relachement
                // avant ce seuil, donc aucun declenchement parasite.
                homeBPressArmed = false;
                settingsBArmed = false;  // l'appui d'ouverture ne compte pas
                settingsBLongDone = false;
                beep(880, 60);
                go(Screen::Settings);
            } else if (homeBPressArmed && M5.BtnB.wasReleased() && !pet.dead) {
                homeBPressArmed = false;
                // Appui court B : menu des soins directement depuis
                // l'accueil (Nourrir, Jouer, ...). Les jeux restent
                // dans Menu -> Jouer, pas d'acces direct aux jeux.
                menuIndex = 0;
                go(Screen::Menu);
            }
            if (M5.BtnB.wasReleased()) homeBPressArmed = false;
            break;
        case Screen::Settings: {
            // Appui long B : changer de parametre (luminosite/age).
            // B court : diminuer le parametre choisi, au relachement
            // avant 800 ms, pour ne pas diminuer en changeant de
            // parametre. A : augmenter. Sauvegarde a chaque
            // changement, apercu luminosite immediat. L'appui long
            // qui a ouvert l'ecran ne compte pas : il faut relacher
            // puis reappuyer. PWR court : retour accueil.
            if (M5.BtnB.wasPressed()) {
                settingsBArmed = true;
                settingsBLongDone = false;
            }
            if (settingsBArmed && !settingsBLongDone &&
                M5.BtnB.pressedFor(800)) {
                settingsBLongDone = true;
                settingsIndex = (settingsIndex + 1) % 2;
                beep(880, 60);
            }
            if (settingsBArmed && M5.BtnB.wasReleased()) {
                settingsBArmed = false;
                if (!settingsBLongDone) {
                    if (settingsIndex == 0 &&
                        brightnessPct > kBrightnessMin) {
                        brightnessPct -= kBrightnessStep;
                        applyBrightness();
                        save();
                        beep(660, 40);
                    } else if (settingsIndex == 1 &&
                               childAge > kChildAgeMin) {
                        childAge--;
                        save();
                        beep(660, 40);
                    }
                }
                settingsBLongDone = false;
            }
            if (M5.BtnA.wasPressed()) {
                if (settingsIndex == 0 &&
                    brightnessPct < kBrightnessMax) {
                    brightnessPct += kBrightnessStep;
                    applyBrightness();
                    save();
                    beep(880, 40);
                } else if (settingsIndex == 1 &&
                           childAge < kChildAgeMax) {
                    childAge++;
                    save();
                    beep(880, 40);
                }
            }
            if (exitClicked()) go(Screen::Home);
            break;
        }
        case Screen::Sleep:
            // N'importe quelle touche reveille, et rien d'autre :
            // l'appui est consomme ici, il n'ouvre ni etat ni menu.
            if (M5.BtnA.wasPressed() || M5.BtnB.wasPressed() || exitClicked())
                wakePet();
            break;
        case Screen::Stats:
            // Aucun acces au reglage de l'heure/date depuis
            // l'interface : B ne fait rien ici.
            if (exitClicked()) go(Screen::Home);
            if (M5.BtnA.wasPressed()) { menuIndex = 0; go(Screen::Menu); }
            break;
        case Screen::Menu:
            if (M5.BtnB.wasPressed()) menuIndex = (menuIndex + 1) % menuCount();
            if (exitClicked()) go(Screen::Home);  // retour unique : accueil
            if (M5.BtnA.wasPressed() && pet.dead) {
                if (menuIndex == 0) go(Screen::ConfirmReset);
                else powerOff();
            } else if (M5.BtnA.wasPressed()) {
                switch (menuIndex) {
                    case 0: doCare(0); break;
                    case 1: gameIndex = 0; go(Screen::GameSelect); break;
                    case 2: doCare(1); break;
                    case 3: doCare(2); break;
                    case 4: doCare(3); break;
                    case 5: powerOff(); break;
                }
            }
            break;
        case Screen::ConfirmReset:
            if (M5.BtnA.wasPressed()) {
                pet = Pet{};
                save();
                go(Screen::Egg);  // nouvel oeuf = nouveau tirage
            }
            if (exitClicked() || M5.BtnB.wasPressed()) go(Screen::Home);
            break;
        case Screen::GameSelect:
            // Navigation sur les seuls jeux debloques, affiches.
            if (M5.BtnB.wasPressed())
                gameIndex = (gameIndex + 1) % availableGameCount();
            if (exitClicked()) go(Screen::Home);
            if (M5.BtnA.wasPressed())
                startGame(availableGameId(gameIndex));
            break;
        case Screen::HomeAnim:
            // Interrompable par A ou PWR, mais pas pendant les
            // 800 premieres ms : l'appui qui a valide le soin (ou un
            // rebond/reflexe juste apres) ne doit pas la couper avant
            // qu'on ait eu le temps de la voir. L'animation Dormir
            // n'est pas interrompable : elle mene a l'ecran dodo, et
            // c'est l'appui suivant qui reveillera l'animal.
            if (animKind != 2 &&
                millis() - screenSinceMs > kHomeAnimGuardMs &&
                (M5.BtnA.wasPressed() || exitClicked()))
                go(Screen::Home);
            break;
        default: break;
    }
}

}  // namespace

void setup() {
    Serial.begin(115200);
    Serial.println("Pico Tamagotchi demarrage");
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.println("M5.begin ok");
    M5.Display.setBrightness(80);  // avant lecture de la sauvegarde
    updateBattery();  // premiere lecture : affichage initialise
    M5.Speaker.setVolume(70);
    C_BLACK = canvas.color565(0, 0, 0);
    C_WHITE = canvas.color565(240, 242, 240);
    C_DIM = canvas.color565(140, 150, 155);
    C_PINK = canvas.color565(245, 110, 175);
    C_MINT = canvas.color565(110, 240, 190);
    C_AMBER = canvas.color565(255, 195, 95);
    C_RED = canvas.color565(235, 60, 70);
    C_BLUE = canvas.color565(110, 180, 255);
    prefs.begin("pico", false);
    load();
    applyBrightness();  // luminosite sauvegardee, reappliquee
    // Sauvegarde immediate de l'etat apres simulation du temps passe
    // eteint, avec le nouvel horodatage : une extinction brutale
    // juste apres le demarrage ne resimulera pas la meme absence.
    if (pet.hatched) save();
    randomSeed(esp_random());
    setPortrait();
    updateClockState(true);
    if (clockSetupPending() || !clockConfigured || !dateConfigured ||
        !clockValid) {
        // Premier demarrage, ancienne sauvegarde sans date reelle,
        // ou RTC ayant perdu l'heure apres une batterie
        // completement vide : reglage de l'heure puis de la date
        // d'abord, avant tout ecran de nuit ou d'accueil. Cet
        // update classique ne force aucun setup.
        startClockSetup();
    } else if (nightForced && !pet.dead) {
        // Demarrage pendant la nuit : ecran special, aucune action.
        go(Screen::Night);
    } else {
        // Endormi a l'extinction = toujours endormi au rallumage.
        go(!pet.hatched ? Screen::Egg
                        : (pet.sleeping && !pet.dead ? Screen::Sleep
                                                     : Screen::Home));
    }
    lastFrameMs = lastActivityMs = millis();
    Serial.println("Pico Tamagotchi pret");
}

void loop() {
    M5.update();
    updateBattery();  // echantillon 1/s, affichage stabilise
    updateClockState();  // heure RTC relue 1/s, etat de nuit
    uint32_t now = millis();
    float dt = std::min(0.05f, (now - lastFrameMs) / 1000.0f);
    lastFrameMs = now;

    bool pressed = M5.BtnA.wasPressed() || M5.BtnB.wasPressed() || exitClicked();

    // Appui long PWR : le PMIC signale l'appui long (wasHold) avant
    // la coupure materielle, on en profite pour sauvegarder etat +
    // horodatage RTC. Si l'utilisateur relache avant la coupure,
    // c'est sans effet de bord. Une seule sauvegarde par appui.
    static bool pwrHoldSaved = false;
    if (M5.BtnPWR.wasHold()) {
        if (!pwrHoldSaved) { save(); pwrHoldSaved = true; }
    } else {
        pwrHoldSaved = false;
    }

    // Vie en temps reel, y compris ecran eteint et animal endormi :
    // l'age avance, l'energie remonte pendant le dodo, les besoins
    // baissent (lentement endormi). Age et jauges figes apres la mort.
    if (pet.hatched && !pet.dead) {
        secondAccum += dt;
        if (secondAccum >= 1.0f) {
            secondAccum -= 1.0f;
            pet.ageSec++;
            decay(1.0f / 3600.0f, clockValid && nightForced, clockEpoch);
            if (illnessStateDirty) {  // debut de maladie : flash tout de suite
                illnessStateDirty = false;
                if (!pet.dead) save();
            }
            if (pet.dead) {  // mort en direct : accueil immediat
                save();
                if (displayAsleep) {
                    M5.Display.wakeup();
                    displayAsleep = false;
                }
                if (screen == Screen::Game) setPortrait();
                go(Screen::Home);
                beep(220, 300); beep(147, 500);
            }
        }
        if (now - lastSaveMs > 60000) save();  // sauvegarde chaque minute
        int level = battDisplayed;  // valeur stabilisee, pas le brut
        if (level >= 0 && level < 15 && !battCharging && !lowBattSaved) {
            save();  // batterie faible : on protege la progression
            lowBattSaved = true;
        }
        if (level >= 25) lowBattSaved = false;
    }

    enforceSchedule();
    if (displayAsleep) {
        if (pressed) {
            M5.Display.wakeup();
            displayAsleep = false;
            lastActivityMs = now;
            // L'appui de reveil ne declenche pas d'action, mais il
            // reveille aussi l'animal s'il dormait volontairement.
            // La nuit, il rallume seulement l'ecran pour voir
            // l'heure : l'animal reste endormi jusqu'a 7 h.
            if (pet.sleeping && !pet.dead && screen != Screen::Night &&
                !(clockValid && nightForced))
                wakePet();
            M5.BtnA.wasPressed(); M5.BtnB.wasPressed(); exitClicked();
        }
        delay(30);
        return;
    }
    if (pressed) lastActivityMs = now;
    // La nuit, l'ecran rallume par un appui se reteint apres 10 s.
    uint32_t idleLimitMs = screen == Screen::Night ? 10000 : 30000;
    if (screen != Screen::Game && now - lastActivityMs > idleLimitMs) {
        save();
        M5.Display.sleep();
        displayAsleep = true;
        return;
    }

    if (screen == Screen::Game) {
        bool done = false;
        switch (gameId) {
            case GameId::Run: done = updateRun(dt); break;
            case GameId::Apples: done = updateApples(dt); break;
            case GameId::Flappy: done = updateFlappy(dt); break;
            case GameId::Stars: done = updateStars(dt); break;
            case GameId::Jump: done = updateJump(dt); break;
            case GameId::Missiles: done = updateMissiles(dt); break;
            case GameId::Tetris: done = updateTetris(dt); break;
            case GameId::Calcul: done = updateCalcul(dt); break;
            case GameId::Word: done = updateWord(dt); break;
        }
        (void)done;
    } else {
        handleButtons();
        // Horloge relue apres handleButtons, difference signee :
        // doCare()/endGame() sauvegardent en flash (lent) puis posent
        // screenSinceMs = millis(), donc APRES le "now" du debut de
        // frame. Avec l'ancien test "now - screenSinceMs" en non-signe,
        // la soustraction sous-debordait (~4 milliards > duree) et
        // l'animation etait coupee dans la meme frame, avant le
        // premier dessin : aucune animation ne s'affichait jamais.
        int32_t screenAgeMs = static_cast<int32_t>(millis() - screenSinceMs);
        if (screen == Screen::HomeAnim && screenAgeMs > (int32_t)kHomeAnimMs) {
            // Apres l'animation Dormir : ecran dodo, il reste endormi
            // jusqu'a une touche. Delai d'extinction d'ecran relance
            // pour voir le dodo ~30 s avant l'ecran noir.
            if (animKind == 2 && pet.sleeping && !pet.dead) {
                go(Screen::Sleep);
                lastActivityMs = millis();
            } else {
                go(Screen::Home);
            }
        }
        if (screen == Screen::Hatch && screenAgeMs > 5000) go(Screen::Home);
        switch (screen) {
            case Screen::ClockSetup: drawClockSetup(); break;
            case Screen::Night: drawNight(); break;
            case Screen::Hatch: drawHatch(); break;
            case Screen::Egg: drawEgg(); break;
            case Screen::Home: drawHome(); break;
            case Screen::Sleep: drawSleep(); break;
            case Screen::Stats: drawStats(); break;
            case Screen::Menu: drawMenu(); break;
            case Screen::Settings: drawSettings(); break;
            case Screen::HomeAnim: drawHomeAnim(); break;
            case Screen::ConfirmReset: drawConfirmReset(); break;
            case Screen::GameSelect: drawGameSelect(); break;
            default: break;
        }
    }
    delay(12);
}
