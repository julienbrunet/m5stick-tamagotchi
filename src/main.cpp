// Pico - vrai Tamagotchi pour M5StickC Plus2.
// 10 creatures au choix (monstre rose + 9 animaux), 4 stades :
// naissance, bebe, enfant, adulte. Textes en grandes polices (Font2/Font4).
// Portrait 135x240 pour la vie quotidienne, paysage 240x135 pour les jeux.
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

namespace {

M5Canvas canvas(&M5.Display);
Preferences prefs;

uint16_t C_BLACK, C_WHITE, C_DIM, C_PINK, C_MINT, C_AMBER, C_RED, C_BLUE;

enum class Screen { Egg, Hatch, Home, Stats, Menu, HomeAnim, ConfirmReset, GameSelect, Game, Bye };
enum class GameId { Run, Apples, Blow, Stars };
enum class Mood { Happy, Sad, Tired, Sick };

const char* kSpeciesNames[kSpeciesCount] = {
    "Rose", "Renard", "Lapin", "Chat", "Ours",
    "Panda", "Cochon", "Souris", "Pingouin", "Chien"};

struct Pet {
    bool hatched = false;
    bool chosen = false;     // espece choisie (ecran de choix passe)
    bool dead = false;       // mort definitive, sauvegardee en flash
    int species = 0;         // 0 = monstre rose, 1..9 = animaux
    uint32_t ageSec = 0;
    float hunger = 80, joy = 80, energy = 90, clean = 90;
    float health = 100;      // sante affichee, mort a 0
    uint32_t care = 0;       // actions de soin (accelerent l'evolution)
    int hiRun = 0;
    uint32_t lastRtc = 0;    // epoch RTC a la derniere sauvegarde
};

Pet pet;
Screen screen = Screen::Home;
uint32_t lastFrameMs = 0, lastActivityMs = 0, lastSaveMs = 0, screenSinceMs = 0;
bool displayAsleep = false;
bool lowBattSaved = false;
int menuIndex = 0, gameIndex = 0;
int careKind = 0;  // 0 nourrir 1 laver 2 dormir 3 soigner
int animKind = 0;  // 0..3 soins, 4 exercice reussi, 5 exercice rate
GameId gameId = GameId::Run;
int gameScore = 0;
bool gameLost = false;  // defaite rapide : moral en baisse
uint32_t sadUntilMs = 0;  // expression triste apres une defaite
uint32_t gameStartMs = 0;
float secondAccum = 0;

void beep(int freq, int ms) { M5.Speaker.tone(freq, ms); }

// Appui court sur le bouton lateral d'alimentation (PWR) : retour/sortie.
// L'appui long reste l'extinction materielle geree par le PMIC.
bool exitClicked() { return M5.BtnPWR.wasClicked(); }
float clampGauge(float v) { return std::max(0.0f, std::min(100.0f, v)); }

int stage() {
    // Croissance lente : naissance le 1er jour (< 24 h), bebe 1-3 jours,
    // enfant 3-7 jours, adulte apres 7 jours. Les soins accelerent
    // l'evolution (30 min par soin, jusqu'a 12 h d'avance).
    uint32_t eff = pet.ageSec + std::min<uint32_t>(pet.care * 1800, 12 * 3600);
    if (eff < 24 * 3600) return 0;
    if (eff < 3 * 24 * 3600) return 1;
    if (eff < 7 * 24 * 3600) return 2;
    return 3;
}

// Difficulte croissante : plus Pico grandit, plus ses besoins baissent
// vite, plus la negligence abime sa sante, moins les soins sont efficaces.
constexpr float kDecayMult[4] = {0.7f, 1.0f, 1.4f, 1.9f};
constexpr float kHealthMult[4] = {0.6f, 1.0f, 1.6f, 2.2f};
constexpr float kCareMult[4] = {1.1f, 1.0f, 0.9f, 0.8f};

Mood mood() {
    float worst = std::min(std::min(pet.hunger, pet.joy),
                           std::min(pet.energy, pet.clean));
    if (pet.health < 50 || worst < 15) return Mood::Sick;
    if (pet.energy < 30) return Mood::Tired;
    if (worst < 35 || millis() < sadUntilMs) return Mood::Sad;
    return Mood::Happy;
}

void decay(float hours) {
    if (!pet.hatched || pet.dead) return;
    int st = stage();
    float m = kDecayMult[st];
    pet.hunger = clampGauge(pet.hunger - 6 * m * hours);
    pet.joy = clampGauge(pet.joy - 4 * m * hours);
    pet.energy = clampGauge(pet.energy - 5 * m * hours);
    pet.clean = clampGauge(pet.clean - 3 * m * hours);
    // Sante : -0,5/h par jauge critique (< 10), multiplie par le stade
    // (adulte : jusqu'a -4,4/h si tout est critique). Recuperation
    // +2/h quand toutes les jauges depassent 30. Mort a 0.
    float vals[4] = {pet.hunger, pet.joy, pet.energy, pet.clean};
    int critical = 0;
    bool allOk = true;
    for (float v : vals) {
        if (v < 10) critical++;
        if (v <= 30) allOk = false;
    }
    if (critical > 0)
        pet.health -= 0.5f * critical * kHealthMult[st] * hours;
    else if (allOk)
        pet.health += 2.0f * hours;
    pet.health = clampGauge(pet.health);
    if (pet.health <= 0) pet.dead = true;
}

// --- RTC BM8563 -> epoch (secondes), 0 si invalide ---
uint32_t rtcEpoch() {
    if (!M5.Rtc.isEnabled()) return 0;
    auto dt = M5.Rtc.getDateTime();
    if (dt.date.year < 2024 || dt.date.year > 2100) return 0;
    int y = dt.date.year, m = dt.date.month, d = dt.date.date;
    // jours depuis 1970 (algorithme civil)
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = y - era * 400;
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    int64_t days = era * 146097LL + doe - 719468;
    return static_cast<uint32_t>(days * 86400 + dt.time.hours * 3600 +
                                 dt.time.minutes * 60 + dt.time.seconds);
}

// Format de sauvegarde versionne : les nouveaux champs prennent une
// valeur par defaut a la lecture, un champ inconnu/manquant ne reset
// jamais l'animal. L'animal survit donc aux mises a jour du firmware
// (a condition de flasher le binaire update a 0x10000, pas le fusionne
// a 0x0 qui ecrase la NVS a 0x9000).
constexpr int kSaveVersion = 2;

void save() {
    pet.lastRtc = rtcEpoch();
    prefs.putInt("version", kSaveVersion);
    prefs.putBool("hatched", pet.hatched);
    prefs.putBool("chosen", pet.chosen);
    prefs.putBool("dead", pet.dead);
    prefs.putInt("species", pet.species);
    prefs.putUInt("age", pet.ageSec);
    prefs.putFloat("hunger", pet.hunger);
    prefs.putFloat("joy", pet.joy);
    prefs.putFloat("energy", pet.energy);
    prefs.putFloat("clean", pet.clean);
    prefs.putFloat("health", pet.health);
    prefs.putUInt("care", pet.care);
    prefs.putInt("hi", pet.hiRun);
    prefs.putUInt("rtc", pet.lastRtc);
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
    pet.species = std::max(0, std::min(kSpeciesCount - 1, prefs.getInt("species", 0)));
    pet.ageSec = prefs.getUInt("age", 0);
    pet.hunger = prefs.getFloat("hunger", 80);
    pet.joy = prefs.getFloat("joy", 80);
    pet.energy = prefs.getFloat("energy", 90);
    pet.clean = prefs.getFloat("clean", 90);
    pet.health = clampGauge(prefs.getFloat("health", 100));
    if (pet.health <= 0) pet.dead = true;
    pet.care = prefs.getUInt("care", 0);
    pet.hiRun = prefs.getInt("hi", 0);
    pet.lastRtc = prefs.getUInt("rtc", 0);
    // Temps ecoule hors tension, plafonne a 3 jours, simule par pas de
    // 10 min pour que jauges, stade et sante evoluent dans le bon ordre :
    // une longue absence peut donc tuer Pico, et l'age se fige a la mort.
    uint32_t now = rtcEpoch();
    if (pet.hatched && !pet.dead && now > pet.lastRtc && pet.lastRtc > 0) {
        uint32_t elapsed = std::min<uint32_t>(now - pet.lastRtc, 3 * 86400);
        while (elapsed > 0 && !pet.dead) {
            uint32_t step = std::min<uint32_t>(elapsed, 600);
            pet.ageSec += step;
            decay(step / 3600.0f);
            elapsed -= step;
        }
    }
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
                int targetH = 0, bool grayscale = false, int maxW = 160) {
    int h = targetH > 0 ? targetH : def.h;
    int w = std::max(1, def.w * h / def.h);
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
void drawHints(const char* left, const char* right) {
    fontBody();
    canvas.setTextColor(C_DIM, C_BLACK);
    canvas.setTextDatum(middle_left);
    canvas.drawString(left, 4, canvas.height() - 11);
    canvas.setTextDatum(middle_right);
    canvas.drawString(right, canvas.width() - 4, canvas.height() - 11);
    canvas.setTextDatum(top_left);
}

// ---------- Ecrans portrait ----------
void drawBattery() {
    int level = M5.Power.getBatteryLevel();
    bool charging = M5.Power.isCharging();
    fontBody();
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setTextDatum(middle_right);
    char buf[8];
    snprintf(buf, sizeof(buf), "%d%%", std::max(0, level));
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

void drawHome() {
    canvas.fillScreen(C_BLACK);
    fontTitle();
    canvas.setTextColor(pet.dead ? C_DIM : C_PINK, C_BLACK);
    canvas.setTextDatum(middle_left);
    // En haut : jours de survie en gros (jour 1 le premier jour),
    // a la place du nom de l'espece. La batterie reste a droite.
    char jour[16];
    snprintf(jour, sizeof(jour), "Jour %lu", pet.ageSec / 86400 + 1);
    canvas.drawString(jour, 4, 14);
    canvas.setTextDatum(top_left);
    drawBattery();
    // Libelles de stade courts : "Naissance" debordait en Font4.
    const char* st[4] = {"Naiss.", "Bebe", "Enfant", "Adulte"};
    char age[32];
    if (pet.ageSec < 86400)
        snprintf(age, sizeof(age), "%s %luh", st[stage()], pet.ageSec / 3600);
    else
        snprintf(age, sizeof(age), "%s", st[stage()]);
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
        textCenter("Il est mort", 160, C_RED, true);
        char line[40];
        snprintf(line, sizeof(line), "%s - %s", kSpeciesNames[pet.species],
                 jour);
        textCenter(line, 190, C_DIM);
        if ((millis() / 500) % 2)
            textCenter("A : nouvel oeuf", 218, C_WHITE);
        canvas.pushSprite(0, 0);
        return;
    }
    // Accueil epure : juste l'animal en grand, sans le detail de son etat.
    int bob = (millis() / 450) % 2 ? -2 : 0;  // respiration
    if (pet.species == 0 && stage() >= 1 &&
        (mood() == Mood::Sad || mood() == Mood::Sick)) {
        drawSprite(kSpriteSad, 67, 168, bob, 112, false, 126);
    } else if (pet.species == 0 && stage() >= 1 && mood() == Mood::Tired) {
        drawSprite(kSpriteTired, 67, 168, bob, 112, false, 126);
    } else {
        drawSprite(kSpeciesSprites[pet.species][stage()], 67, 168, bob, 112,
                   false, 126);
        drawMoodBubble(113, 56);
    }
    float vals[5] = {pet.health, pet.hunger, pet.joy, pet.energy, pet.clean};
    int worst = 1;
    for (int i = 2; i < 5; ++i) if (vals[i] < vals[worst]) worst = i;
    // Avertissements sante en gros, impossibles a rater, avant la mort.
    if (pet.health < 25) {
        if ((millis() / 400) % 2) textCenter("Danger !", 184, C_RED, true);
        else textCenter("Il va mourir", 184, C_RED, true);
    } else if (pet.health < 50) {
        textCenter("Il va mal !", 184, C_AMBER, true);
    } else if (millis() < sadUntilMs) {
        textCenter("Oh non...", 184, C_AMBER, true);
    } else if (vals[worst] < 35) {
        const char* msg[5] = {"", "J'ai faim !", "Ennui...", "Fatigue...",
                              "Je suis sale"};
        textCenter(msg[worst], 184, C_AMBER, true);
    } else {
        textCenter(age, 184, C_DIM, true);
    }
    // En bas : 5 petits ronds plus ou moins pleins, sans nom,
    // dans l'ordre sante, faim, joie, forme, proprete.
    for (int i = 0; i < 5; ++i) drawStatDot(19 + i * 24, 211, 9, vals[i]);
    drawHints("A etat", "");
    canvas.pushSprite(0, 0);
}

// Etat detaille : accueil -> A -> etat -> A -> menu,
// PWR retourne en arriere a chaque etape.
// Mise en page mesuree : nom a gauche, pourcentage a droite avec un
// vrai espace entre les deux (largeurs mesurees, taille reduite si
// besoin), barre sous le texte sans chevauchement, lignes regulieres.
void drawStats() {
    canvas.fillScreen(C_BLACK);
    textCenter("Etat", 14, C_PINK, true);
    const char* st[4] = {"Naiss.", "Bebe", "Enfant", "Adulte"};
    char sub[40];
    snprintf(sub, sizeof(sub), "%s - Jour %lu", st[stage()],
             pet.ageSec / 86400 + 1);
    textCenter(sub, 35, C_DIM);
    float vals[5] = {pet.health, pet.hunger, pet.joy, pet.energy, pet.clean};
    const char* labels[5] = {"Sante", "Faim", "Joie", "Forme", "Propre"};
    for (int i = 0; i < 5; ++i) {
        int y = 56 + i * 34;  // centre du texte, barre a y+12
        char buf[8];
        snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(vals[i]));
        // Font4 reduite a 0,8 (~21 px) : "Propre" + "100%" tiennent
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
    drawHints("A menu", "PWR ret");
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

// ---------- Animation de retour a l'accueil ----------
// Apres un soin ou un jeu, on revient sur la page d'accueil (meme
// en-tete Jour/batterie et memes ronds) avec ~2,6 s d'animation :
// animal en grand qui bouge, particules selon l'action, gros libelle.
// A ou PWR l'interrompt immediatement.
void drawApple(int x, int y, int r) {
    canvas.fillCircle(x - r / 3, y, r * 2 / 3, C_RED);
    canvas.fillCircle(x + r / 3, y, r * 2 / 3, C_RED);
    canvas.fillCircle(x, y + r / 3, r * 2 / 3, C_RED);
    canvas.fillCircle(x - r / 3, y - r / 3, std::max(2, r / 4), C_WHITE);
    canvas.drawLine(x, y - r + 2, x + r / 3, y - r - 4, C_MINT);
    canvas.fillEllipse(x + r / 2, y - r - 2, r / 2, r / 4, C_MINT);
}
void drawDrop(int x, int y, int r, uint16_t c) {
    canvas.fillTriangle(x, y - r, x - r * 2 / 3, y + r / 3,
                        x + r * 2 / 3, y + r / 3, c);
    canvas.fillCircle(x, y + r / 3, r * 2 / 3, c);
}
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
    float fade = std::max(0.0f, 1.0f - ph / 2.6f);  // amplitude decroissante

    // Meme en-tete que l'accueil : Jour XX + batterie.
    fontTitle();
    canvas.setTextColor(C_PINK, C_BLACK);
    canvas.setTextDatum(middle_left);
    char jour[16];
    snprintf(jour, sizeof(jour), "Jour %lu", pet.ageSec / 86400 + 1);
    canvas.drawString(jour, 4, 14);
    canvas.setTextDatum(top_left);
    drawBattery();

    int cx = 67, bob = 0;
    const char* label = "";
    uint16_t labelColor = C_WHITE;
    if (animKind == 0) {          // Nourrir : machouille en rebondissant
        bob = -static_cast<int>(fabsf(sinf(ph * 9.0f)) * 5 * fade) - 1;
        cx += static_cast<int>(sinf(ph * 9.0f) * 2);
        label = "Miam !";
    } else if (animKind == 1) {   // Laver : se secoue sous les bulles
        cx += static_cast<int>(sinf(ph * 22.0f) * 3 * fade);
        bob = -static_cast<int>(fabsf(sinf(ph * 11.0f)) * 3);
        label = "Propre !";
    } else if (animKind == 2) {   // Dormir : respiration lente
        bob = static_cast<int>(sinf(ph * 2.2f) * 2);
        label = "Dodo...";
        labelColor = C_BLUE;
    } else if (animKind == 3) {   // Soigner : se redresse peu a peu
        bob = static_cast<int>((1.0f - std::min(1.0f, ph / 1.6f)) * 7) -
              static_cast<int>(fabsf(sinf(ph * 6.0f)) * 3 * fade);
        label = "Mieux !";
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
    drawAnimAnimal(cx, 168, bob, animKind == 5);

    // Particules selon l'action (positions deterministes, bouclees).
    if (animKind == 0) {
        // Pommes qui tombent vers la bouche puis disparaissent.
        for (int i = 0; i < 3; ++i) {
            float cyc = fmodf(ph * 0.9f + i * 0.34f, 1.0f);
            int x = 67 + (i - 1) * 26 +
                    static_cast<int>((0.5f - cyc) * (i - 1) * 18);
            int y = 44 + static_cast<int>(cyc * 74);
            if (cyc < 0.92f) drawApple(x, y, 11);
        }
        for (int i = 0; i < 3; ++i) {
            int x = 28 + i * 40;
            int y = 128 - static_cast<int>(fmodf(ph * 26 + i * 19, 52));
            drawHeart(x, y, 7, C_PINK);
        }
    } else if (animKind == 1) {
        for (int i = 0; i < 12; ++i) {
            int x = 14 + (i * 37) % 108;
            int y = 168 - static_cast<int>(fmodf(ph * 42 + i * 23, 132));
            int r = 4 + i % 5;
            canvas.drawCircle(x, y, r, C_BLUE);
            canvas.drawCircle(x - r / 3, y - r / 3, std::max(1, r / 4),
                              C_WHITE);
        }
        for (int i = 0; i < 4; ++i) {
            int x = 30 + i * 26;
            int y = 52 + static_cast<int>(fmodf(ph * 55 + i * 31, 104));
            drawDrop(x, y, 6, C_BLUE);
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
            if (i % 2) drawHeart(x, y, 7, C_MINT);
            else drawCross(x, y, 8, C_MINT);
        }
    } else if (animKind == 4) {
        for (int i = 0; i < 6; ++i) {
            int x = 18 + (i * 43) % 102;
            int y = 150 - static_cast<int>(fmodf(ph * 48 + i * 21, 112));
            if (i % 2) drawStar(x, y, 8, C_AMBER);
            else drawDrop(x, y, 6, C_BLUE);  // gouttes de sueur
        }
    } else {
        // Larmes qui tombent, coherent avec la baisse de moral.
        for (int i = 0; i < 2; ++i) {
            int x = cx + (i ? 24 : -24);
            int y = 104 + static_cast<int>(fmodf(ph * 46 + i * 26, 52));
            drawDrop(x, y, 7, C_BLUE);
        }
    }

    textCenter(label, 184, labelColor, true);
    if (animKind >= 4) {  // score du jeu en petit sous le libelle
        char buf[32];
        snprintf(buf, sizeof(buf), "Score : %d", gameScore);
        fontBody();
        canvas.setTextColor(C_DIM, C_BLACK);
        canvas.setTextDatum(middle_center);
        canvas.drawString(buf, 67, 202);
        canvas.setTextDatum(top_left);
    }
    // Memes ronds d'etat qu'a l'accueil.
    float vals[5] = {pet.health, pet.hunger, pet.joy, pet.energy, pet.clean};
    for (int i = 0; i < 5; ++i) drawStatDot(19 + i * 24, 219, 8, vals[i]);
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
    textCenter("C'est un", 178, C_DIM, true);
    textCenter(kSpeciesNames[pet.species], 208, C_WHITE, true);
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

const char* kGameNames[] = {"Course", "Pommes", "Souffle", "Etoiles"};
const char* kGameHelp[] = {"A saut, B bas", "Incline",
                           "Souffle micro", "Incline"};

void drawGameSelect() {
    canvas.fillScreen(C_BLACK);
    textCenter("Jouer", 16, C_PINK, true);
    for (int i = 0; i < 4; ++i) {
        int y = 36 + i * 46;
        if (i == gameIndex) canvas.fillRoundRect(6, y, 123, 43, 8, C_PINK);
        fontTitle();  // nom du jeu en Font4 26 px
        canvas.setTextColor(i == gameIndex ? C_BLACK : C_WHITE,
                            i == gameIndex ? C_PINK : C_BLACK);
        canvas.setTextDatum(middle_left);
        canvas.drawString(kGameNames[i], 16, y + 15);
        canvas.setTextDatum(top_left);
        fontBody();
        canvas.setTextColor(i == gameIndex ? C_BLACK : C_DIM,
                            i == gameIndex ? C_PINK : C_BLACK);
        canvas.setCursor(16, y + 30);
        canvas.print(kGameHelp[i]);
    }
    drawHints("B suiv.", "A ok PWR ret");
    canvas.pushSprite(0, 0);
}

// ---------- Mini-jeux paysage ----------
struct Obstacle { float x; int w, h, y; bool bird; };
std::vector<Obstacle> obstacles;
float runY = 0, runVy = 0, runSpeed = 70, runDist = 0, nextSpawn = 190, groundOff = 0;
bool ducking = false, runOver = false;
float picoX = 120, picoY = 70;
struct Drop { float x, y, vy; bool star; };
struct Bomb { float x, y; uint32_t untilMs; };
std::vector<Bomb> bombs;
uint32_t nextBombMs = 0;
std::vector<Drop> drops;
float spawnTimer = 0, cloudX = 0, starX = 180, starY = 40;
int16_t micBuf[256];
uint32_t lastMicMs = 0;
float blowLevel = 0;

void startGame(GameId id) {
    gameId = id;
    gameScore = 0; gameLost = false; bombs.clear(); nextBombMs = 0;
    gameStartMs = millis();
    obstacles.clear(); drops.clear();
    runY = runVy = runDist = groundOff = 0;
    runSpeed = 70; nextSpawn = 190; runOver = false; ducking = false;
    picoX = 120; picoY = 95; spawnTimer = 0; cloudX = 0; blowLevel = 0;
    starX = 60 + random(140); starY = 25 + random(70);
    setLandscape();
    if (id == GameId::Blow) {
        M5.Speaker.end();
        M5.Mic.begin();
    }
    go(Screen::Game);
}

void endGame(bool toHome = false) {
    if (gameId == GameId::Blow) {
        M5.Mic.end();
        M5.Speaker.begin();
        M5.Speaker.setVolume(70);
    }
    if (gameId == GameId::Run && gameScore > pet.hiRun) pet.hiRun = gameScore;
    // Moral : defaite rapide = joie -10 (plancher 0) et tristesse 1 min.
    // Sortie volontaire par C : jamais de punition, petit bonus acquis.
    if (toHome) {
        pet.joy = clampGauge(pet.joy + std::min(12, 4 + gameScore / 5));
    } else if (gameLost) {
        pet.joy = clampGauge(pet.joy - 10);
        sadUntilMs = millis() + 60000;
    } else {
        pet.joy = clampGauge(pet.joy + std::min(35, 8 + gameScore / 4));
    }
    pet.energy = clampGauge(pet.energy - 4);
    pet.hunger = clampGauge(pet.hunger - 3);
    save();
    setPortrait();  // retour automatique en portrait
    // Retour a l'accueil avec animation d'exercice : sauts et etoiles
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
        if (runY <= 0) { runVy = 300; beep(660, 50); }
    }
    if (M5.BtnB.wasPressed() && runOver) { endGame(); return true; }
    if (exitClicked()) { endGame(true); return true; }
    if (!runOver) {
        ducking = M5.BtnB.isPressed() && runY <= 0;
        if (runY > 0 || runVy > 0) {
            runVy -= (M5.BtnB.isPressed() ? 1100.0f : 620.0f) * dt;
            runY += runVy * dt;
            if (runY <= 0) { runY = 0; runVy = 0; }
        }
        runSpeed = std::min(140.0f, runSpeed + dt * 1.2f);
        float dx = runSpeed * dt;
        runDist += dx; groundOff += dx;
        gameScore = static_cast<int>(runDist / 10);
        nextSpawn -= dx;
        if (nextSpawn <= 0) {
            Obstacle o; o.x = 250; o.bird = gameScore > 200 && random(100) < 18;
            if (o.bird) {
                o.w = 18; o.h = 10;
                const int hs[3] = {96, 78, 60};
                o.y = hs[random(3)];
            } else {
                o.w = random(100) < 25 ? 17 : 9;
                o.h = 14 + random(8); o.y = 112 - o.h;
            }
            obstacles.push_back(o);
            nextSpawn = 150 + random(90) + runSpeed * 0.6f;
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
            int x = static_cast<int>(o.x), f = (millis() / 160) % 2 ? -4 : 4;
            canvas.drawLine(x, o.y + 4, x + 8, o.y + f, C_WHITE);
            canvas.drawLine(x + 8, o.y + f, x + 17, o.y + 4, C_WHITE);
            canvas.fillRect(x + 7, o.y + 2, 4, 3, C_WHITE);
        } else {
            drawCactus(static_cast<int>(o.x), o.h);
            if (o.w > 12) drawCactus(static_cast<int>(o.x) + 9, o.h - 4);
        }
    }
    drawSmallPico(44, 112 - static_cast<int>(runY) + (ducking ? 14 : 0));
    fontTitle();
    canvas.setTextColor(C_DIM, C_BLACK);
    canvas.setCursor(6, 2); canvas.printf("HI %d", pet.hiRun);
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setTextDatum(top_right);
    canvas.drawString(String(gameScore), 234, 2);
    canvas.setTextDatum(top_left);
    if (runOver) {
        textCenter("AIE !", 42, C_PINK, true);
        char buf[32]; snprintf(buf, sizeof(buf), "Score %d", gameScore);
        textCenter(buf, 72, C_WHITE, true);
        textCenter("A : fin", 98, C_DIM);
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

bool updateBlow(float dt) {
    if (exitClicked()) { endGame(true); return true; }
    uint32_t elapsed = millis() - gameStartMs;
    if (millis() - lastMicMs > 90) {
        lastMicMs = millis();
        if (M5.Mic.record(micBuf, 256, 16000)) {
            float sum = 0;
            for (int i = 0; i < 256; ++i) sum += std::fabs(static_cast<float>(micBuf[i]));
            // Lissage : un pic bref ne suffit pas, il faut souffler pour de vrai.
            blowLevel = blowLevel * 0.55f + (sum / 256) * 0.45f;
        }
    }
    // Seuil haut : seul un souffle franc compte (0..1, sature vers 4400).
    float power = std::max(0.0f, std::min(1.0f, (blowLevel - 2400) / 2000.0f));
    if (M5.BtnA.isPressed()) power = std::max(power, 0.85f);  // secours, meme duree
    if (power > 0.25f) {
        // ~5,5 s de souffle maximal, ~8 s en souffle moyen, pour chasser le nuage.
        cloudX += power * 18.0f * dt;
    } else {
        // Sans souffle soutenu, le nuage revient : pas de victoire en un pic.
        cloudX = std::max(0.0f, cloudX - 7.0f * dt);
    }
    gameScore = static_cast<int>(std::min(100.0f, cloudX));
    if (cloudX >= 100) { endGame(); return true; }
    if (elapsed > 25000) { if (cloudX < 40) gameLost = true; endGame(); return true; }
    canvas.fillScreen(C_BLACK);
    // soleil qui reapparait
    int sunX = 36;
    canvas.fillCircle(sunX, 34, 15, C_AMBER);
    for (int i = 0; i < 8; ++i) {
        float a = i * 3.14159f / 4;
        canvas.drawLine(sunX + 18 * cos(a), 34 + 18 * sin(a),
                        sunX + 24 * cos(a), 34 + 24 * sin(a), C_AMBER);
    }
    // nuage de pluie qui s'en va
    int cx = 70 + static_cast<int>(cloudX * 1.7f);
    uint16_t cloud = canvas.color565(150, 160, 175);
    canvas.fillCircle(cx, 40, 20, cloud);
    canvas.fillCircle(cx + 24, 46, 16, cloud);
    canvas.fillCircle(cx - 24, 46, 15, cloud);
    canvas.fillRect(cx - 30, 40, 66, 14, cloud);
    for (int i = 0; i < 6; ++i) {
        int rx = cx - 24 + i * 10;
        int ry = 62 + (millis() / 90 + i * 7) % 18;
        canvas.drawLine(rx, ry, rx - 3, ry + 7, C_BLUE);
    }
    drawSmallPico(40, 112);
    fontBody();
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setTextDatum(middle_left);
    char pct[8]; snprintf(pct, sizeof(pct), "Nuage %d%%", gameScore);
    canvas.drawString(pct, 62, 122);
    canvas.setTextDatum(top_left);
    canvas.drawRoundRect(128, 115, 54, 13, 4, C_DIM);
    if (cloudX > 1)
        canvas.fillRoundRect(130, 117, static_cast<int>(50 * std::min(100.0f, cloudX) / 100), 9, 3, C_MINT);
    canvas.setTextDatum(top_left);
    textCenter("SOUFFLE !", 16, C_WHITE, true);
    drawExitHint();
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

// ---------- Actions et boucle ----------
void doCare(int kind) {
    if (pet.dead) return;
    careKind = kind;
    pet.care++;
    float m = kCareMult[stage()];  // soins moins efficaces en grandissant
    if (kind == 0) { pet.hunger = clampGauge(pet.hunger + 35 * m); pet.clean = clampGauge(pet.clean - 5); }
    if (kind == 1) { pet.clean = clampGauge(pet.clean + 70 * m); pet.joy = clampGauge(pet.joy + 5 * m); }
    if (kind == 2) { pet.energy = clampGauge(pet.energy + 45 * m); }
    if (kind == 3) {
        pet.hunger = clampGauge(pet.hunger + 15 * m);
        pet.joy = clampGauge(pet.joy + 15 * m);
        pet.energy = clampGauge(pet.energy + 15 * m);
        pet.clean = clampGauge(pet.clean + 15 * m);
        pet.health = clampGauge(pet.health + 12 * m);
    }
    save();
    beep(880, 70); beep(1175, 90);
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

void handleButtons() {
    switch (screen) {
        case Screen::Egg:
            if (M5.BtnA.wasPressed()) {
                pet = Pet{};
                // Tirage aleatoire parmi les 10 especes, sauvegarde
                // immediatement en flash pour toute la vie de la creature.
                pet.species = static_cast<int>(esp_random() % kSpeciesCount);
                pet.chosen = true;
                pet.hatched = true;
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
            if (M5.BtnA.wasPressed() && pet.dead) {
                pet = Pet{};
                save();
                go(Screen::Egg);  // nouvel oeuf = nouveau tirage
            } else if (M5.BtnA.wasPressed()) {
                go(Screen::Stats);
            }
            // Pas d'acces direct aux jeux : Menu -> Jouer uniquement.
            break;
        case Screen::Stats:
            if (exitClicked()) go(Screen::Home);
            if (M5.BtnA.wasPressed()) { menuIndex = 0; go(Screen::Menu); }
            break;
        case Screen::Menu:
            if (M5.BtnB.wasPressed()) menuIndex = (menuIndex + 1) % menuCount();
            if (exitClicked()) go(pet.dead ? Screen::Home : Screen::Stats);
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
            if (M5.BtnB.wasPressed()) gameIndex = (gameIndex + 1) % 4;
            if (exitClicked()) go(Screen::Home);
            if (M5.BtnA.wasPressed()) startGame(static_cast<GameId>(gameIndex));
            break;
        case Screen::HomeAnim:
            // Animation courte et interrompable : A ou PWR -> accueil.
            if (M5.BtnA.wasPressed() || exitClicked()) go(Screen::Home);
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
    M5.Display.setBrightness(80);  // luminosite basse, batterie preservee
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
    randomSeed(esp_random());
    setPortrait();
    go(pet.hatched ? Screen::Home : Screen::Egg);
    lastFrameMs = lastActivityMs = millis();
    Serial.println("Pico Tamagotchi pret");
}

void loop() {
    M5.update();
    uint32_t now = millis();
    float dt = std::min(0.05f, (now - lastFrameMs) / 1000.0f);
    lastFrameMs = now;

    bool pressed = M5.BtnA.wasPressed() || M5.BtnB.wasPressed() || exitClicked();
    if (displayAsleep) {
        if (pressed) {
            M5.Display.wakeup();
            displayAsleep = false;
            lastActivityMs = now;
            // l'appui de reveil ne declenche pas d'action
            M5.BtnA.wasPressed(); M5.BtnB.wasPressed(); exitClicked();
        }
        delay(30);
        return;
    }
    if (pressed) lastActivityMs = now;
    if (screen != Screen::Game && now - lastActivityMs > 30000) {
        save();
        M5.Display.sleep();
        displayAsleep = true;
        return;
    }

    // Vie en temps reel (age et jauges figes apres la mort)
    if (pet.hatched && !pet.dead) {
        secondAccum += dt;
        if (secondAccum >= 1.0f) {
            secondAccum -= 1.0f;
            pet.ageSec++;
            decay(1.0f / 3600.0f);
            if (pet.dead) {  // mort en direct : accueil immediat
                save();
                if (screen == Screen::Game) setPortrait();
                go(Screen::Home);
                beep(220, 300); beep(147, 500);
            }
        }
        if (now - lastSaveMs > 60000) save();  // sauvegarde chaque minute
        int level = M5.Power.getBatteryLevel();
        if (level >= 0 && level < 15 && !M5.Power.isCharging() && !lowBattSaved) {
            save();  // batterie faible : on protege la progression
            lowBattSaved = true;
        }
        if (level >= 25) lowBattSaved = false;
    }

    if (screen == Screen::Game) {
        bool done = false;
        switch (gameId) {
            case GameId::Run: done = updateRun(dt); break;
            case GameId::Apples: done = updateApples(dt); break;
            case GameId::Blow: done = updateBlow(dt); break;
            case GameId::Stars: done = updateStars(dt); break;
        }
        (void)done;
    } else {
        handleButtons();
        if (screen == Screen::HomeAnim && now - screenSinceMs > 2600) go(Screen::Home);
        if (screen == Screen::Hatch && now - screenSinceMs > 5000) go(Screen::Home);
        switch (screen) {
            case Screen::Hatch: drawHatch(); break;
            case Screen::Egg: drawEgg(); break;
            case Screen::Home: drawHome(); break;
            case Screen::Stats: drawStats(); break;
            case Screen::Menu: drawMenu(); break;
            case Screen::HomeAnim: drawHomeAnim(); break;
            case Screen::ConfirmReset: drawConfirmReset(); break;
            case Screen::GameSelect: drawGameSelect(); break;
            default: break;
        }
    }
    delay(12);
}
