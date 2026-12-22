// Pico - vrai Tamagotchi pour M5StickC Plus2.
// Monstre rose kawaii : bebe blob sortant d'un oeuf, enfant, adulte.
// Portrait 135x240 pour la vie quotidienne, paysage 240x135 pour les jeux.
// Boutons portrait : A menu/valider, B jeux/suivant, C retour.
// Boutons paysage  : A action, B secondaire/retour.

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

enum class Screen { Egg, Home, Menu, Care, ConfirmReset, GameSelect, Game, Result, Bye };
enum class GameId { Run, Apples, Blow, Stars };
enum class Mood { Happy, Sad, Tired, Sick };

struct Pet {
    bool hatched = false;
    uint32_t ageSec = 0;
    float hunger = 80, joy = 80, energy = 90, clean = 90;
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
GameId gameId = GameId::Run;
int gameScore = 0;
uint32_t gameStartMs = 0;
float secondAccum = 0;

void beep(int freq, int ms) { M5.Speaker.tone(freq, ms); }
float clampGauge(float v) { return std::max(0.0f, std::min(100.0f, v)); }

int stage() {
    // Bebe < 6 h, enfant 6-24 h, adulte > 24 h ; les soins accelerent
    // l'evolution (jusqu'a 2 h de bonus).
    uint32_t eff = pet.ageSec + std::min<uint32_t>(pet.care * 300, 7200);
    if (eff < 6 * 3600) return 0;
    if (eff < 24 * 3600) return 1;
    return 2;
}

Mood mood() {
    float worst = std::min(std::min(pet.hunger, pet.joy),
                           std::min(pet.energy, pet.clean));
    if (worst < 15) return Mood::Sick;
    if (pet.energy < 30) return Mood::Tired;
    if (worst < 35) return Mood::Sad;
    return Mood::Happy;
}

void decay(float hours) {
    pet.hunger = clampGauge(pet.hunger - 6 * hours);
    pet.joy = clampGauge(pet.joy - 4 * hours);
    pet.energy = clampGauge(pet.energy - 5 * hours);
    pet.clean = clampGauge(pet.clean - 3 * hours);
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

void save() {
    pet.lastRtc = rtcEpoch();
    prefs.putBool("hatched", pet.hatched);
    prefs.putUInt("age", pet.ageSec);
    prefs.putFloat("hunger", pet.hunger);
    prefs.putFloat("joy", pet.joy);
    prefs.putFloat("energy", pet.energy);
    prefs.putFloat("clean", pet.clean);
    prefs.putUInt("care", pet.care);
    prefs.putInt("hi", pet.hiRun);
    prefs.putUInt("rtc", pet.lastRtc);
    lastSaveMs = millis();
}

void load() {
    pet.hatched = prefs.getBool("hatched", false);
    pet.ageSec = prefs.getUInt("age", 0);
    pet.hunger = prefs.getFloat("hunger", 80);
    pet.joy = prefs.getFloat("joy", 80);
    pet.energy = prefs.getFloat("energy", 90);
    pet.clean = prefs.getFloat("clean", 90);
    pet.care = prefs.getUInt("care", 0);
    pet.hiRun = prefs.getInt("hi", 0);
    pet.lastRtc = prefs.getUInt("rtc", 0);
    // Temps ecoule hors tension, plafonne a 3 jours : Pico aura faim et
    // sera grognon, mais vivant.
    uint32_t now = rtcEpoch();
    if (pet.hatched && now > pet.lastRtc && pet.lastRtc > 0) {
        uint32_t elapsed = std::min<uint32_t>(now - pet.lastRtc, 3 * 86400);
        pet.ageSec += elapsed;
        decay(elapsed / 3600.0f);
        pet.hunger = std::max(pet.hunger, 5.0f);
        pet.energy = std::max(pet.energy, 10.0f);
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

void drawSprite(const uint16_t* data, int w, int h, int cx, int bottomY, int bob = 0) {
    canvas.pushImage(cx - w / 2, bottomY - h + bob, w, h, data, (uint16_t)0x0000);
}

void drawPico(int cx, int bottomY, int bob = 0) {
    Mood m = mood();
    if (stage() == 0) {
        drawSprite(kSpriteBaby, kSpriteBabyW, kSpriteBabyH, cx, bottomY, bob);
    } else if (m == Mood::Sad || m == Mood::Sick) {
        drawSprite(kSpriteSad, kSpriteSadW, kSpriteSadH, cx, bottomY, bob);
    } else if (m == Mood::Tired) {
        drawSprite(kSpriteTired, kSpriteTiredW, kSpriteTiredH, cx, bottomY, bob);
    } else if (stage() == 1) {
        drawSprite(kSpriteChild, kSpriteChildW, kSpriteChildH, cx, bottomY, bob);
    } else {
        drawSprite(kSpriteAdult, kSpriteAdultW, kSpriteAdultH, cx, bottomY, bob);
    }
    if (m == Mood::Sick) {  // croix de maladie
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
    canvas.fillTriangle(x, y - r, x - r, y + r, x + r, y + r, c);
    canvas.fillTriangle(x, y + r, x - r, y - r / 3, x + r, y - r / 3, c);
}

void textCenter(const char* s, int y, uint16_t color, int size = 1) {
    canvas.setTextColor(color, C_BLACK);
    canvas.setTextSize(size);
    canvas.setTextDatum(middle_center);
    canvas.drawString(s, canvas.width() / 2, y);
    canvas.setTextDatum(top_left);
}

// ---------- Ecrans portrait ----------
void drawBattery() {
    int level = M5.Power.getBatteryLevel();
    bool charging = M5.Power.isCharging();
    canvas.setTextColor(C_DIM, C_BLACK);
    canvas.setTextSize(1);
    canvas.setCursor(64, 6);
    if (level >= 0) canvas.printf("%d%%", level);
    canvas.drawRoundRect(96, 5, 28, 11, 2, C_DIM);
    canvas.fillRect(125, 8, 3, 5, C_DIM);
    if (level > 0) {
        uint16_t c = level < 20 ? C_RED : C_MINT;
        canvas.fillRoundRect(98, 7, 24 * level / 100, 7, 2, c);
    }
    if (charging) {  // eclair
        canvas.fillTriangle(108, 3, 114, 3, 109, 10, C_AMBER);
        canvas.fillTriangle(114, 8, 108, 15, 110, 8, C_AMBER);
    }
}

void drawGauge(const char* label, float v, int y) {
    canvas.setTextColor(C_DIM, C_BLACK);
    canvas.setTextSize(1);
    canvas.setCursor(6, y);
    canvas.print(label);
    canvas.drawRoundRect(52, y, 77, 7, 3, C_DIM);
    uint16_t c = v < 25 ? C_RED : (v < 45 ? C_AMBER : C_MINT);
    if (v > 2) canvas.fillRoundRect(53, y + 1, static_cast<int>(75 * v / 100), 5, 2, c);
}

void drawHome() {
    canvas.fillScreen(C_BLACK);
    canvas.setTextColor(C_PINK, C_BLACK);
    canvas.setTextSize(1);
    canvas.setCursor(6, 6);
    canvas.print("PICO");
    drawBattery();
    int bob = (millis() / 450) % 2 ? -2 : 0;  // respiration
    drawPico(67, 158, bob);
    const char* needs[] = {"", "", "", ""};
    float vals[4] = {pet.hunger, pet.joy, pet.energy, pet.clean};
    const char* labels[4] = {"Faim", "Joie", "Energie", "Propre"};
    int worst = 0;
    for (int i = 1; i < 4; ++i) if (vals[i] < vals[worst]) worst = i;
    if (vals[worst] < 35) {
        const char* msg[4] = {"J'ai faim !", "Je m'ennuie...", "Fatigue...",
                              "Je suis sale !"};
        textCenter(msg[worst], 166, C_AMBER);
    } else {
        char age[24];
        if (pet.ageSec < 3600) snprintf(age, sizeof(age), "%lu min", pet.ageSec / 60);
        else if (pet.ageSec < 86400) snprintf(age, sizeof(age), "%lu h", pet.ageSec / 3600);
        else snprintf(age, sizeof(age), "Jour %lu", pet.ageSec / 86400 + 1);
        textCenter(age, 166, C_DIM);
    }
    (void)needs;
    for (int i = 0; i < 4; ++i) drawGauge(labels[i], vals[i], 178 + i * 13);
    canvas.setTextColor(C_DIM, C_BLACK);
    canvas.setCursor(6, 231);
    canvas.print("A soins   B jeux");
    canvas.pushSprite(0, 0);
}

const char* kMenuItems[] = {"Nourrir", "Jouer", "Laver", "Dormir",
                            "Soigner", "Eteindre", "Recommencer"};
constexpr int kMenuCount = 7;

void drawMenu() {
    canvas.fillScreen(C_BLACK);
    textCenter("S'occuper", 18, C_PINK, 2);
    for (int i = 0; i < kMenuCount; ++i) {
        int y = 48 + i * 24;
        if (i == menuIndex) canvas.fillRoundRect(10, y - 4, 115, 20, 6, C_PINK);
        canvas.setTextColor(i == menuIndex ? C_BLACK : C_WHITE, C_BLACK);
        canvas.setTextSize(1);
        canvas.setCursor(20, y);
        canvas.print(kMenuItems[i]);
    }
    canvas.setTextColor(C_DIM, C_BLACK);
    canvas.setCursor(6, 228);
    canvas.print("B suivant  A ok  C retour");
    canvas.pushSprite(0, 0);
}

void drawCare() {
    canvas.fillScreen(C_BLACK);
    uint32_t t = millis() - screenSinceMs;
    drawPico(67, 170, (t / 200) % 2 ? -3 : 0);
    if (careKind == 0) {  // pomme qui descend
        int y = 30 + std::min<uint32_t>(t / 8, 70);
        canvas.fillCircle(67, y, 11, C_RED);
        canvas.fillCircle(63, y - 4, 3, C_WHITE);
        canvas.drawLine(67, y - 11, 71, y - 18, C_MINT);
        textCenter("Miam !", 196, C_WHITE, 2);
    } else if (careKind == 1) {  // bulles
        for (int i = 0; i < 10; ++i) {
            int x = 18 + (i * 37) % 100;
            int y = 150 - (t / 6 + i * 23) % 130;
            canvas.drawCircle(x, y, 4 + i % 4, C_BLUE);
        }
        textCenter("Tout propre !", 196, C_WHITE, 2);
    } else if (careKind == 2) {  // Zzz
        canvas.setTextColor(C_BLUE, C_BLACK);
        for (int i = 0; i < 3; ++i) {
            canvas.setTextSize(1 + i);
            canvas.setCursor(92 + i * 10, 70 - i * 22 - (t / 300) % 4);
            canvas.print("Z");
        }
        textCenter("Bonne nuit", 196, C_WHITE, 2);
    } else {  // coeurs
        for (int i = 0; i < 5; ++i) {
            int x = 24 + i * 22;
            int y = 90 - (t / 10 + i * 17) % 60;
            drawHeart(x, y, 7, C_PINK);
        }
        textCenter("Ca va mieux !", 196, C_WHITE, 2);
    }
    canvas.pushSprite(0, 0);
}

void drawEgg() {
    canvas.fillScreen(C_BLACK);
    textCenter("Un oeuf...", 26, C_PINK, 2);
    int wob = (millis() / 180) % 2 ? 3 : -3;  // il bouge
    drawSprite(kSpriteEgg, kSpriteEggW, kSpriteEggH, 67 + wob, 168);
    if ((millis() / 500) % 2) textCenter("A : eclore !", 196, C_WHITE);
    canvas.pushSprite(0, 0);
}

void drawConfirmReset() {
    canvas.fillScreen(C_BLACK);
    textCenter("Recommencer ?", 60, C_RED, 2);
    textCenter("Pico repartira", 100, C_WHITE);
    textCenter("d'un oeuf.", 116, C_WHITE);
    textCenter("A : oui", 160, C_AMBER);
    textCenter("C : non", 180, C_DIM);
    canvas.pushSprite(0, 0);
}

void drawBye() {
    canvas.fillScreen(C_BLACK);
    drawSprite(kSpriteTired, kSpriteTiredW, kSpriteTiredH, 67, 150);
    textCenter("A bientot !", 172, C_PINK, 2);
    textCenter("Progression", 200, C_DIM);
    textCenter("sauvegardee", 214, C_DIM);
    canvas.pushSprite(0, 0);
}

const char* kGameNames[] = {"Course", "Pommes", "Souffle", "Etoiles"};
const char* kGameHelp[] = {"A sauter B baisser", "Incline l'appareil",
                           "Souffle sur le micro", "Incline vers l'etoile"};

void drawGameSelect() {
    canvas.fillScreen(C_BLACK);
    textCenter("Jouer", 18, C_PINK, 2);
    for (int i = 0; i < 4; ++i) {
        int y = 56 + i * 34;
        if (i == gameIndex) canvas.fillRoundRect(10, y - 5, 115, 24, 6, C_PINK);
        canvas.setTextColor(i == gameIndex ? C_BLACK : C_WHITE, C_BLACK);
        canvas.setTextSize(1);
        canvas.setCursor(20, y);
        canvas.print(kGameNames[i]);
        canvas.setTextColor(C_DIM, C_BLACK);
        canvas.setCursor(20, y + 12);
        canvas.print(kGameHelp[i]);
    }
    canvas.setTextColor(C_DIM, C_BLACK);
    canvas.setCursor(6, 228);
    canvas.print("B suivant  A ok  C retour");
    canvas.pushSprite(0, 0);
}

// ---------- Mini-jeux paysage ----------
struct Obstacle { float x; int w, h, y; bool bird; };
std::vector<Obstacle> obstacles;
float runY = 0, runVy = 0, runSpeed = 95, runDist = 0, nextSpawn = 150, groundOff = 0;
bool ducking = false, runOver = false;
float picoX = 120, picoY = 70;
struct Drop { float x, y, vy; bool star; };
std::vector<Drop> drops;
float spawnTimer = 0, cloudX = 0, starX = 180, starY = 40;
int16_t micBuf[256];
uint32_t lastMicMs = 0;
float blowLevel = 0;

void startGame(GameId id) {
    gameId = id;
    gameScore = 0;
    gameStartMs = millis();
    obstacles.clear(); drops.clear();
    runY = runVy = runDist = groundOff = 0;
    runSpeed = 95; nextSpawn = 150; runOver = false; ducking = false;
    picoX = 120; picoY = 95; spawnTimer = 0; cloudX = 0; blowLevel = 0;
    starX = 60 + random(140); starY = 25 + random(70);
    setLandscape();
    if (id == GameId::Blow) {
        M5.Speaker.end();
        M5.Mic.begin();
    }
    go(Screen::Game);
}

void endGame() {
    if (gameId == GameId::Blow) {
        M5.Mic.end();
        M5.Speaker.begin();
        M5.Speaker.setVolume(70);
    }
    if (gameId == GameId::Run && gameScore > pet.hiRun) pet.hiRun = gameScore;
    pet.joy = clampGauge(pet.joy + std::min(35, 8 + gameScore / 4));
    pet.energy = clampGauge(pet.energy - 4);
    pet.hunger = clampGauge(pet.hunger - 3);
    save();
    setPortrait();  // retour automatique en portrait
    go(Screen::Result);
    beep(880, 90); beep(1180, 120);
}

void drawSmallPico(int cx, int bottomY) {
    if (stage() == 0)
        drawSprite(kSpriteBabySmall, kSpriteBabySmallW, kSpriteBabySmallH, cx, bottomY);
    else
        drawSprite(kSpriteChildSmall, kSpriteChildSmallW, kSpriteChildSmallH, cx, bottomY);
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
        if (runY <= 0) { runVy = 265; beep(660, 50); }
    }
    if (M5.BtnB.wasPressed() && runOver) { endGame(); return true; }
    if (M5.BtnC.wasPressed()) { endGame(); return true; }
    if (!runOver) {
        ducking = M5.BtnB.isPressed() && runY <= 0;
        if (runY > 0 || runVy > 0) {
            runVy -= (M5.BtnB.isPressed() ? 1500.0f : 780.0f) * dt;
            runY += runVy * dt;
            if (runY <= 0) { runY = 0; runVy = 0; }
        }
        runSpeed = std::min(215.0f, runSpeed + dt * 2.2f);
        float dx = runSpeed * dt;
        runDist += dx; groundOff += dx;
        gameScore = static_cast<int>(runDist / 10);
        nextSpawn -= dx;
        if (nextSpawn <= 0) {
            Obstacle o; o.x = 250; o.bird = gameScore > 150 && random(100) < 22;
            if (o.bird) {
                o.w = 18; o.h = 10;
                const int hs[3] = {96, 78, 60};
                o.y = hs[random(3)];
            } else {
                o.w = random(100) < 30 ? 22 : 10;
                o.h = 20 + random(12); o.y = 112 - o.h;
            }
            obstacles.push_back(o);
            nextSpawn = 110 + random(90) + runSpeed * 0.35f;
        }
        for (auto& o : obstacles) o.x -= dx;
        obstacles.erase(std::remove_if(obstacles.begin(), obstacles.end(),
                                       [](const Obstacle& o) { return o.x + o.w < -4; }),
                        obstacles.end());
        int bottom = 112 - static_cast<int>(runY);
        int top = bottom - (ducking ? 26 : 46);
        for (auto& o : obstacles) {
            if (30 < o.x + o.w - 2 && 58 > o.x + 2 && top < o.y + o.h - 1 && bottom - 1 > o.y + 2) {
                runOver = true;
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
            if (o.w > 15) drawCactus(static_cast<int>(o.x) + 12, o.h - 6);
        }
    }
    drawSmallPico(44, 112 - static_cast<int>(runY) + (ducking ? 14 : 0));
    canvas.setTextColor(C_DIM, C_BLACK);
    canvas.setCursor(6, 5); canvas.printf("HI %04d", pet.hiRun);
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setCursor(196, 5); canvas.printf("%04d", gameScore);
    if (runOver) {
        textCenter("AIE !", 40, C_PINK, 2);
        char buf[32]; snprintf(buf, sizeof(buf), "Score %d - A : fin", gameScore);
        textCenter(buf, 66, C_WHITE);
    }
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
    if (elapsed > 30000 || M5.BtnC.wasPressed()) { endGame(); return true; }
    canvas.fillScreen(C_BLACK);
    canvas.fillCircle(20, 8, 16, C_MINT); canvas.fillCircle(220, 8, 16, C_MINT);
    canvas.drawFastHLine(0, 113, 240, C_DIM);
    for (auto& d : drops) {
        canvas.fillCircle(static_cast<int>(d.x), static_cast<int>(d.y), 6, C_RED);
        canvas.drawLine(d.x, d.y - 6, d.x + 3, d.y - 11, C_MINT);
    }
    drawSmallPico(static_cast<int>(picoX), 112);
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setCursor(6, 5); canvas.printf("POMMES %d", gameScore);
    canvas.setCursor(196, 5); canvas.printf("%lus", (30000 - elapsed) / 1000);
    canvas.pushSprite(0, 0);
    return false;
}

bool updateBlow(float dt) {
    uint32_t elapsed = millis() - gameStartMs;
    if (millis() - lastMicMs > 90) {
        lastMicMs = millis();
        if (M5.Mic.record(micBuf, 256, 16000)) {
            float sum = 0;
            for (int i = 0; i < 256; ++i) sum += std::fabs(static_cast<float>(micBuf[i]));
            blowLevel = sum / 256;
        }
    }
    float power = std::max(0.0f, blowLevel - 900) / 60.0f;
    if (M5.BtnA.isPressed()) power = std::max(power, 14.0f);  // secours si micro muet
    cloudX += power * dt * 2.2f;
    gameScore = static_cast<int>(std::min(100.0f, cloudX));
    if (cloudX >= 100 || elapsed > 25000 || M5.BtnC.wasPressed()) { endGame(); return true; }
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
    drawSmallPico(52, 112);
    canvas.drawRoundRect(70, 118, 120, 8, 3, C_DIM);
    canvas.fillRoundRect(71, 119, static_cast<int>(118 * cloudX / 100), 6, 2, C_MINT);
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setCursor(6, 5); canvas.print("SOUFFLE !");
    canvas.pushSprite(0, 0);
    return false;
}

bool updateStars(float dt) {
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
    if (elapsed > 30000 || gameScore >= 10 || M5.BtnC.wasPressed()) { endGame(); return true; }
    canvas.fillScreen(C_BLACK);
    for (int i = 0; i < 24; ++i)
        canvas.drawPixel((i * 47) % 240, (i * 29) % 120, C_DIM);
    drawStar(static_cast<int>(starX), static_cast<int>(starY), 10, C_AMBER);
    drawSmallPico(static_cast<int>(picoX), static_cast<int>(picoY));
    canvas.setTextColor(C_WHITE, C_BLACK);
    canvas.setCursor(6, 5); canvas.printf("ETOILES %d/10", gameScore);
    canvas.setCursor(196, 5); canvas.printf("%lus", (30000 - elapsed) / 1000);
    canvas.pushSprite(0, 0);
    return false;
}

void drawResult() {
    canvas.fillScreen(C_BLACK);
    drawPico(67, 150, (millis() / 300) % 2 ? -3 : 0);
    for (int i = 0; i < 4; ++i)
        drawHeart(28 + i * 26, 34 - (millis() / 12 + i * 13) % 22, 6, C_PINK);
    char buf[40];
    snprintf(buf, sizeof(buf), "Score : %d", gameScore);
    textCenter(buf, 176, C_WHITE, 2);
    textCenter("Joie en hausse !", 202, C_MINT);
    textCenter("A : retour", 226, C_DIM);
    canvas.pushSprite(0, 0);
}

// ---------- Actions et boucle ----------
void doCare(int kind) {
    careKind = kind;
    pet.care++;
    if (kind == 0) { pet.hunger = clampGauge(pet.hunger + 35); pet.clean = clampGauge(pet.clean - 5); }
    if (kind == 1) { pet.clean = 100; pet.joy = clampGauge(pet.joy + 5); }
    if (kind == 2) { pet.energy = clampGauge(pet.energy + 45); }
    if (kind == 3) {
        pet.hunger = clampGauge(pet.hunger + 15);
        pet.joy = clampGauge(pet.joy + 15);
        pet.energy = clampGauge(pet.energy + 15);
        pet.clean = clampGauge(pet.clean + 15);
    }
    save();
    beep(880, 70); beep(1175, 90);
    go(Screen::Care);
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
                pet.hatched = true;
                save();
                beep(660, 80); beep(880, 80); beep(1320, 140);
                go(Screen::Home);
            }
            break;
        case Screen::Home:
            if (M5.BtnA.wasPressed()) { menuIndex = 0; go(Screen::Menu); }
            if (M5.BtnB.wasPressed()) { gameIndex = 0; go(Screen::GameSelect); }
            break;
        case Screen::Menu:
            if (M5.BtnB.wasPressed()) menuIndex = (menuIndex + 1) % kMenuCount;
            if (M5.BtnC.wasPressed()) go(Screen::Home);
            if (M5.BtnA.wasPressed()) {
                switch (menuIndex) {
                    case 0: doCare(0); break;
                    case 1: gameIndex = 0; go(Screen::GameSelect); break;
                    case 2: doCare(1); break;
                    case 3: doCare(2); break;
                    case 4: doCare(3); break;
                    case 5: powerOff(); break;
                    case 6: go(Screen::ConfirmReset); break;
                }
            }
            break;
        case Screen::ConfirmReset:
            if (M5.BtnA.wasPressed()) {
                pet = Pet{};
                save();
                go(Screen::Egg);
            }
            if (M5.BtnC.wasPressed() || M5.BtnB.wasPressed()) go(Screen::Home);
            break;
        case Screen::GameSelect:
            if (M5.BtnB.wasPressed()) gameIndex = (gameIndex + 1) % 4;
            if (M5.BtnC.wasPressed()) go(Screen::Home);
            if (M5.BtnA.wasPressed()) startGame(static_cast<GameId>(gameIndex));
            break;
        case Screen::Result:
            if (M5.BtnA.wasPressed() || M5.BtnB.wasPressed() || M5.BtnC.wasPressed())
                go(Screen::Home);
            break;
        default: break;
    }
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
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

    bool pressed = M5.BtnA.wasPressed() || M5.BtnB.wasPressed() || M5.BtnC.wasPressed();
    if (displayAsleep) {
        if (pressed) {
            M5.Display.wakeup();
            displayAsleep = false;
            lastActivityMs = now;
            // l'appui de reveil ne declenche pas d'action
            M5.BtnA.wasPressed(); M5.BtnB.wasPressed(); M5.BtnC.wasPressed();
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

    // Vie en temps reel
    if (pet.hatched) {
        secondAccum += dt;
        if (secondAccum >= 1.0f) {
            secondAccum -= 1.0f;
            pet.ageSec++;
            decay(1.0f / 3600.0f);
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
        if (screen == Screen::Care && now - screenSinceMs > 1800) go(Screen::Home);
        switch (screen) {
            case Screen::Egg: drawEgg(); break;
            case Screen::Home: drawHome(); break;
            case Screen::Menu: drawMenu(); break;
            case Screen::Care: drawCare(); break;
            case Screen::ConfirmReset: drawConfirmReset(); break;
            case Screen::GameSelect: drawGameSelect(); break;
            case Screen::Result: drawResult(); break;
            default: break;
        }
    }
    delay(12);
}
