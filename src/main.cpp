// Pico Runner - petit jeu de course d'obstacles pour M5StickC Plus2.
// Paysage 240x135, fond noir, dinosaure pixel en une seule couleur.
// Bouton A : sauter / demarrer / rejouer. Bouton B : se baisser (chute rapide en l'air).

#include <M5Unified.h>
#include <Preferences.h>
#include <vector>

namespace {

constexpr int kScreenW = 240;
constexpr int kScreenH = 135;
constexpr int kGroundY = 112;
constexpr int kDinoX = 22;
constexpr int kSpriteScale = 2;
constexpr int kSpriteW = 24 * kSpriteScale;
constexpr int kSpriteH = 19 * kSpriteScale;

M5Canvas canvas(&M5.Display);
Preferences prefs;

uint16_t colBlack, colDino, colDim, colAccent, colGround;

// --- Sprites pixel (24x19), dessines pour ce projet ---
const char* kDinoStand[19] = {
    "............########....",
    "............##########..",
    "............##.#######..",
    "............##########..",
    "............########....",
    "............#####.......",
    "............####........",
    "...#........#####.......",
    "..###......#######......",
    "..#####...########......",
    "..##################....",
    "...##################...",
    "....###############.....",
    ".....############.......",
    "......##########........",
    "......##....##..........",
    "......##....##..........",
    "......##....##..........",
    "......###...###.........",
};
const char* kDinoRun1[19] = {
    "............########....",
    "............##########..",
    "............##.#######..",
    "............##########..",
    "............########....",
    "............#####.......",
    "............####........",
    "...#........#####.......",
    "..###......#######......",
    "..#####...########......",
    "..##################....",
    "...##################...",
    "....###############.....",
    ".....############.......",
    "......##########........",
    "......##.....##.........",
    ".....##.......##........",
    "....##.........##.......",
    "...###..........###.....",
};
const char* kDinoRun2[19] = {
    "............########....",
    "............##########..",
    "............##.#######..",
    "............##########..",
    "............########....",
    "............#####.......",
    "............####........",
    "...#........#####.......",
    "..###......#######......",
    "..#####...########......",
    "..##################....",
    "...##################...",
    "....###############.....",
    ".....############.......",
    "......##########........",
    ".......##...##..........",
    "........#####...........",
    ".......##...##..........",
    "......###....###........",
};
const char* kDinoDuck[19] = {
    "........................",
    "........................",
    "........................",
    "........................",
    "........................",
    "........................",
    "........................",
    "........................",
    "..............##########",
    "..#..........##.########",
    ".###........###########.",
    ".#####..################",
    ".#####################..",
    "..##################....",
    "...################.....",
    "......##....##..........",
    "......##....##..........",
    "......###...###.........",
    "........................",
};

enum class State { Ready, Running, GameOver };
enum class ObstacleType { CactusSmall, CactusLarge, CactusDouble, Bird };

struct Obstacle {
    ObstacleType type;
    float x;
    int w;
    int h;
    int y;  // haut de l'obstacle
};

State state = State::Ready;
std::vector<Obstacle> obstacles;
float dinoY = 0;       // hauteur au-dessus du sol (px)
float dinoVy = 0;      // vitesse verticale (px/s, positif = monte)
bool ducking = false;
float speed = 95;      // px/s
float distancePx = 0;
float nextSpawnIn = 140;
float groundOffset = 0;
uint32_t runAnimMs = 0;
int highScore = 0;
uint32_t lastFrameMs = 0;
int lastMilestone = 0;

int score() { return static_cast<int>(distancePx / 10.0f); }

void beep(int freq, int ms) { M5.Speaker.tone(freq, ms); }

void drawBitmap(const char* rows[19], int x, int y, uint16_t color) {
    for (int r = 0; r < 19; ++r) {
        for (int c = 0; c < 24; ++c) {
            if (rows[r][c] == '#') {
                canvas.fillRect(x + c * kSpriteScale, y + r * kSpriteScale,
                                kSpriteScale, kSpriteScale, color);
            }
        }
    }
}

void drawCactus(int x, int h) {
    const int y = kGroundY - h;
    const int w = 9;
    canvas.fillRect(x + 3, y, 4, h, colAccent);
    canvas.fillRect(x, y + h / 3, 3, h / 3, colAccent);
    canvas.fillRect(x, y + h / 3, 6, 3, colAccent);
    canvas.fillRect(x + w - 3, y + h / 2, 3, h / 3, colAccent);
    canvas.fillRect(x + 4, y + h / 2, 5, 3, colAccent);
}

void drawBird(int x, int y, bool flapUp) {
    // petit oiseau en deux traits, ailes alternees
    if (flapUp) {
        canvas.drawLine(x, y + 4, x + 8, y - 3, colDino);
        canvas.drawLine(x + 8, y - 3, x + 17, y + 4, colDino);
    } else {
        canvas.drawLine(x, y - 3, x + 8, y + 4, colDino);
        canvas.drawLine(x + 8, y + 4, x + 17, y - 3, colDino);
    }
    canvas.fillRect(x + 7, y + 2, 4, 3, colDino);
}

void drawGround() {
    for (int x = -14; x < kScreenW; x += 14) {
        int gx = x - static_cast<int>(groundOffset) % 14;
        canvas.drawFastHLine(gx, kGroundY + 1, 8, colGround);
    }
    // quelques cailloux qui defilent
    for (int i = 0; i < 5; ++i) {
        int px = (i * 53 + 30 - static_cast<int>(groundOffset * 0.9f) % 265 + 265) % 265 - 12;
        canvas.fillRect(px, kGroundY + 6 + (i % 2) * 4, 3, 2, colGround);
    }
}

void drawHud() {
    canvas.setTextColor(colDim, colBlack);
    canvas.setTextSize(1);
    canvas.setCursor(6, 5);
    canvas.printf("HI %04d", highScore);
    canvas.setTextColor(colDino, colBlack);
    canvas.setCursor(kScreenW - 52, 5);
    canvas.printf("%04d", score());
}

void drawDino() {
    const int y = kGroundY - kSpriteH - static_cast<int>(dinoY);
    const char** rows = kDinoStand;
    if (state == State::Running && dinoY <= 0) {
        if (ducking) {
            rows = kDinoDuck;
        } else {
            rows = ((runAnimMs / 120) % 2 == 0) ? kDinoRun1 : kDinoRun2;
        }
    }
    drawBitmap(rows, kDinoX, y, colDino);
}

void draw() {
    canvas.fillScreen(colBlack);
    drawGround();
    for (const auto& o : obstacles) {
        const int x = static_cast<int>(o.x);
        switch (o.type) {
            case ObstacleType::CactusSmall: drawCactus(x, 20); break;
            case ObstacleType::CactusLarge: drawCactus(x, 30); break;
            case ObstacleType::CactusDouble:
                drawCactus(x, 24);
                drawCactus(x + 12, 30);
                break;
            case ObstacleType::Bird:
                drawBird(x, o.y, (runAnimMs / 160) % 2 == 0);
                break;
        }
    }
    drawDino();
    drawHud();

    if (state == State::Ready) {
        canvas.setTextColor(colAccent, colBlack);
        canvas.setTextSize(2);
        canvas.setCursor(96, 26);
        canvas.print("PICO");
        canvas.setTextColor(colDino, colBlack);
        canvas.setTextSize(1);
        canvas.setCursor(96, 52);
        canvas.print("A : courir");
        canvas.setCursor(96, 66);
        canvas.print("B : se baisser");
    } else if (state == State::GameOver) {
        canvas.setTextColor(colDino, colBlack);
        canvas.setTextSize(2);
        canvas.setCursor(88, 30);
        canvas.print("AIE !");
        canvas.setTextSize(1);
        canvas.setTextColor(colDim, colBlack);
        canvas.setCursor(88, 56);
        canvas.printf("Score %d", score());
        canvas.setCursor(88, 70);
        canvas.print("A : rejouer");
    }
    canvas.pushSprite(0, 0);
}

void resetGame() {
    obstacles.clear();
    dinoY = 0;
    dinoVy = 0;
    ducking = false;
    speed = 95;
    distancePx = 0;
    nextSpawnIn = 150;
    lastMilestone = 0;
}

void spawnObstacle() {
    Obstacle o;
    o.x = kScreenW + 10;
    const int roll = random(100);
    if (score() > 150 && roll < 22) {
        o.type = ObstacleType::Bird;
        o.w = 18;
        o.h = 10;
        // trois hauteurs : a sauter, a esquiver en se baissant, au-dessus de la tete
        const int heights[3] = {kGroundY - 16, kGroundY - 34, kGroundY - 52};
        o.y = heights[random(3)];
    } else if (roll < 45) {
        o.type = ObstacleType::CactusSmall;
        o.w = 10; o.h = 20; o.y = kGroundY - o.h;
    } else if (roll < 75) {
        o.type = ObstacleType::CactusLarge;
        o.w = 10; o.h = 30; o.y = kGroundY - o.h;
    } else {
        o.type = ObstacleType::CactusDouble;
        o.w = 22; o.h = 30; o.y = kGroundY - o.h;
    }
    obstacles.push_back(o);
    // ecart aleatoire, plus grand quand ca va vite
    nextSpawnIn = 110 + random(90) + speed * 0.35f;
}

bool collides() {
    // boite du dino, resserree pour etre indulgent
    const int dx1 = kDinoX + 9;
    const int dx2 = kDinoX + kSpriteW - 5;
    const int dBottom = kGroundY - static_cast<int>(dinoY) - 1;
    const int dTop = ducking && dinoY <= 0 ? dBottom - 20 : dBottom - kSpriteH + 4;
    for (const auto& o : obstacles) {
        const int ox1 = static_cast<int>(o.x) + 2;
        const int ox2 = static_cast<int>(o.x) + o.w - 2;
        const int oy1 = o.y + 2;
        const int oy2 = o.y + o.h - 1;
        if (dx1 < ox2 && dx2 > ox1 && dTop < oy2 && dBottom > oy1) return true;
    }
    return false;
}

void gameOver() {
    state = State::GameOver;
    beep(220, 180);
    if (score() > highScore) {
        highScore = score();
        prefs.putInt("hi", highScore);
    }
}

void update(float dt) {
    if (M5.BtnA.wasPressed()) {
        if (state == State::Ready) {
            resetGame();
            state = State::Running;
            beep(880, 60);
        } else if (state == State::GameOver) {
            resetGame();
            state = State::Running;
            beep(880, 60);
        } else if (dinoY <= 0) {
            dinoVy = 265;
            ducking = false;
            beep(660, 50);
        }
    }
    if (state != State::Running) return;

    ducking = M5.BtnB.isPressed() && dinoY <= 0;

    // physique du saut
    if (dinoY > 0 || dinoVy > 0) {
        const float gravity = M5.BtnB.isPressed() ? 1500.0f : 780.0f;
        dinoVy -= gravity * dt;
        dinoY += dinoVy * dt;
        if (dinoY <= 0) {
            dinoY = 0;
            dinoVy = 0;
        }
    }

    speed = min(215.0f, speed + dt * 2.2f);
    const float dx = speed * dt;
    distancePx += dx;
    groundOffset += dx;
    runAnimMs += static_cast<uint32_t>(dt * 1000);

    const int milestone = score() / 100;
    if (milestone > lastMilestone) {
        lastMilestone = milestone;
        beep(1180, 70);
    }

    nextSpawnIn -= dx;
    if (nextSpawnIn <= 0) spawnObstacle();
    for (auto& o : obstacles) o.x -= dx;
    obstacles.erase(std::remove_if(obstacles.begin(), obstacles.end(),
                                   [](const Obstacle& o) { return o.x + o.w < -4; }),
                    obstacles.end());

    if (collides()) gameOver();
}

}  // namespace

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    M5.Display.setRotation(1);  // paysage, bouton A a droite
    M5.Display.setBrightness(90);
    M5.Speaker.setVolume(70);

    colBlack = canvas.color565(0, 0, 0);
    colDino = canvas.color565(235, 238, 235);
    colDim = canvas.color565(130, 130, 140);
    colAccent = canvas.color565(110, 240, 190);
    colGround = canvas.color565(90, 90, 100);

    canvas.createSprite(kScreenW, kScreenH);

    prefs.begin("pico", false);
    highScore = prefs.getInt("hi", 0);
    randomSeed(esp_random());

    lastFrameMs = millis();
    draw();
    Serial.println("Pico Runner pret : A courir/sauter, B se baisser");
}

void loop() {
    M5.update();
    const uint32_t now = millis();
    float dt = (now - lastFrameMs) / 1000.0f;
    lastFrameMs = now;
    if (dt > 0.05f) dt = 0.05f;
    update(dt);
    draw();
    delay(8);
}
