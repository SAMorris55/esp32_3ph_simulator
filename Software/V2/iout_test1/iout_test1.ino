// 3-phase simulator V2
// 6 sine outputs + current amplitude + current phase shift + real phase swap
//
// Voltage outputs:
//   VA = GPIO25
//   VB = GPIO26
//   VC = GPIO27
//
// Current outputs:
//   IA = GPIO14
//   IB = GPIO16
//   IC = GPIO17
//
// Pots:
//   Current amplitude = GPIO35
//   Current phase     = GPIO32
//
// Switch:
//   Phase swap        = GPIO18   (active LOW with INPUT_PULLUP)
//
// Notes:
// - Normal mode: ABC
// - Swap mode:   ACB
// - Voltage and current both swap consistently
// - Current amplitude scales around fixed midpoint
// - Current phase shifts relative to voltage

#include <Arduino.h>
#include "driver/mcpwm_prelude.h"
#include "driver/gptimer.h"
#include "driver/gpio.h"

#define TIMER_RES_HZ    10000000
#define SINE_FREQ       400
#define SINE_SAMPLES    96
#define PWM_PERIOD      250

// Voltage outputs
#define VA_PIN 25
#define VB_PIN 26
#define VC_PIN 27

// Current outputs
#define IA_PIN 14
#define IB_PIN 16
#define IC_PIN 17

// Pot inputs
#define I_GAIN_PIN      35
#define PHASE_POT_PIN   32
#define V_GAIN_PIN 34

// Switch input
#define PHASE_SWAP_PIN  18
#define PHASE_LOSS_PIN 19

// MCPWM
mcpwm_timer_handle_t timer;
mcpwm_oper_handle_t operA, operB, operC;
mcpwm_cmpr_handle_t cmpA1, cmpA2;
mcpwm_cmpr_handle_t cmpB1, cmpB2;
mcpwm_cmpr_handle_t cmpC1, cmpC2;
mcpwm_gen_handle_t genVA, genIA;
mcpwm_gen_handle_t genVB, genIB;
mcpwm_gen_handle_t genVC, genIC;

// GPTimer
gptimer_handle_t gptimer = NULL;

// Sine table
uint16_t sineTable[SINE_SAMPLES];
volatile uint16_t idx = 0;

// Controls shared between loop() and ISR
volatile uint16_t voltageScale = 4095;
volatile uint16_t currentScale = 4095;   // 0..4095
volatile int16_t phaseOffset = 0;        // about -32..+32 samples

