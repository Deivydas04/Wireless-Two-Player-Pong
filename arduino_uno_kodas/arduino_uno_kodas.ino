#include <LedControl.h>
#include <SoftwareSerial.h>
#include <EEPROM.h>
#include <stdio.h>

const bool HOST = false;  // Uno A: true, Uno B: false

const int RESET_PIN = 2;
const int MAX_SCORE = 5;

const unsigned long BALL_INTERVAL = 220;
const unsigned long MIN_BALL_INTERVAL = 120;
const unsigned long SPEED_UP = 10;
const unsigned long SEND_INTERVAL = 40;
const unsigned long SCORE_TIME = 1200;
const unsigned long READY_TIME = 400;
const unsigned long WAVE_FRAME_TIME = 80;
const int WAVE_FRAMES = 9;
const unsigned long PEER_TIMEOUT = 600;
unsigned long lastPeerMessage = 0;

LedControl matrix(3, 6, 5, 1);  // DIN, CLK, CS, matricų skaičius
SoftwareSerial esp(10, 11);    // RX, TX

int myPaddle = 3;
int otherPaddle = 3;
int ballX = 3;
int ballY = 3;
int directionX = 1;
int directionY = 1;
int scoreA = 0;
int scoreB = 0;

bool peerConnected = false;
bool readyA = false;
bool readyB = false;
bool gameStarted = false;
bool showScore = true;
bool resetRequested = false;

unsigned long bothReadyAt = 0;
unsigned long ballInterval = BALL_INTERVAL;
unsigned long lastBallMove = 0;
unsigned long lastSend = 0;
unsigned long scoreShownAt = 0;
unsigned long lastButton = 0;

int waveFrame = -1;
int impactCol = 0;
int impactRow = 0;
unsigned long waveStartedAt = 0;

volatile bool buttonPressed = false;

void buttonISR() {
  buttonPressed = true;
}

void saveScore() {
  EEPROM.update(0, scoreA * 10 + scoreB);
}

void resetScore() {
  scoreA = 0;
  scoreB = 0;
  ballX = 3;
  ballY = 3;
  directionX = 1;
  directionY = 1;
  ballInterval = BALL_INTERVAL;
  waveFrame = -1;
  showScore = true;
  scoreShownAt = millis();

  saveScore();
  Serial.println(F("Rezultatas atstatytas: 0-0"));
}

void checkButton(unsigned long now) {
  noInterrupts();
  bool pressed = buttonPressed;
  buttonPressed = false;
  interrupts();

  if (!pressed || !peerConnected || now - lastButton < 150) {
    return;
  }

  lastButton = now;
  Serial.println(F("D2 pertrauktis: paspaustas mygtukas"));

  if (!gameStarted) {
    if (HOST) {
      readyA = true;
    } else {
      readyB = true;
    }
  } else if (HOST) {
    resetScore();
  } else {
    resetRequested = true;
  }
}

void updateGame(unsigned long now) {
  if (waveFrame >= 0) {
    unsigned long frame = (now - waveStartedAt) / WAVE_FRAME_TIME;

    if (frame < WAVE_FRAMES) {
      waveFrame = frame;
    } else {
      waveFrame = -1;
      showScore = true;
      scoreShownAt = now;
    }
    return;
  }

  if (scoreA >= MAX_SCORE || scoreB >= MAX_SCORE) {
    return;
  }

  if (showScore) {
    if (now - scoreShownAt >= SCORE_TIME) {
      showScore = false;
      lastBallMove = now;
    }
    return;
  }

  if (now - lastBallMove < ballInterval) {
    return;
  }
  lastBallMove = now;

  int nextY = ballY + directionY;
  if (nextY < 0 || nextY > 7) {
    directionY = -directionY;
    nextY = ballY + directionY;
  }

  int nextX = ballX + directionX;

  if (nextX == 0 || nextX == 7) {
    int paddle = nextX == 0 ? myPaddle : otherPaddle;
    bool hitsNextRow = nextY >= paddle && nextY <= paddle + 1;
    bool hitsCurrentRow = ballY >= paddle && ballY <= paddle + 1;

    if (hitsNextRow || hitsCurrentRow) {
      int hitRow = hitsNextRow ? nextY : ballY;

      directionX = -directionX;
      directionY = hitRow == paddle ? -1 : 1;
      ballY = hitRow;
      ballInterval = max(MIN_BALL_INTERVAL, ballInterval - SPEED_UP);
      return;
    }

    impactCol = nextX;
    impactRow = nextY;
    waveFrame = 0;
    waveStartedAt = now;

    if (nextX == 0) {
      scoreB++;
      directionX = -1;
    } else {
      scoreA++;
      directionX = 1;
    }

    ballX = 3;
    ballY = 3;
    directionY = 1;
    ballInterval = BALL_INTERVAL;
    saveScore();
    return;
  }

  ballX = nextX;
  ballY = nextY;
}

