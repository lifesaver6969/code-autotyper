#include <Keyboard.h>

// --- Configuration ---
const int TARGET_WPM = 60;                       // Fixed typing speed (5 chars = 1 word)
const unsigned long START_DELAY = 3000;          // Time (ms) to click into your code editor
const size_t MAX_BUFFER_SIZE = 1500;             // Safe limit for Leonardo's 2.5 KB SRAM
const bool EDITOR_SPLITS_BRACES_ON_ENTER = true; // true for Monaco, CodeMirror, LeetCode, HackerRank, etc.
const bool DISMISS_AUTOCOMPLETE = false;         // Set true if editor autocomplete eats Enter (keep false if using Vim mode)

const unsigned long CHAR_INTERVAL_US = 12000000UL / TARGET_WPM;
const size_t MAX_BRACKET_DEPTH = 64;

struct BracketEntry {
  char openChar;
  bool multiline;
};

char inputBuffer[MAX_BUFFER_SIZE];
BracketEntry bracketStack[MAX_BRACKET_DEPTH];
size_t bracketDepth = 0;

unsigned long nextDeadlineUs = 0;
size_t keystrokesSent = 0;

bool isOpenBracket(char c) {
  return (c == '(' || c == '[' || c == '{');
}

bool isCloseBracket(char c) {
  return (c == ')' || c == ']' || c == '}');
}

char matchingOpen(char closeChar) {
  if (closeChar == ')') return '(';
  if (closeChar == ']') return '[';
  if (closeChar == '}') return '{';
  return '\0';
}

void pushBracket(char openChar) {
  if (bracketDepth < MAX_BRACKET_DEPTH) {
    bracketStack[bracketDepth].openChar = openChar;
    bracketStack[bracketDepth].multiline = false;
    bracketDepth++;
  }
}

void waitForNextKeystroke() {
  keystrokesSent++;
  nextDeadlineUs += CHAR_INTERVAL_US;

  if ((long)(micros() - nextDeadlineUs) > 0) {
    nextDeadlineUs = micros() + CHAR_INTERVAL_US;
  }
  while ((long)(micros() - nextDeadlineUs) < 0) {
    ;
  }
}

void typeKey(uint8_t k) {
  Keyboard.write(k);
  waitForNextKeystroke();
}

void setup() {
  Serial.begin(115200);
  Keyboard.begin();

  while (!Serial) {
    ; // Wait for USB Serial connection
  }

  Serial.println("Ready for multi-line code.");
}

void loop() {
  if (Serial.available() > 0) {
    size_t len = 0;
    unsigned long lastByteTime = millis();

    // Capture full multi-line stream until 150 ms of silence
    while (millis() - lastByteTime < 150) {
      while (Serial.available() > 0) {
        char c = Serial.read();
        lastByteTime = millis();

        if (len < MAX_BUFFER_SIZE - 1) {
          inputBuffer[len++] = c;
        }
      }
    }
    inputBuffer[len] = '\0';

    while (len > 0 && (inputBuffer[len - 1] == '\n' || inputBuffer[len - 1] == '\r')) {
      inputBuffer[--len] = '\0';
    }

    if (len == 0) return;

    // Count received lines so you can verify newlines were preserved
    size_t lineCount = 1;
    for (size_t k = 0; k < len; k++) {
      if (inputBuffer[k] == '\n') {
        lineCount++;
      }
    }

    Serial.print("Received ");
    Serial.print(len);
    Serial.print(" chars (");
    Serial.print(lineCount);
    Serial.println(" lines). Focus your editor within 3 seconds...");
    delay(START_DELAY);

    bracketDepth = 0;
    keystrokesSent = 0;
    bool atLineStart = true;

    unsigned long startTimeUs = micros();
    nextDeadlineUs = startTimeUs;

    size_t i = 0;
    while (i < len) {
      char c = inputBuffer[i];

      if (c == '\r') {
        i++;
        continue;
      }

      // 1. Strip leading spaces/tabs on each new line (editor auto-indents)
      if (atLineStart && (c == ' ' || c == '\t')) {
        i++;
        continue;
      }

      // 2. Handle newlines
      if (c == '\n') {
        size_t nextIdx = i + 1;
        while (nextIdx < len && (inputBuffer[nextIdx] == ' ' || inputBuffer[nextIdx] == '\t' || inputBuffer[nextIdx] == '\r')) {
          nextIdx++;
        }

        // Step onto and past the editor's pre-created closing bracket line
        if (EDITOR_SPLITS_BRACES_ON_ENTER && nextIdx < len && isCloseBracket(inputBuffer[nextIdx]) &&
            bracketDepth > 0 &&
            bracketStack[bracketDepth - 1].openChar == matchingOpen(inputBuffer[nextIdx]) &&
            bracketStack[bracketDepth - 1].multiline) {
          bracketDepth--;
          typeKey(KEY_DOWN_ARROW);
          typeKey(KEY_END);
          atLineStart = false;
          i = nextIdx + 1;
          continue;
        }

        // Mark top bracket as multiline if Enter was pressed right after opening it
        if (bracketDepth > 0 && !atLineStart) {
          size_t prevIdx = i;
          while (prevIdx > 0 && (inputBuffer[prevIdx - 1] == '\r' || inputBuffer[prevIdx - 1] == ' ' || inputBuffer[prevIdx - 1] == '\t')) {
            prevIdx--;
          }
          if (prevIdx > 0 && inputBuffer[prevIdx - 1] == bracketStack[bracketDepth - 1].openChar) {
            bracketStack[bracketDepth - 1].multiline = true;
          }
        }

        if (DISMISS_AUTOCOMPLETE) {
          Keyboard.write(KEY_ESC);
        }
        typeKey(KEY_RETURN);
        atLineStart = true;
        i++;
        continue;
      }

      atLineStart = false;

      // 3. Opening bracket
      if (isOpenBracket(c)) {
        pushBracket(c);
        typeKey((uint8_t)c);
        i++;
        continue;
      }

      // 4. Closing bracket -> move right past auto-inserted closing bracket
      if (isCloseBracket(c)) {
        if (bracketDepth > 0 && bracketStack[bracketDepth - 1].openChar == matchingOpen(c)) {
          bracketDepth--;
          typeKey(KEY_RIGHT_ARROW);
        } else {
          typeKey((uint8_t)c);
        }
        i++;
        continue;
      }

      // 5. Regular character
      typeKey((uint8_t)c);
      i++;
    }

    unsigned long elapsedUs = micros() - startTimeUs;
    float actualWpm = (keystrokesSent * 12000000.0) / elapsedUs;

    Serial.print("Done. Sent ");
    Serial.print(keystrokesSent);
    Serial.print(" keystrokes at ");
    Serial.print(actualWpm, 1);
    Serial.println(" WPM.");
  }
}