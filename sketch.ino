/*
  ============================================================
  ESSENZ IGNIS
  TLUD GASIFIER CONTROLLER
  ============================================================

  STM32U585 / Arduino Uno Q

  ============================================================
  JSPI / MAX31856 SPI CONNECTION
  ============================================================

  JSPI:
      PC2 = SPI2 MISO
      PC3 = SPI2 MOSI
      PD1 = SPI2 SCK

  The Arduino SPI object is used.

  IMPORTANT:
      Do NOT use &SPI2.
      Do NOT create SPIClass(SPI2).
      The working MAX31856 implementation uses:

          Adafruit_MAX31856 tc1(TC1_CS);

      together with:

          SPI.begin();
          configureJSPI();

  ============================================================
  MAX31856 CHIP SELECTS
  ============================================================

      TC1 = D10
      TC2 = D9
      TC3 = D8
      TC4 = D7

  ============================================================
  OTHER HARDWARE
  ============================================================

      HX711 DOUT = D4
      HX711 SCK  = D5

      FAN TACH   = D2
      FAN PWM    = D6

      MQ-7       = A0

  ============================================================
*/


#include <Arduino_RouterBridge.h>
#include <SPI.h>
#include <Adafruit_MAX31856.h>
#include "HX711.h"


// ============================================================
// MAX31856 CHIP SELECTS
// ============================================================

#define TC1_CS D10
#define TC2_CS D9
#define TC3_CS D8
#define TC4_CS D7


// ============================================================
// HX711
// ============================================================

#define HX711_DOUT D4
#define HX711_SCK  D5


// ============================================================
// FAN
// ============================================================

#define TACH_PIN     D2
#define FAN_PWM_PIN  D6

#define PULSES_PER_REV 2

// Ignore pulses occurring faster than this.
// Prevents electrical noise from generating impossible RPM.
#define MIN_PULSE_INTERVAL_US 500


// ============================================================
// MQ-7
// ============================================================

#define MQ7_PIN A0

const float ADC_REF_V = 3.3f;
const float ADC_MAX = 16383.0f;

// Example divider:
//
// MQ7 AO ---- 12k ---- A0 ---- 22k ---- GND
//
// Ratio = (12k + 22k) / 22k
//
const float MQ7_DIVIDER_RATIO =
    34.0f / 22.0f;


// ============================================================
// LOAD CELL CALIBRATION
// ============================================================

// CHANGE THIS AFTER LOAD-CELL CALIBRATION
float calibrationFactor = 10000.0f;


// ============================================================
// FAN PWM
// ============================================================

// Set true if the fan controller responds backwards.
bool INVERT_PWM_OUTPUT = false;


// ============================================================
// MAX31856 OBJECTS
//
// IMPORTANT:
//
// These are intentionally constructed exactly like the
// proven four-TC sketch.
//
// DO NOT change these to:
//
//     Adafruit_MAX31856 tc1(TC1_CS, &SPI2);
//
// because SPI2 is not an SPIClass object in this core.
// ============================================================

Adafruit_MAX31856 tc1(TC1_CS);
Adafruit_MAX31856 tc2(TC2_CS);
Adafruit_MAX31856 tc3(TC3_CS);
Adafruit_MAX31856 tc4(TC4_CS);


// ============================================================
// HX711
// ============================================================

HX711 scale;


// ============================================================
// SENSOR VALIDITY
// ============================================================

bool tc1Present = false;
bool tc2Present = false;
bool tc3Present = false;
bool tc4Present = false;


// ============================================================
// SENSOR VALUES
// ============================================================

float temperature1 = NAN;
float temperature2 = NAN;
float temperature3 = NAN;
float temperature4 = NAN;

float coldJunction1 = NAN;
float coldJunction2 = NAN;
float coldJunction3 = NAN;
float coldJunction4 = NAN;

uint8_t fault1 = 0;
uint8_t fault2 = 0;
uint8_t fault3 = 0;
uint8_t fault4 = 0;

float loadKg = NAN;

float fanRPM = 0.0f;

float mq7Voltage = NAN;

int fanPWMPercent = 0;


// ============================================================
// TACHOMETER VARIABLES
// ============================================================

volatile unsigned long tachPulses = 0;
volatile unsigned long lastTachPulseUs = 0;


// ============================================================
// TIMING
// ============================================================

