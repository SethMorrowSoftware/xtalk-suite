/*
 * serialxt-board - an Arduino that speaks the language of serialxt's simulated board.
 *
 * serialxt's "sim:board" is a small board that needs no hardware: it says READY, sends
 * a reading every second and answers a few commands. This sketch makes a real board
 * say and do the same, so a stack written against "sim:board" talks to the real one
 * with only the port's name changed, and the Serial Bench demo
 * (examples/serial-bench.livecodescript) draws what it sends: click the board's port in
 * the demo's list.
 *
 * It sends, at 9600 baud, each line ended as Serial.println ends one:
 *
 *   READY serialxt board                    once, when the board starts
 *   n=1 temp=21.5 light=300 led=0           a reading, every second
 *
 * and answers these, each ended by a line feed, a carriage return or both, in any case:
 *
 *   PING        PONG
 *   ID          ID serialxt board 1
 *   LED ON      OK LED ON                   the board's own lamp
 *   LED OFF     OK LED OFF
 *   LED?        LED ON  or  LED OFF
 *   RATE 250    OK RATE 250                 milliseconds between readings, 10 to 60000;
 *                                           RATE 0 stops them
 *   ECHO text   text
 *   HELP        the list of commands
 *   else        ERR unknown command: <what was sent>
 *
 * Only the two greetings differ from the simulated board's, which says "simulated".
 *
 * WIRING. None is needed. "light" is what pin A0 reads, 0 to 1023, and "temp" is pin A1
 * read as a TMP36 temperature sensor on a 5 volt board, in degrees Celsius. With nothing
 * on a pin its number wanders, which is still something to draw.
 *
 * BOARDS. Written for the boards that restart when their port is opened (Uno, Nano,
 * Mega), which is what makes READY arrive each time. A board with USB of its own
 * (Leonardo, Micro) does not restart: it greets once, the first time its port is opened,
 * so a stack should take any line at all as proof that the board is there.
 *
 * STATUS. Held to the simulated board by serialxt's tests/board-sketch, which builds
 * this for an Uno, runs it on an emulated one and wants the same answers from both.
 * See serialxt's README for whether a real board has run it yet.
 *
 * MIT licensed, as serialxt is.
 */

const unsigned long kBaud = 9600;
const byte kLineMax = 80;          /* the longest command; the simulated board's limit */
const byte kLightPin = A0;
const byte kTempPin = A1;

char gLine[kLineMax + 1];          /* the command that is arriving */
byte gLineLength = 0;
unsigned long gRate = 1000;        /* milliseconds between readings; 0 sends none */
unsigned long gLastReading = 0;    /* millis() when the last one was due */
unsigned long gCount = 0;          /* readings sent since the board started */
bool gLed = false;

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);
  Serial.begin(kBaud);
  while (!Serial) {
    /* a board with USB of its own waits here until its port is opened */
  }
  Serial.println(F("READY serialxt board"));
  gLastReading = millis();
}

void loop() {
  if (gRate > 0 && millis() - gLastReading >= gRate) {
    gLastReading += gRate;
    sendReading();
  }
  while (Serial.available() > 0) {
    takeByte((char)Serial.read());
  }
}

/* A line is a command once its ending arrives. An empty line is nothing, so a
 * carriage return and a line feed together end one command, not two. */
void takeByte(char c) {
  if (c == '\r' || c == '\n') {
    if (gLineLength > 0) {
      gLine[gLineLength] = 0;
      command();
      gLineLength = 0;
    }
    return;
  }
  if (c < 0x20 || c > 0x7e) {
    return;                        /* not a printable character: left out */
  }
  if (gLineLength >= kLineMax) {
    gLineLength = 0;
    Serial.println(F("ERR line too long"));
    return;
  }
  gLine[gLineLength++] = c;
}

void command() {
  if (strcasecmp_P(gLine, PSTR("PING")) == 0) {
    Serial.println(F("PONG"));
  } else if (strcasecmp_P(gLine, PSTR("ID")) == 0) {
    Serial.println(F("ID serialxt board 1"));
  } else if (strcasecmp_P(gLine, PSTR("LED ON")) == 0) {
    gLed = true;
    digitalWrite(LED_BUILTIN, HIGH);
    Serial.println(F("OK LED ON"));
  } else if (strcasecmp_P(gLine, PSTR("LED OFF")) == 0) {
    gLed = false;
    digitalWrite(LED_BUILTIN, LOW);
    Serial.println(F("OK LED OFF"));
  } else if (strcasecmp_P(gLine, PSTR("LED?")) == 0) {
    if (gLed) {
      Serial.println(F("LED ON"));
    } else {
      Serial.println(F("LED OFF"));
    }
  } else if (strncasecmp_P(gLine, PSTR("RATE "), 5) == 0) {
    setRate(gLine + 5);
  } else if (strncasecmp_P(gLine, PSTR("ECHO "), 5) == 0) {
    Serial.println(gLine + 5);
  } else if (strcasecmp_P(gLine, PSTR("HELP")) == 0) {
    Serial.println(F("COMMANDS PING, ID, LED ON, LED OFF, LED?, RATE ms, ECHO text, HELP"));
  } else {
    Serial.print(F("ERR unknown command: "));
    Serial.println(gLine);
  }
}

/* RATE takes digits only: 0, or 10 to 60000. The next reading comes one whole wait
 * after the command. */
void setRate(const char *digits) {
  unsigned long value = 0;
  bool ok = (*digits != 0);
  for (; *digits != 0; digits++) {
    if (*digits < '0' || *digits > '9' || value > 100000UL) {
      ok = false;
      break;
    }
    value = value * 10 + (unsigned long)(*digits - '0');
  }
  if (!ok || (value != 0 && (value < 10 || value > 60000UL))) {
    Serial.println(F("ERR RATE takes 0, or 10 to 60000 milliseconds"));
    return;
  }
  gRate = value;
  gLastReading = millis();
  Serial.print(F("OK RATE "));
  Serial.println(gRate);
}

void sendReading() {
  /* A TMP36 gives 10 millivolts a degree and 500 at 0 degrees. On a 3.3 volt board
   * put 3300 for 5000. */
  long millivolts = (long)analogRead(kTempPin) * 5000L / 1024L;
  long tenths = millivolts - 500L;
  gCount += 1;
  Serial.print(F("n="));
  Serial.print(gCount);
  Serial.print(F(" temp="));
  if (tenths < 0) {
    Serial.print('-');
    tenths = -tenths;
  }
  Serial.print(tenths / 10);
  Serial.print('.');
  Serial.print(tenths % 10);
  Serial.print(F(" light="));
  Serial.print(analogRead(kLightPin));
  Serial.print(F(" led="));
  Serial.println(gLed ? 1 : 0);
}
