#include <Arduino.h>
#include <Wire.h>

#define XPOWERS_CHIP_AXP2101
#include <XPowersLib.h>

extern "C" {
#include "device.h"
#include "crit.h"
}

/*
 * Power, both backlights and the headphone amp. The thresholds below are
 * the stock firmware's, including the low-battery shutdown. They are part
 * of the charging behaviour of the pack; leave them as they are.
 *
 * PA13 is the Pico's reset. It stays low until the keyboard is ready, then
 * high. PA8 is the LCD backlight, PC8 the keyboard backlight.
 */

static const uint8_t row_pins[KBD_ROWS] = {PA0, PA1, PA2, PA3, PA4, PA5, PA6};
static const uint8_t col_pins[KBD_COLS] = {
    PC0, PC1, PC2, PC3, PC4, PC5, PC6, PC7};
static const uint8_t btn_pins[KBD_BTNS] = {
    PB0, PB1, PB2, PB3, PB4, PB5, PB6, PB7, PB12, PB13, PB14, PB15};

static const uint8_t pmu_sda = PB11;
static const uint8_t pmu_scl = PB10;
static const uint8_t pmu_irq_pin = PC9;

static TwoWire Wire2(pmu_sda, pmu_scl);
static XPowersPMU PMU;
static HardwareSerial debug_uart(PA10, PA9);

static volatile uint8_t pmu_flag = 0;
static bool pmu_online;
static uint8_t headphone = LOW;
static unsigned long battery_tick = 0;
static unsigned int low_bat_count = 0;
static uint8_t indicator_level = LOW;
static uint8_t battery_flashes;
static uint32_t flash_started_ms;

static const uint32_t flash_on_ms = 400;
static const uint32_t flash_period_ms = 600;

static void set_pmu_flag(void) { pmu_flag = 1; }

static void set_indicator(uint8_t level)
{
    indicator_level = level;
    if (battery_flashes == 0)
        digitalWrite(PC13, level);
}

static void start_chg(void);

static void show_bat_segs(void)
{
    if (!pmu_online || !PMU.isBatteryConnect())
        return;

    int pcnt = PMU.getBatteryPercent();
    if (pcnt <= 0 || pcnt > 100) {
        if (battery_flashes == 0 && PMU.isCharging())
            start_chg();
        return;
    }

    battery_flashes = pcnt < 33 ? 1 : (pcnt < 66 ? 2 : 3);
    flash_started_ms = millis();
    digitalWrite(PC13, LOW);
}

static void update_battery_flash(uint32_t now_ms)
{
    if (battery_flashes == 0)
        return;

    uint32_t elapsed = now_ms - flash_started_ms;
    if (elapsed < battery_flashes * flash_period_ms) {
        digitalWrite(PC13, elapsed % flash_period_ms < flash_on_ms ? LOW : HIGH);
        return;
    }

    battery_flashes = 0;
    if (PMU.isCharging())
        start_chg();
    else
        digitalWrite(PC13, indicator_level);
}

static void low_bat(void)
{
    int pcnt = PMU.getBatteryPercent();
    if (pcnt >= 0 && pcnt <= 20) {
        low_bat_count++;
        set_indicator(HIGH);
        if (pcnt <= 1) {
            PMU.setChargingLedMode(XPOWERS_CHG_LED_BLINK_4HZ);
            if (pcnt == 0 && low_bat_count >= 4)
                PMU.shutdown();
        } else {
            PMU.setChargingLedMode(XPOWERS_CHG_LED_ON);
        }
    } else {
        low_bat_count = 0;
        set_indicator(LOW);
        PMU.setChargingLedMode(XPOWERS_CHG_LED_OFF);
    }
}

static void start_chg(void)
{
    set_indicator(LOW);
    PMU.setChargingLedMode(XPOWERS_CHG_LED_BLINK_1HZ);
}

static void stop_chg(void)
{
    PMU.setChargingLedMode(XPOWERS_CHG_LED_OFF);
    low_bat();
}