unsigned long lastSensorRead = 0;
unsigned long lastBridgePush = 0;
unsigned long lastStatusPrint = 0;


// ============================================================
// TACHOMETER INTERRUPT
// ============================================================

void tachISR()
{
    unsigned long now = micros();

    if ((now - lastTachPulseUs) >= MIN_PULSE_INTERVAL_US)
    {
        tachPulses++;

        lastTachPulseUs = now;
    }
}


// ============================================================
// FAN PWM
// ============================================================

void setPWM(int percent)
{
    percent = constrain(percent, 0, 100);

    fanPWMPercent = percent;

    int duty =
        map(
            percent,
            0,
            100,
            0,
            255
        );

    if (INVERT_PWM_OUTPUT)
    {
        duty = 255 - duty;
    }

    analogWrite(
        FAN_PWM_PIN,
        duty
    );
}


// ============================================================
// JSPI CONFIGURATION
//
// THIS IS THE IMPORTANT PART.
//
// PC2 = SPI2 MISO
// PC3 = SPI2 MOSI
// PD1 = SPI2 SCK
//
// SPI2 alternate function = AF5
//
// This is copied from the working four-TC sketch.
// ============================================================

void configureJSPI()
{
    // --------------------------------------------------------
    // PC2 = MISO
    // --------------------------------------------------------

    GPIOC->MODER =
        (GPIOC->MODER & ~(0x3UL << (2 * 2))) |
        (0x2UL << (2 * 2));


    // --------------------------------------------------------
    // PC3 = MOSI
    // --------------------------------------------------------

    GPIOC->MODER =
        (GPIOC->MODER & ~(0x3UL << (3 * 2))) |
        (0x2UL << (3 * 2));


    // --------------------------------------------------------
    // PD1 = SCK
    // --------------------------------------------------------

    GPIOD->MODER =
        (GPIOD->MODER & ~(0x3UL << (1 * 2))) |
        (0x2UL << (1 * 2));


    // --------------------------------------------------------
    // PC2 -> AF5
    // --------------------------------------------------------

    GPIOC->AFR[0] =
        (GPIOC->AFR[0] & ~(0xFUL << (2 * 4))) |
        (5UL << (2 * 4));


    // --------------------------------------------------------
    // PC3 -> AF5
    // --------------------------------------------------------

    GPIOC->AFR[0] =
        (GPIOC->AFR[0] & ~(0xFUL << (3 * 4))) |
        (5UL << (3 * 4));


    // --------------------------------------------------------
    // PD1 -> AF5
    // --------------------------------------------------------

    GPIOD->AFR[0] =
        (GPIOD->AFR[0] & ~(0xFUL << (1 * 4))) |
        (5UL << (1 * 4));


    // --------------------------------------------------------
    // HIGH SPEED
    // --------------------------------------------------------

    GPIOC->OSPEEDR =
        (GPIOC->OSPEEDR & ~(0x3UL << (2 * 2))) |
        (0x3UL << (2 * 2));


    GPIOC->OSPEEDR =
        (GPIOC->OSPEEDR & ~(0x3UL << (3 * 2))) |
        (0x3UL << (3 * 2));


    GPIOD->OSPEEDR =
        (GPIOD->OSPEEDR & ~(0x3UL << (1 * 2))) |
        (0x3UL << (1 * 2));


    Monitor.println(
        "JSPI configured:"
    );

    Monitor.println(
        "  PC2 = SPI2 MISO / MAX31856 SDO"
    );

    Monitor.println(
        "  PC3 = SPI2 MOSI / MAX31856 SDI"
    );

    Monitor.println(
        "  PD1 = SPI2 SCK / MAX31856 SCK"
    );
}


// ============================================================
// PRINT FAULT
// ============================================================

