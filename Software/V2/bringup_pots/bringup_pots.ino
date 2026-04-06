// Potentiometer ADC Test

#define POT_VOLTAGE 34   // Voltage amplitude control
#define POT_CURRENT 35   // Current amplitude control
#define POT_PHASE   32   // Phase / lag control

void setup() {
  Serial.begin(115200);

  // ADC pins are input-only, no pinMode needed
  Serial.println("Potentiometer Test Starting...");
}

void loop() {
  int v_val = analogRead(POT_VOLTAGE);
  int i_val = analogRead(POT_CURRENT);
  int p_val = analogRead(POT_PHASE);

  Serial.print("V: "); Serial.print(v_val);
  Serial.print(" | I: "); Serial.print(i_val);
  Serial.print(" | Phase: "); Serial.println(p_val);

  delay(200);
}