static void store_charging(int pcnt)
{
    if (pcnt < 0)
        pcnt = 0;
    else if (PMU.isCharging())
        pcnt |= 0x80;
    device_set_battery((uint8_t)pcnt);
}

static void store_bit7(int pcnt)
{
    if (pcnt < 0)
        pcnt = 0;
    else
        pcnt |= 0x80;
    device_set_battery((uint8_t)pcnt);
}

static void print_pmu(void)
{
    uint8_t charge_status;

    debug_uart.print("isCharging:");
    debug_uart.println(PMU.isCharging() ? "YES" : "NO");
    debug_uart.print("isDischarge:");
    debug_uart.println(PMU.isDischarge() ? "YES" : "NO");
    debug_uart.print("isStandby:");
    debug_uart.println(PMU.isStandby() ? "YES" : "NO");
    debug_uart.print("isVbusIn:");
    debug_uart.println(PMU.isVbusIn() ? "YES" : "NO");
    debug_uart.print("isVbusGood:");
    debug_uart.println(PMU.isVbusGood() ? "YES" : "NO");
    debug_uart.print("getChargerStatus:");
    charge_status = PMU.getChargerStatus();
    if (charge_status == XPOWERS_AXP2101_CHG_TRI_STATE)
        debug_uart.println("tri_charge");
    else if (charge_status == XPOWERS_AXP2101_CHG_PRE_STATE)
        debug_uart.println("pre_charge");
    else if (charge_status == XPOWERS_AXP2101_CHG_CC_STATE)
        debug_uart.println("constant charge");
    else if (charge_status == XPOWERS_AXP2101_CHG_CV_STATE)
        debug_uart.println("constant voltage");
    else if (charge_status == XPOWERS_AXP2101_CHG_DONE_STATE)
        debug_uart.println("charge done");
    else if (charge_status == XPOWERS_AXP2101_CHG_STOP_STATE)
        debug_uart.println("not chargin");

    debug_uart.print("getBattVoltage:");
    debug_uart.print(PMU.getBattVoltage());
    debug_uart.println("mV");
    debug_uart.print("getVbusVoltage:");
    debug_uart.print(PMU.getVbusVoltage());
    debug_uart.println("mV");
    debug_uart.print("getSystemVoltage:");
    debug_uart.print(PMU.getSystemVoltage());
    debug_uart.println("mV");
    if (PMU.isBatteryConnect()) {
        debug_uart.print("getBatteryPercent:");
        debug_uart.print(PMU.getBatteryPercent());
        debug_uart.println("%");
    }
    debug_uart.println();
}