void printFault(
    const char *name,
    uint8_t fault
)
{
    Monitor.print(name);

    Monitor.print(
        " fault = 0x"
    );

    if (fault < 0x10)
    {
        Monitor.print("0");
    }

    Monitor.println(
        fault,
        HEX
    );


    if (fault == 0)
    {
        Monitor.print(name);

        Monitor.println(
            " -> NONE"
        );

        return;
    }


    if (fault & MAX31856_FAULT_OPEN)
    {
        Monitor.print(name);

        Monitor.println(
            " -> THERMOCOUPLE OPEN"
        );
    }


    if (fault & MAX31856_FAULT_TCRANGE)
    {
        Monitor.print(name);

        Monitor.println(
            " -> THERMOCOUPLE RANGE"
        );
    }


    if (fault & MAX31856_FAULT_CJRANGE)
    {
        Monitor.print(name);

        Monitor.println(
            " -> COLD JUNCTION RANGE"
        );
    }


    if (fault & MAX31856_FAULT_CJHIGH)
    {
        Monitor.print(name);

        Monitor.println(
            " -> COLD JUNCTION HIGH"
        );
    }


    if (fault & MAX31856_FAULT_CJLOW)
    {
        Monitor.print(name);

        Monitor.println(
            " -> COLD JUNCTION LOW"
        );
    }


    if (fault & MAX31856_FAULT_TCHIGH)
    {
        Monitor.print(name);

        Monitor.println(
            " -> THERMOCOUPLE HIGH"
        );
    }


    if (fault & MAX31856_FAULT_TCLOW)
    {
        Monitor.print(name);

        Monitor.println(
            " -> THERMOCOUPLE LOW"
        );
    }


    if (fault & MAX31856_FAULT_OVUV)
    {
        Monitor.print(name);

        Monitor.println(
            " -> OVER/UNDER VOLTAGE"
        );
    }
}


// ============================================================
// INITIALISE ONE MAX31856
// ============================================================

bool initialiseTC(
    Adafruit_MAX31856 &tc,
    const char *name
)
{
    Monitor.print(
        "Starting "
    );

    Monitor.println(
        name
    );


    if (!tc.begin())
    {
        Monitor.print(
            name
        );

        Monitor.println(
            " -> MAX31856 NOT DETECTED"
        );

        return false;
    }


    tc.setThermocoupleType(
        MAX31856_TCTYPE_K
    );


    Monitor.print(
        name
    );

    Monitor.println(
        " -> MAX31856 DETECTED"
    );


    uint8_t fault =
        tc.readFault();


    printFault(
        name,
        fault
    );


    return true;
}


// ============================================================
// READ ONE THERMOCOUPLE
// ============================================================

void readTC(
    Adafruit_MAX31856 &tc,
    bool present,
    float &temperature,
    float &coldJunction,
    uint8_t &fault
)
{
    if (!present)
    {
        temperature = NAN;
        coldJunction = NAN;
        fault = 0xFF;

        return;
    }


    temperature =
        tc.readThermocoupleTemperature();


    coldJunction =
        tc.readCJTemperature();


    fault =
        tc.readFault();


    // If a hardware fault exists, keep the fault code,
    // but do not send a fake 0.0 temperature.

    if (fault != 0)
    {
        temperature = NAN;
    }
}


// ============================================================
// READ ALL SENSORS
// ============================================================

void readSensors()
{
    // --------------------------------------------------------
    // THERMOCOUPLES
    //
    // Each MAX31856 is read separately.
    // Each has its own CS.
    // --------------------------------------------------------

    readTC(
        tc1,
        tc1Present,
        temperature1,
        coldJunction1,
        fault1
    );


    readTC(
        tc2,
        tc2Present,
        temperature2,
        coldJunction2,
        fault2
    );


    readTC(
        tc3,
        tc3Present,
        temperature3,
        coldJunction3,
        fault3
    );


    readTC(
        tc4,
        tc4Present,
        temperature4,
        coldJunction4,
        fault4
    );


    // --------------------------------------------------------
    // HX711
    // --------------------------------------------------------

    if (scale.is_ready())
    {
        float rawValue =
            scale.get_value(1);

        loadKg =
            rawValue /
            calibrationFactor;
    }
    else
    {
        loadKg = NAN;
    }


    // --------------------------------------------------------
    // MQ-7
    // --------------------------------------------------------

    int rawADC =
        analogRead(MQ7_PIN);


    mq7Voltage =
        (
            rawADC /
            ADC_MAX
        )
        *
        ADC_REF_V
        *
        MQ7_DIVIDER_RATIO;


    // --------------------------------------------------------
    // FAN RPM
    //
    // One-second measurement window.
    // --------------------------------------------------------

    noInterrupts();

    unsigned long pulses =
        tachPulses;

    tachPulses = 0;

    interrupts();


    fanRPM =
        (
            pulses *
            60.0f
        )
        /
        PULSES_PER_REV;
}


// ============================================================
// PRINT SENSOR STATUS
// ============================================================

