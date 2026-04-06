// 3-Phase Simulator V2
// Current Output Toggle Test
// Toggles IA, IB, IC at 1 Hz for wiring verification

#define IA_PIN 14
#define IB_PIN 16
#define IC_PIN 17

void setup() {
  Serial.begin(115200);

  pinMode(IA_PIN, OUTPUT);
  pinMode(IB_PIN, OUTPUT);
  pinMode(IC_PIN, OUTPUT);

  Serial.println("Current Output Toggle Test Starting...");
}

void loop() {
  // ALL HIGH
  digitalWrite(IA_PIN, HIGH);
  digitalWrite(IB_PIN, HIGH);
  digitalWrite(IC_PIN, HIGH);
  Serial.println("HIGH");
  delay(1000);

  // ALL LOW
  digitalWrite(IA_PIN, LOW);
  digitalWrite(IB_PIN, LOW);
  digitalWrite(IC_PIN, LOW);
  Serial.println("LOW");
  delay(1000);
}