void sendState() {
  char line[32];
  snprintf(line, sizeof(line),
           "S %d %d %d %d %d %d %d %d %d %d %d",
           myPaddle, ballX, ballY, scoreA, scoreB, int(showScore),
           waveFrame, impactCol, impactRow, int(readyA), int(gameStarted));
  esp.println(line);
}

bool readMessage() {
  if (!esp.available()) {
    return false;
  }

  char line[32];
  size_t length = esp.readBytesUntil('\n', line, sizeof(line) - 1);
  line[length] = '\0';

  if (HOST) {
    int paddle, ready, reset;
    if (sscanf(line, "I %d %d %d", &paddle, &ready, &reset) != 3 ||
        paddle < 0 || paddle > 6 ||
        ready < 0 || ready > 1 || reset < 0 || reset > 1) {
      return false;
    }

    otherPaddle = paddle;
    if (ready == 1) {
      readyB = true;
    }
    if (gameStarted && reset == 1) {
      resetScore();
    }
  } else {
    int paddle, x, y, a, b, show, frame, wall, row, ready, started;

    if (sscanf(line, "S %d %d %d %d %d %d %d %d %d %d %d",
               &paddle, &x, &y, &a, &b, &show, &frame, &wall, &row,
               &ready, &started) != 11 ||
        paddle < 0 || paddle > 6 ||
        x < 0 || x > 7 || y < 0 || y > 7 ||
        a < 0 || a > MAX_SCORE || b < 0 || b > MAX_SCORE ||
        show < 0 || show > 1 || frame < -1 || frame >= WAVE_FRAMES ||
        (wall != 0 && wall != 7) || row < 0 || row > 7 ||
        ready < 0 || ready > 1 || started < 0 || started > 1) {
      return false;
    }

    otherPaddle = paddle;
    ballX = x;
    ballY = y;
    scoreA = a;
    scoreB = b;
    showScore = show == 1;
    waveFrame = frame;
    impactCol = wall;
    impactRow = row;
    readyA = ready == 1;
    gameStarted = started == 1;

    char reply[12];
    snprintf(reply, sizeof(reply), "I %d %d %d",
             myPaddle, int(readyB), int(resetRequested));
    esp.println(reply);
    resetRequested = false;
  }

  peerConnected = true;
  return true;
}

// Pasukimas 90° pagal laikrodžio rodyklę.
void drawPixel(int row, int col) {
  matrix.setLed(0, col, 7 - row, true);
}

void drawWaiting() {
  for (int col = 1; col <= 6; col++) {
    drawPixel(0, col);
    drawPixel(7, col);
  }

  for (int row = 1; row <= 6; row++) {
    int col = row <= 3 ? row : 7 - row;
    drawPixel(row, col);
    drawPixel(row, 7 - col);
  }
}

void drawReadyIcon(int startCol, bool ready) {
  if (ready) {
    drawPixel(4, startCol);
    drawPixel(5, startCol + 1);
    drawPixel(4, startCol + 2);
    drawPixel(3, startCol + 3);
  } else {
    drawPixel(4, startCol + 1);
  }
}

