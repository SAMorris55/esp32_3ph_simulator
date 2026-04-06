#define SWAP_PIN 18
#define LOSS_PIN 19

void setup() {
  Serial.begin(115200);

  pinMode(SWAP_PIN, INPUT_PULLUP);
  pinMode(LOSS_PIN, INPUT_PULLUP);

  Serial.println("Switch Test Starting...");
}

void loop() {
  int swapState = digitalRead(SWAP_PIN);
  int lossState = digitalRead(LOSS_PIN);

  Serial.print("SWAP: ");
  Serial.print(swapState);
  Serial.print("   LOSS: ");
  Serial.println(lossState);

  delay(200);
}