void printSensorStatus()
{
    Monitor.println();
    Monitor.println(
        "=============================================="
    );

    Monitor.println(
        "[MCU] SENSOR STATUS"
    );

    Monitor.println(
        "=============================================="
    );


    Monitor.print(
        "TC1: "
    );

    Monitor.print(
        temperature1
    );

    Monitor.print(
        " C | CJ: "
    );

    Monitor.print(
        coldJunction1
    );

    Monitor.print(
        " C | FAULT: 0x"
    );

    Monitor.println(
        fault1,
        HEX
    );


    Monitor.print(
        "TC2: "
    );

    Monitor.print(
        temperature2
    );

    Monitor.print(
        " C | CJ: "
    );

    Monitor.print(
        coldJunction2
    );

    Monitor.print(
        " C | FAULT: 0x"
    );

    Monitor.println(
        fault2,
        HEX
    );


    Monitor.print(
        "TC3: "
    );

    Monitor.print(
        temperature3
    );

    Monitor.print(
        " C | CJ: "
    );

    Monitor.print(
        coldJunction3
    );

    Monitor.print(
        " C | FAULT: 0x"
    );

    Monitor.println(
        fault3,
        HEX
    );


    Monitor.print(
        "TC4: "
    );

    Monitor.print(
        temperature4
    );

    Monitor.print(
        " C | CJ: "
    );

    Monitor.print(
        coldJunction4
    );

    Monitor.print(
        " C | FAULT: 0x"
    );

    Monitor.println(
        fault4,
        HEX
    );


    Monitor.print(
        "Weight: "
    );

    Monitor.print(
        loadKg
    );

    Monitor.println(
        " kg"
    );


    Monitor.print(
        "Fan: "
    );

    Monitor.print(
        fanRPM
    );

    Monitor.print(
        " RPM | PWM: "
    );

    Monitor.print(
        fanPWMPercent
    );

    Monitor.println(
        "%"
    );


    Monitor.print(
        "MQ-7: "
    );

    Monitor.print(
        mq7Voltage
    );

    Monitor.println(
        " V"
    );


    Monitor.println(
        "=============================================="
    );

    Monitor.println();
}


// ============================================================
// SETUP
// ============================================================