static void check_pmu(void)
{
    int pcnt;

    if (!pmu_online)
        return;

    if (device_take_poweroff_due(millis())) {
        PMU.shutdown();
        return;
    }

    if (millis() - battery_tick > 20000) {
        battery_tick = millis();
        pcnt = PMU.getBatteryPercent();
        if (pcnt < 0) {
            device_set_battery(0);
        } else {
            store_charging(pcnt);
            low_bat();
        }
    }

    if (!pmu_flag)
        return;
    pmu_flag = 0;

    PMU.getIrqStatus();

    if (PMU.isDropWarningLevel2Irq())
        debug_uart.println("isDropWarningLevel2");

    if (PMU.isDropWarningLevel1Irq()) {
        debug_uart.println("isDropWarningLevel1");
        PMU.shutdown();
    }
    if (PMU.isGaugeWdtTimeoutIrq())
        debug_uart.println("isWdtTimeout");
    if (PMU.isBatChargerOverTemperatureIrq())
        debug_uart.println("isBatChargeOverTemperature");
    if (PMU.isBatWorkOverTemperatureIrq())
        debug_uart.println("isBatWorkOverTemperature");
    if (PMU.isBatWorkUnderTemperatureIrq())
        debug_uart.println("isBatWorkUnderTemperature");
    if (PMU.isVbusInsertIrq())
        debug_uart.println("isVbusInsert");
    if (PMU.isVbusRemoveIrq()) {
        debug_uart.println("isVbusRemove");
        stop_chg();
    }
    if (PMU.isBatInsertIrq()) {
        store_bit7(PMU.getBatteryPercent());
        debug_uart.println("isBatInsert");
    }
    if (PMU.isBatRemoveIrq()) {
        device_set_battery(0);
        debug_uart.println("isBatRemove");
        stop_chg();
    }
    if (PMU.isPekeyShortPressIrq()) {
        uint8_t data[4] = {0, 0, 0, 0};
        int i;
        debug_uart.println("isPekeyShortPress");
        device_inject(KEY_POWER, KEY_STATE_PRESSED);
        debug_uart.print("Read pmu data buffer .");
        PMU.readDataBuffer(data, XPOWERS_AXP2101_DATA_BUFFER_SIZE);
        for (i = 0; i < 4; i++) {
            debug_uart.print(data[i]);
            debug_uart.print(",");
        }
        debug_uart.println();
        print_pmu();
    }
    if (PMU.isPekeyLongPressIrq()) {
        debug_uart.println("isPekeyLongPress");
        digitalWrite(PA13, LOW);
        digitalWrite(PA14, LOW);
        PMU.setChargingLedMode(XPOWERS_CHG_LED_CTRL_CHG);
        PMU.shutdown();
    }
    if (PMU.isPekeyNegativeIrq())
        debug_uart.println("isPekeyNegative");
    if (PMU.isPekeyPositiveIrq())
        debug_uart.println("isPekeyPositive");
    if (PMU.isLdoOverCurrentIrq())
        debug_uart.println("isLdoOverCurrentIrq");
    if (PMU.isBatfetOverCurrentIrq())
        debug_uart.println("isBatfetOverCurrentIrq");
    if (PMU.isBatChagerDoneIrq()) {
        store_bit7(PMU.getBatteryPercent());
        debug_uart.println("isBatChagerDone");
        stop_chg();
    }
    if (PMU.isBatChagerStartIrq()) {
        store_bit7(PMU.getBatteryPercent());
        debug_uart.println("isBatChagerStart");
        if (PMU.isBatteryConnect())
            start_chg();
    }
    if (PMU.isBatDieOverTemperatureIrq())
        debug_uart.println("isBatDieOverTemperature");
    if (PMU.isChagerOverTimeoutIrq())
        debug_uart.println("isChagerOverTimeout");
    if (PMU.isBatOverVoltageIrq())
        debug_uart.println("isBatOverVoltage");

    PMU.clearIrqStatus();
}

static void apply_backlight(void)
{
    uint8_t dirty = device_take_backlight_dirty();
    if (dirty & BL_DIRTY_LCD) {
        analogWriteFrequency(10000);
        analogWrite(PA8, device_lcd_level());
    }
    if (dirty & BL_DIRTY_KBD) {
        analogWriteFrequency(10000);
        analogWrite(PC8, device_kbd_level());
    }
}

static void read_matrix(bool down[KBD_CELLS])
{
    uint8_t c, r, b;

    for (c = 0; c < KBD_COLS; c++) {
        pinMode(col_pins[c], OUTPUT);
        digitalWrite(col_pins[c], LOW);
        for (r = 0; r < KBD_ROWS; r++)
            down[r * KBD_COLS + c] = (digitalRead(row_pins[r]) == LOW);
        digitalWrite(col_pins[c], HIGH);
        pinMode(col_pins[c], INPUT);
    }
    for (b = 0; b < KBD_BTNS; b++)
        down[KBD_COLS * KBD_ROWS + b] = (digitalRead(btn_pins[b]) == LOW);
}

static void init_matrix_pins(void)
{
    uint8_t i;
    for (i = 0; i < KBD_ROWS; i++)
        pinMode(row_pins[i], INPUT_PULLUP);
    for (i = 0; i < KBD_COLS; i++)
        pinMode(col_pins[i], INPUT);
    for (i = 0; i < KBD_BTNS; i++)
        pinMode(btn_pins[i], INPUT_PULLUP);
}

static void on_receive(int count)
{
    uint8_t buf[2];
    uint8_t n = 0;

    (void)count;
    for (int byte = Wire.read(); byte >= 0; byte = Wire.read()) {
        if (n < sizeof buf)
            buf[n++] = (uint8_t)byte;
        else
            n = sizeof buf + 1;  // Saturate one past capacity for malformed frames.
    }
    device_on_i2c_rx(buf, n, millis());
}