bool IRAM_ATTR onTimer(gptimer_handle_t timer,
                       const gptimer_alarm_event_data_t *edata,
                       void *user_ctx)
{
    // Read swap switch directly inside ISR
    // INPUT_PULLUP: open = 1, closed = 0
    bool swap = (gpio_get_level((gpio_num_t)PHASE_SWAP_PIN) == 0);
    bool phaseLoss = (gpio_get_level((gpio_num_t)PHASE_LOSS_PIN) == 0);

    // Use +32 sample spacing for 120 degrees
    const uint16_t PH120 = SINE_SAMPLES / 3;       // 32
    const uint16_t PH240 = (2 * SINE_SAMPLES) / 3; // 64
    const int MID = PWM_PERIOD / 2;  // 125
    // ----------------------------
    // Voltage phase indices
    // ----------------------------
    uint16_t vIdxA = idx;
    uint16_t vIdxB, vIdxC;

    if (!swap) {
        // Normal ABC
        vIdxB = (idx + PH120) % SINE_SAMPLES;
        vIdxC = (idx + PH240) % SINE_SAMPLES;
    } else {
        // Real swap: ACB
        vIdxB = (idx + PH240) % SINE_SAMPLES;
        vIdxC = (idx + PH120) % SINE_SAMPLES;
    }

    // ----------------------------
    // Current phase indices
    // ----------------------------
    // Phase offset is applied to the current set only
    int16_t base = idx + phaseOffset;

    uint16_t iIdxA = (base + SINE_SAMPLES) % SINE_SAMPLES;
    uint16_t iIdxB, iIdxC;

    if (!swap) {
        // Normal ABC
        iIdxB = (base + PH120 + SINE_SAMPLES) % SINE_SAMPLES;
        iIdxC = (base + PH240 + SINE_SAMPLES) % SINE_SAMPLES;
    } else {
        // Real swap: ACB
        iIdxB = (base + PH240 + SINE_SAMPLES) % SINE_SAMPLES;
        iIdxC = (base + PH120 + SINE_SAMPLES) % SINE_SAMPLES;
    }



    // Look up voltage waveform values
    // const int MID = PWM_PERIOD / 2;

    int16_t vA_ac = (int16_t)sineTable[vIdxA] - MID;
    int16_t vB_ac = (int16_t)sineTable[vIdxB] - MID;
    int16_t vC_ac = (int16_t)sineTable[vIdxC] - MID;

    uint16_t vA = MID + ((int32_t)vA_ac * voltageScale) / 4095;
    uint16_t vB = MID + ((int32_t)vB_ac * voltageScale) / 4095;
    uint16_t vC = MID + ((int32_t)vC_ac * voltageScale) / 4095;
    if (phaseLoss) {
    vA = MID;   // collapse to midpoint (no AC)
    }




    // Look up current waveform values
    uint16_t rawIA = sineTable[iIdxA];
    uint16_t rawIB = sineTable[iIdxB];
    uint16_t rawIC = sineTable[iIdxC];

    // Voltage outputs unchanged
    mcpwm_comparator_set_compare_value(cmpA1, vA);
    mcpwm_comparator_set_compare_value(cmpB1, vB);
    mcpwm_comparator_set_compare_value(cmpC1, vC);

    // Current outputs: fixed midpoint, variable AC amplitude
    

    int16_t aA = (int16_t)rawIA - MID;
    int16_t aB = (int16_t)rawIB - MID;
    int16_t aC = (int16_t)rawIC - MID;

    int16_t iA_val = MID + ((int32_t)aA * currentScale) / 4095;
    int16_t iB_val = MID + ((int32_t)aB * currentScale) / 4095;
    
    int16_t iC_val = MID + ((int32_t)aC * currentScale) / 4095;
    if (phaseLoss) {
    iA_val = MID;
    }


    // Clamp to valid compare range
    if (iA_val < 0) iA_val = 0;
    if (iA_val > PWM_PERIOD) iA_val = PWM_PERIOD;
    if (iB_val < 0) iB_val = 0;
    if (iB_val > PWM_PERIOD) iB_val = PWM_PERIOD;
    if (iC_val < 0) iC_val = 0;
    if (iC_val > PWM_PERIOD) iC_val = PWM_PERIOD;

    mcpwm_comparator_set_compare_value(cmpA2, iA_val);
    mcpwm_comparator_set_compare_value(cmpB2, iB_val);
    mcpwm_comparator_set_compare_value(cmpC2, iC_val);

    idx++;
    if (idx >= SINE_SAMPLES) idx = 0;

    return true;
}