void drawDigit(int digit, int startCol) {
  static const char digits[6][5][4] = {
    {"111", "101", "101", "101", "111"},
    {"010", "110", "010", "010", "111"},
    {"111", "001", "111", "100", "111"},
    {"111", "001", "111", "001", "111"},
    {"101", "101", "111", "001", "001"},
    {"111", "100", "111", "001", "111"}
  };

  for (int row = 0; row < 5; row++) {
    for (int col = 0; col < 3; col++) {
      if (digits[digit][row][col] == '1') {
        drawPixel(row + 1, startCol + col);
      }
    }
  }
}

void drawWave() {
  int wall = HOST ? impactCol : 7 - impactCol;

  int innerRadiusSquared = waveFrame * waveFrame;
  int outerRadius = waveFrame + 1;
  int outerRadiusSquared = outerRadius * outerRadius;

  for (int row = 0; row < 8; row++) {
    for (int col = 0; col < 8; col++) {
      int dx = col - wall;
      int dy = row - impactRow;
      int distanceSquared = dx * dx + dy * dy;

      if (distanceSquared >= innerRadiusSquared &&
          distanceSquared < outerRadiusSquared) {
        drawPixel(row, col);
      }
    }
  }
}

void drawScreen() {
  matrix.clearDisplay(0);

  if (!peerConnected) {
    drawWaiting();
    return;
  }

  if (!gameStarted) {
    drawReadyIcon(0, HOST ? readyA : readyB);
    drawReadyIcon(4, HOST ? readyB : readyA);
    return;
  }

  if (waveFrame >= 0) {
    drawWave();
    return;
  }

  if (showScore) {
    drawDigit(HOST ? scoreA : scoreB, 0);
    drawDigit(HOST ? scoreB : scoreA, 5);
    return;
  }

  drawPixel(myPaddle, 0);
  drawPixel(myPaddle + 1, 0);
  drawPixel(otherPaddle, 7);
  drawPixel(otherPaddle + 1, 7);
  drawPixel(ballY, HOST ? ballX : 7 - ballX);
}

void setup() {
  Serial.begin(9600);
  esp.begin(9600);
  esp.setTimeout(30);

  matrix.shutdown(0, false);
  matrix.setIntensity(0, 2);

  pinMode(RESET_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(RESET_PIN), buttonISR, FALLING);

  if (HOST) {
    int saved = EEPROM.read(0);
    if (saved / 10 <= MAX_SCORE && saved % 10 <= MAX_SCORE) {
      scoreA = saved / 10;
      scoreB = saved % 10;
    }

    Serial.print(F("Atkurtas rezultatas: "));
    Serial.print(scoreA);
    Serial.print('-');
    Serial.println(scoreB);
  }

  drawScreen();
}

void loop() {
  myPaddle = analogRead(A0) * 7 / 1024;

  bool wasConnected = peerConnected;
  bool gotMessage = readMessage();
  unsigned long now = millis();

  if (HOST) {
    if (gotMessage) {
      lastPeerMessage = now;

      if (!wasConnected) {
        // Grįžus ryšiui, duodame visą intervalą iki kito žingsnio.
        lastBallMove = now;
        scoreShownAt = now;

        if (waveFrame >= 0) {
          waveStartedAt = now - waveFrame * WAVE_FRAME_TIME;
        }
      }
    } else if (peerConnected && now - lastPeerMessage >= PEER_TIMEOUT) {
      peerConnected = false;
      bothReadyAt = 0;
    }
  }

  checkButton(now);
  now = millis();

  if (!HOST) {
    if (gotMessage) {
      drawScreen();
    }
    return;
  }

  if (peerConnected) {
    if (gameStarted) {
      updateGame(now);
    } else if (readyA && readyB) {
      if (bothReadyAt == 0) {
        bothReadyAt = now;
      }

      if (now - bothReadyAt >= READY_TIME) {
        gameStarted = true;
        lastBallMove = now;
        scoreShownAt = now;
      }
    }
  }

  bool redraw = peerConnected != wasConnected;

  // Host siunčia būseną ir laukdamas, kad B galėtų vėl atsakyti.
  if (now - lastSend >= SEND_INTERVAL) {
    lastSend = now;
    sendState();
    redraw = redraw || peerConnected;
  }

  if (redraw) {
    drawScreen();
  }
}