static void on_request(void)
{
    const uint8_t *data;
    uint8_t n = device_reply(&data);
    if (n)
        Wire.write(data, n);
}

static void check_headphone(void)
{
    int level = digitalRead(PC12);
    pinMode(PA14, OUTPUT);
    if (level == HIGH) {
        if (headphone != level)
            debug_uart.println("HeadPhone detected");
        digitalWrite(PA14, LOW);
    } else {
        digitalWrite(PA14, HIGH);
    }
    headphone = (uint8_t)level;
}

void setup(void)
{
    pinMode(PA13, OUTPUT);
    digitalWrite(PA13, LOW);

    device_init();
    device_set_battery_hook(show_bat_segs);

    delay(10);
    debug_uart.begin(115200);

    Wire.setSDA(PB9);
    Wire.setSCL(PB8);
    Wire.begin(I2C_ADDR);
    Wire.onReceive(on_receive);
    Wire.onRequest(on_request);

    pmu_online = PMU.begin(Wire2, AXP2101_SLAVE_ADDRESS, pmu_sda, pmu_scl);
    if (!pmu_online) {
        debug_uart.println("PMU is not online...");
    } else {
        debug_uart.printf("getID:0x%x\n", PMU.getChipID());
    }

    pinMode(PC12, INPUT);
    pinMode(PC13, OUTPUT);
    digitalWrite(PC13, LOW);
    pinMode(PA14, OUTPUT);
    digitalWrite(PA14, HIGH);

    analogWriteFrequency(10000);
    analogWrite(PA8, 100);
    init_matrix_pins();
    analogWriteFrequency(10000);
    analogWrite(PA8, device_lcd_level());

    digitalWrite(PA13, HIGH);
    device_enable_keys();

    if (!pmu_online)
        return;

    PMU.setSysPowerDownVoltage(2800);
    PMU.disableTSPinMeasure();
    PMU.enableBattDetection();
    PMU.enableVbusVoltageMeasure();
    PMU.enableBattVoltageMeasure();
    PMU.enableSystemVoltageMeasure();
    PMU.setChargingLedMode(XPOWERS_CHG_LED_CTRL_CHG);

    pinMode(pmu_irq_pin, INPUT_PULLUP);
    attachInterrupt(pmu_irq_pin, set_pmu_flag, FALLING);

    PMU.disableIRQ(XPOWERS_AXP2101_ALL_IRQ);
    PMU.clearIrqStatus();
    PMU.enableIRQ(XPOWERS_AXP2101_BAT_INSERT_IRQ |
                  XPOWERS_AXP2101_BAT_REMOVE_IRQ |
                  XPOWERS_AXP2101_VBUS_INSERT_IRQ |
                  XPOWERS_AXP2101_VBUS_REMOVE_IRQ |
                  XPOWERS_AXP2101_PKEY_SHORT_IRQ |
                  XPOWERS_AXP2101_PKEY_LONG_IRQ |
                  XPOWERS_AXP2101_BAT_CHG_DONE_IRQ |
                  XPOWERS_AXP2101_BAT_CHG_START_IRQ);
    PMU.setLowBatWarnThreshold(5);
    PMU.setLowBatShutdownThreshold(1);

    store_charging(PMU.getBatteryPercent());
    low_bat();
}

void loop(void)
{
    bool down[KBD_CELLS];

    check_pmu();
    if (device_scan_due(millis())) {
        read_matrix(down);
        device_scan(down, millis());
    }
    apply_backlight();
    update_battery_flash(millis());

    // PB8/PB9 use I2C1. BUSY stays set across a repeated START.
    uint32_t now_ms = millis();
    uint32_t irq_state = crit_enter();
    if (device_reset_due(now_ms) && (I2C1->SR2 & I2C_SR2_BUSY) == 0)
        NVIC_SystemReset();
    crit_exit(irq_state);
    check_headphone();
    delay(1);
}