void setup()
{
    Serial.begin(115200);

    analogReadResolution(12);
    pinMode(PHASE_SWAP_PIN, INPUT_PULLUP);
    pinMode(PHASE_LOSS_PIN, INPUT_PULLUP);

    // Build sine table scaled to PWM period
    for (int i = 0; i < SINE_SAMPLES; i++) {
        float s = (sinf(2 * PI * i / SINE_SAMPLES) + 1.0f) * 0.5f;
        sineTable[i] = (uint16_t)(s * PWM_PERIOD);
    }

    // TIMER
    mcpwm_timer_config_t tcfg = {};
    tcfg.group_id = 0;
    tcfg.clk_src = MCPWM_TIMER_CLK_SRC_DEFAULT;
    tcfg.resolution_hz = TIMER_RES_HZ;
    tcfg.period_ticks = PWM_PERIOD;
    tcfg.count_mode = MCPWM_TIMER_COUNT_MODE_UP;

    mcpwm_new_timer(&tcfg, &timer);

    // OPERATORS
    mcpwm_operator_config_t ocfg = {};
    ocfg.group_id = 0;

    mcpwm_new_operator(&ocfg, &operA);
    mcpwm_new_operator(&ocfg, &operB);
    mcpwm_new_operator(&ocfg, &operC);

    mcpwm_operator_connect_timer(operA, timer);
    mcpwm_operator_connect_timer(operB, timer);
    mcpwm_operator_connect_timer(operC, timer);

    // COMPARATORS
    mcpwm_comparator_config_t ccfg = {};
    ccfg.flags.update_cmp_on_tez = true;

    mcpwm_new_comparator(operA, &ccfg, &cmpA1);
    mcpwm_new_comparator(operA, &ccfg, &cmpA2);

    mcpwm_new_comparator(operB, &ccfg, &cmpB1);
    mcpwm_new_comparator(operB, &ccfg, &cmpB2);

    mcpwm_new_comparator(operC, &ccfg, &cmpC1);
    mcpwm_new_comparator(operC, &ccfg, &cmpC2);

    // GENERATORS
    mcpwm_generator_config_t gcfg = {};

    gcfg.gen_gpio_num = VA_PIN;
    mcpwm_new_generator(operA, &gcfg, &genVA);

    gcfg.gen_gpio_num = IA_PIN;
    mcpwm_new_generator(operA, &gcfg, &genIA);

    gcfg.gen_gpio_num = VB_PIN;
    mcpwm_new_generator(operB, &gcfg, &genVB);

    gcfg.gen_gpio_num = IB_PIN;
    mcpwm_new_generator(operB, &gcfg, &genIB);

    gcfg.gen_gpio_num = VC_PIN;
    mcpwm_new_generator(operC, &gcfg, &genVC);

    gcfg.gen_gpio_num = IC_PIN;
    mcpwm_new_generator(operC, &gcfg, &genIC);

    // ACTIONS
    #define SET_ACTION(gen, cmp) \
        mcpwm_generator_set_action_on_timer_event(gen, \
            MCPWM_GEN_TIMER_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP, MCPWM_TIMER_EVENT_EMPTY, MCPWM_GEN_ACTION_HIGH)); \
        mcpwm_generator_set_action_on_compare_event(gen, \
            MCPWM_GEN_COMPARE_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP, cmp, MCPWM_GEN_ACTION_LOW));

    SET_ACTION(genVA, cmpA1);
    SET_ACTION(genIA, cmpA2);

    SET_ACTION(genVB, cmpB1);
    SET_ACTION(genIB, cmpB2);

    SET_ACTION(genVC, cmpC1);
    SET_ACTION(genIC, cmpC2);

    mcpwm_timer_enable(timer);
    mcpwm_timer_start_stop(timer, MCPWM_TIMER_START_NO_STOP);

    // GPTIMER
    gptimer_config_t gcfg_timer = {};
    gcfg_timer.clk_src = GPTIMER_CLK_SRC_DEFAULT;
    gcfg_timer.direction = GPTIMER_COUNT_UP;
    gcfg_timer.resolution_hz = 1000000;

    gptimer_new_timer(&gcfg_timer, &gptimer);

    gptimer_event_callbacks_t cbs = {};
    cbs.on_alarm = onTimer;
    gptimer_register_event_callbacks(gptimer, &cbs, NULL);

    uint32_t alarm_count = 1000000UL / (SINE_FREQ * SINE_SAMPLES);

    gptimer_alarm_config_t alarm = {};
    alarm.alarm_count = alarm_count;
    alarm.flags.auto_reload_on_alarm = true;

    gptimer_set_alarm_action(gptimer, &alarm);
    gptimer_enable(gptimer);
    gptimer_start(gptimer);

    Serial.println("6-channel MCPWM running");
    Serial.println("Current amplitude pot on GPIO35");
    Serial.println("Current phase pot on GPIO32");
    Serial.println("Phase swap switch on GPIO18");
}

void loop()
{
    //Read voltage amplitude pot
    uint16_t rawV = analogRead(V_GAIN_PIN);
    voltageScale = rawV;

    // Read current amplitude pot
    uint16_t rawGain = analogRead(I_GAIN_PIN);
    currentScale = rawGain;

    // Read phase pot and map 0..4095 to about -32..+32 samples
    uint16_t rawPhase = analogRead(PHASE_POT_PIN);
    phaseOffset = ((int32_t)rawPhase * 64 / 4095) - 32;

    static uint32_t lastPrint = 0;
    if (millis() - lastPrint > 500) {
        lastPrint = millis();
        int swapLevel = gpio_get_level((gpio_num_t)PHASE_SWAP_PIN);

        Serial.print("I_GAIN = ");
        Serial.print(rawGain);
        Serial.print("   PHASE = ");
        Serial.print(rawPhase);
        Serial.print("   phaseOffset = ");
        Serial.print(phaseOffset);
        Serial.print("   swap pin = ");
        Serial.print(swapLevel);
        Serial.print("   mode = ");
        Serial.println(swapLevel == 0 ? "ACB" : "ABC");
    }
}