void setup()
{
    // --------------------------------------------------------
    // MONITOR
    // --------------------------------------------------------

    Monitor.begin(115200);

    delay(1000);


    Monitor.println();
    Monitor.println(
        "================================================"
    );

    Monitor.println(
        "ESSENZ IGNIS"
    );

    Monitor.println(
        "TLUD GASIFIER CONTROLLER"
    );

    Monitor.println(
        "FOUR MAX31856 + HX711 + FAN + MQ-7"
    );

    Monitor.println(
        "================================================"
    );


    // --------------------------------------------------------
    // CHIP SELECTS
    // --------------------------------------------------------

    pinMode(
        TC1_CS,
        OUTPUT
    );

    pinMode(
        TC2_CS,
        OUTPUT
    );

    pinMode(
        TC3_CS,
        OUTPUT
    );

    pinMode(
        TC4_CS,
        OUTPUT
    );


    // Deselect all MAX31856 boards.

    digitalWrite(
        TC1_CS,
        HIGH
    );

    digitalWrite(
        TC2_CS,
        HIGH
    );

    digitalWrite(
        TC3_CS,
        HIGH
    );

    digitalWrite(
        TC4_CS,
        HIGH
    );


    Monitor.println();
    Monitor.println(
        "MAX31856 CHIP SELECTS:"
    );

    Monitor.println(
        "  TC1 = D10"
    );

    Monitor.println(
        "  TC2 = D9"
    );

    Monitor.println(
        "  TC3 = D8"
    );

    Monitor.println(
        "  TC4 = D7"
    );


    // --------------------------------------------------------
    // BRIDGE
    // --------------------------------------------------------

    Monitor.println();
    Monitor.println(
        "Starting Bridge..."
    );


    if (!Bridge.begin())
    {
        Monitor.println(
            "ERROR: Bridge.begin() FAILED"
        );
    }
    else
    {
        Monitor.println(
            "Bridge started."
        );
    }


    // --------------------------------------------------------
    // SPI
    // --------------------------------------------------------
    //
    // IMPORTANT:
    //
    // We intentionally use SPI.begin().
    //
    // DO NOT:
    //
    //     SPI2.begin()
    //
    // DO NOT:
    //
    //     &SPI2
    //
    // --------------------------------------------------------

    Monitor.println();
    Monitor.println(
        "Starting Arduino SPI..."
    );


    SPI.begin();


    Monitor.println(
        "SPI.begin() completed."
    );


    // --------------------------------------------------------
    // JSPI PINMUX
    // --------------------------------------------------------

    Monitor.println();
    Monitor.println(
        "Configuring JSPI..."
    );


    configureJSPI();


    // --------------------------------------------------------
    // MAX31856
    // --------------------------------------------------------

    Monitor.println();
    Monitor.println(
        "Initialising MAX31856 devices..."
    );


    tc1Present =
        initialiseTC(
            tc1,
            "TC1"
        );


    tc2Present =
        initialiseTC(
            tc2,
            "TC2"
        );


    tc3Present =
        initialiseTC(
            tc3,
            "TC3"
        );


    tc4Present =
        initialiseTC(
            tc4,
            "TC4"
        );


    // --------------------------------------------------------
    // HX711
    // --------------------------------------------------------

    Monitor.println();
    Monitor.println(
        "Starting HX711..."
    );


    scale.begin(
        HX711_DOUT,
        HX711_SCK
    );


    delay(500);


    if (scale.is_ready())
    {
        Monitor.println(
            "HX711 READY"
        );


        Monitor.println(
            "Remove all load - taring..."
        );


        delay(2000);


        scale.tare(10);


        Monitor.println(
            "HX711 TARE DONE"
        );
    }
    else
    {
        Monitor.println(
            "HX711 NOT READY"
        );
    }


    // --------------------------------------------------------
    // FAN TACH
    // --------------------------------------------------------

    pinMode(
        TACH_PIN,
        INPUT
    );


    attachInterrupt(
        digitalPinToInterrupt(
            TACH_PIN
        ),
        tachISR,
        FALLING
    );


    // --------------------------------------------------------
    // FAN PWM
    // --------------------------------------------------------

    pinMode(
        FAN_PWM_PIN,
        OUTPUT
    );


    setPWM(0);


    // --------------------------------------------------------
    // MQ-7
    // --------------------------------------------------------

    pinMode(
        MQ7_PIN,
        INPUT
    );


    // --------------------------------------------------------
    // REGISTER PWM CALLBACK
    // --------------------------------------------------------

    Monitor.println();
    Monitor.println(
        "Registering set_pwm..."
    );


    if (!Bridge.provide(
        "set_pwm",
        setPWM
    ))
    {
        Monitor.println(
            "ERROR: REGISTER set_pwm FAILED"
        );
    }
    else
    {
        Monitor.println(
            "[BRIDGE] REGISTER set_pwm OK"
        );
    }


    // --------------------------------------------------------
    // INITIAL SENSOR READ
    // --------------------------------------------------------

    readSensors();


    printSensorStatus();


    Monitor.println();
    Monitor.println(
        "=============================================="
    );

    Monitor.println(
        "             MCU READY"
    );

    Monitor.println(
        "=============================================="
    );

    Monitor.println();
}


// ============================================================
// LOOP
// ============================================================

void loop()
{
    unsigned long now =
        millis();


    // --------------------------------------------------------
    // SENSOR UPDATE
    // --------------------------------------------------------

    if (
        now -
        lastSensorRead
        >=
        1000
    )
    {
        lastSensorRead =
            now;


        readSensors();


        // Print status every 5 seconds.

        if (
            now -
            lastStatusPrint
            >=
            5000
        )
        {
            lastStatusPrint =
                now;

            printSensorStatus();
        }
    }


    // --------------------------------------------------------
    // BRIDGE UPDATE
    // --------------------------------------------------------

    if (
        now -
        lastBridgePush
        >=
        1000
    )
    {
        lastBridgePush =
            now;


        Bridge.notify(
            "update_sensor_data",

            // TC1
            (float)temperature1,
            (float)coldJunction1,
            (int)fault1,

            // TC2
            (float)temperature2,
            (float)coldJunction2,
            (int)fault2,

            // TC3
            (float)temperature3,
            (float)coldJunction3,
            (int)fault3,

            // TC4
            (float)temperature4,
            (float)coldJunction4,
            (int)fault4,

            // Load cell
            (float)loadKg,

            // Fan
            (float)fanRPM,

            // PWM
            (int)fanPWMPercent,

            // MQ-7
            (float)mq7Voltage
        );
    }
}