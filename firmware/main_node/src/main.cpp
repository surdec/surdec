#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <freertos/queue.h>
#include <freertos/event_groups.h>
#include <esp_timer.h>

// ================= 1. CAU HINH WI-FI & MQTT CLOUD =================
#include "secrets.h"

const char* MQTT_BROKER = "broker.hivemq.com";
const int   MQTT_PORT   = 1883;

const char* TOPIC_TELEMETRY = "tung_esp32s3_rs485/telemetry";
const char* TOPIC_CONTROL   = "tung_esp32s3_rs485/control";

// ================= 2. THONG SO DONG CO GA25 & ENCODER =================
const float ENCODER_PPR    = 11.0f;   // 11 xung/vong truc dong co (kenh C2)
const float GEAR_RATIO     = 34.0f;   // Ti so truyen hop so (loai ~280-300 RPM)
const float PULSES_PER_REV = ENCODER_PPR * GEAR_RATIO;
const float MAX_MOTOR_RPM  = 300.0f;

// He so PID giu toc do RPM
float KP = 0.85f;
float KI = 1.60f;
float KD = 0.02f;

// ================= 3. KHAI BAO CHAN PHAN CUNG (L298N + XY-485) =================
#define IN1_PIN        4     // Noi chan IN1 tren L298N (Quay thuan)
#define IN2_PIN        5     // Noi chan IN2 tren L298N (Quay nguoc)
#define ENC_C2_PIN     14    // Noi chan C2 Encoder GA25 (bo trong C1)

#define RS485_TX_PIN   17    // Noi TXD tren XY-485
#define RS485_RX_PIN   16    // Noi RXD tren XY-485

HardwareSerial RS485Serial(2);
WiFiClient espClient;
PubSubClient mqttClient(espClient);

volatile uint32_t encoder_pulses = 0;
portMUX_TYPE encMux = portMUX_INITIALIZER_UNLOCKED;

// Du lieu nhan tu Remote Node (COM9)
float remote_temp = 0.0f;
float remote_hum  = 0.0f;
float remote_volt = 0.0f;
float remote_curr = 0.0f;
float remote_adc  = 0.0f;
unsigned long last_rs485_ms = 0;

// Che do dieu khien
enum ControlMode { MODE_PWM = 0, MODE_PID = 1 };
struct ControlCommand {
  ControlMode mode;
  float value;
};
enum class MotorState { Init, Ready, Run, Fault, SafeState };
enum MotorFault : uint32_t {
  FaultCommunication = 1u << 0,
  FaultSensor = 1u << 1,
  FaultNoEncoderPulses = 1u << 2,
  FaultOvercurrent = 1u << 3,
  FaultTiming = 1u << 4
};
constexpr uint32_t StopRequest = BIT0;
constexpr uint32_t ResetRequest = BIT1;
constexpr uint32_t FeedbackMaxAgeMs = 1000;
constexpr uint32_t NoPulseTimeoutUs = 1000000;
constexpr int NoPulseMinPwm = 80;

#ifndef MOTOR_OVERCURRENT_LIMIT_MA
#define MOTOR_OVERCURRENT_LIMIT_MA 0
#endif
constexpr float OvercurrentLimitMa = MOTOR_OVERCURRENT_LIMIT_MA;
static_assert(OvercurrentLimitMa >= 0, "Motor current limit must be nonnegative");

struct MotorSnapshot {
  int mode, targetPwm, pwm;
  float targetRpm, rpm;
  uint32_t pulsesPerSecond, maxJitterUs, missedPeriods;
  MotorState state;
  uint32_t faults;
};
struct ModbusSnapshot {
  float temp, humidity, voltage, current, adc;
  uint32_t lastResponse, tx, timeout, crc, exceptions, recoveries;
  uint16_t flags, sample;
  bool online;
};
QueueHandle_t commands, motorSnapshots, modbusSnapshots;
EventGroupHandle_t motorRequests;

const char* motorStateName(MotorState state) {
  switch (state) {
    case MotorState::Init: return "INIT";
    case MotorState::Ready: return "READY";
    case MotorState::Run: return "RUN";
    case MotorState::Fault: return "FAULT";
    case MotorState::SafeState: return "SAFE_STATE";
  }
  return "UNKNOWN";
}

int   control_mode   = MODE_PWM;
int   target_pwm     = 0;
int   current_pwm    = 0;
float target_rpm     = 0.0f;
float filtered_rpm   = 0.0f;
uint32_t last_pps    = 0;

float pid_integral   = 0.0f;
float pid_prev_error = 0.0f;

// Modbus RTU CRC16, low byte first on wire.
uint16_t crc16(const uint8_t* p, size_t n) {
  uint16_t c=0xFFFF;
  while(n--) { c ^= *p++; for(int i=0;i<8;i++) c=(c&1)?(c>>1)^0xA001:c>>1; }
  return c;
}
void sendFrame(uint8_t* b, size_t n) {
  uint16_t c=crc16(b,n); b[n]=c&255; b[n+1]=c>>8;
  RS485Serial.write(b,n+2); RS485Serial.flush();
}
uint32_t transactions=0, timeouts=0, crcErrors=0, exceptions=0, failures=0, recoveries=0;
uint16_t sensorFlags=0, sampleCounter=0;
bool online=false, waiting=false;
uint32_t requestAt=0, lastPoll=0, lastByte=0;
uint8_t rx[64]; size_t rxLen=0; bool overflow=false;
void failed() { waiting=false; if(++failures>=3) online=false; }
void pollModbus() {
  uint32_t now=millis();
  while(RS485Serial.available()) {
    int b=RS485Serial.read();
    if(waiting) { if(rxLen<sizeof(rx)) rx[rxLen++]=b; else overflow=true; lastByte=micros(); }
  }
  if(waiting && (rxLen || overflow) && uint32_t(micros()-lastByte)>=4200) {
    if(overflow || rxLen<5) failed();
    else if(crc16(rx,rxLen-2)!=(uint16_t(rx[rxLen-1])<<8 | rx[rxLen-2])) { ++crcErrors; failed(); }
    else if(rx[0]==1 && rx[1]==0x83 && rxLen==5) { ++exceptions; failed(); }
    else if(rx[0]==1 && rx[1]==3 && rx[2]==16 && rxLen==21) {
      uint16_t v[8]; for(int i=0;i<8;i++) v[i]=(uint16_t(rx[3+2*i])<<8)|rx[4+2*i];
      remote_temp=int16_t(v[0])/100.0f; remote_hum=v[1]/100.0f; remote_volt=v[2]/100.0f;
      remote_curr=int16_t(v[3])/10.0f; remote_adc=v[4]/1000.0f;
      sensorFlags=v[6]; sampleCounter=v[7];
      if(!online && last_rs485_ms) ++recoveries;
      online=true; failures=0; waiting=false; last_rs485_ms=now;
    } else failed();
    rxLen=0; overflow=false;
  }
  if(waiting && now-requestAt>=200) { ++timeouts; failed(); }
  if(!waiting && now-lastPoll>=500) {
    lastPoll=now; rxLen=0; overflow=false;
    uint8_t req[8]={1,3,0,0,0,8}; sendFrame(req,6);
    requestAt=millis(); waiting=true; ++transactions;
  }
}
void IRAM_ATTR onEncoderPulse() {
  portENTER_CRITICAL_ISR(&encMux);
  encoder_pulses = encoder_pulses + 1;
  portEXIT_CRITICAL_ISR(&encMux);
}

void applyPwmHardware(int pwm) {
  int safePwm = constrain(pwm, -255, 255);
  if (safePwm > 0) {
    analogWrite(IN2_PIN, 0);
    analogWrite(IN1_PIN, safePwm);
  } else if (safePwm < 0) {
    analogWrite(IN1_PIN, 0);
    analogWrite(IN2_PIN, -safePwm);
  } else {
    analogWrite(IN1_PIN, 0);
    analogWrite(IN2_PIN, 0);
  }
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  char cmdBuf[64];
  unsigned int copyLen = (length < sizeof(cmdBuf) - 1) ? length : (sizeof(cmdBuf) - 1);
  memcpy(cmdBuf, payload, copyLen);
  cmdBuf[copyLen] = '\0';

  Serial.printf("[WEB -> MQTT] Nhan lenh: %s\n", cmdBuf);

  ControlCommand command;
  if (strcmp(cmdBuf, "STOP") == 0) {
    xEventGroupSetBits(motorRequests, StopRequest);
    return;
  } else if (strcmp(cmdBuf, "RESET") == 0) {
    xEventGroupSetBits(motorRequests, ResetRequest);
    return;
  } else if (strncmp(cmdBuf, "PWM:", 4) == 0) {
    command = {MODE_PWM, float(atoi(cmdBuf + 4))};
  } else if (strncmp(cmdBuf, "RPM:", 4) == 0) {
    command = {MODE_PID, float(atof(cmdBuf + 4))};
    if (!isfinite(command.value)) return;
  } else {
    return;
  }
  xQueueOverwrite(commands, &command);
}

void reportTelemetry();

void WiFiTelemetryTask(void*) {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.printf("[WI-FI] Dang ket noi toi %s...\n", WIFI_SSID);

  mqttClient.setServer(MQTT_BROKER, MQTT_PORT);
  mqttClient.setCallback(mqttCallback);
  mqttClient.setSocketTimeout(2);
  mqttClient.setBufferSize(768);

  bool wifiPrinted = false;
  unsigned long lastMqttTry = 0;

  for (;;) {
    if (WiFi.status() == WL_CONNECTED) {
      if (!wifiPrinted) {
        wifiPrinted = true;
        Serial.printf("[WI-FI] Da ket noi! IP: %s\n", WiFi.localIP().toString().c_str());
      }

      if (!mqttClient.connected()) {
        unsigned long now = millis();
        if (now - lastMqttTry >= 4000) {
          lastMqttTry = now;
          String clientId = "ESP32S3_Main_" + String((uint32_t)ESP.getEfuseMac(), HEX);
          if (mqttClient.connect(clientId.c_str())) {
            mqttClient.subscribe(TOPIC_CONTROL);
            Serial.println("[MQTT] Da ket noi Cloud Broker!");
          }
        }
      } else {
        mqttClient.loop();
      }
    } else {
      wifiPrinted = false;
    }
    reportTelemetry();
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

void ModbusTask(void*) {
  for (;;) {
    pollModbus();
    const ModbusSnapshot snapshot{
      remote_temp, remote_hum, remote_volt, remote_curr, remote_adc,
      last_rs485_ms, transactions, timeouts, crcErrors, exceptions, recoveries,
      sensorFlags, sampleCounter, online
    };
    xQueueOverwrite(modbusSnapshots, &snapshot);
    vTaskDelay(1);
  }
}

void MotorControlTask(void*) {
  constexpr uint32_t periodUs = 100000;
  TickType_t wake = xTaskGetTickCount();
  int64_t lastSampleUs = esp_timer_get_time();
  uint32_t maxJitterUs = 0;
  uint32_t missedPeriods = 0;
  MotorState state = MotorState::Init;
  uint32_t latchedFaults = 0;
  uint16_t lastSample = 0;
  uint32_t sampleChangedAt = 0;
  bool haveSample = false;
  uint32_t noPulseUs = 0;
  for (;;) {
    vTaskDelayUntil(&wake, pdMS_TO_TICKS(100));
    const int64_t sampleUs = esp_timer_get_time();
    const uint32_t elapsedUs = sampleUs - lastSampleUs;
    if (!elapsedUs) continue;
    lastSampleUs = sampleUs;
    const uint32_t jitter = elapsedUs > periodUs ? elapsedUs - periodUs : periodUs - elapsedUs;
    maxJitterUs = max(maxJitterUs, jitter);
    if (elapsedUs >= 2 * periodUs) {
      missedPeriods += elapsedUs / periodUs - 1;
      wake = xTaskGetTickCount();
    }
    const float dt = elapsedUs / 1000000.0f;
    uint32_t pulses = 0;
    portENTER_CRITICAL(&encMux);
    pulses = encoder_pulses;
    encoder_pulses = 0;
    portEXIT_CRITICAL(&encMux);

    last_pps = uint32_t(float(pulses) / dt + 0.5f);
    float raw_rpm = ((float)last_pps / PULSES_PER_REV) * 60.0f;

    int dirSign = (current_pwm > 0) ? 1 : ((current_pwm < 0) ? -1 : ((target_rpm >= 0.0f) ? 1 : -1));
    float signed_rpm = raw_rpm * dirSign;

    filtered_rpm = 0.65f * filtered_rpm + 0.35f * signed_rpm;
    if (fabsf(filtered_rpm) < 0.5f && pulses == 0) filtered_rpm = 0.0f;

    ModbusSnapshot bus{};
    xQueuePeek(modbusSnapshots, &bus, 0);
    const uint32_t now = millis();
    if (bus.online && (!haveSample || lastSample != bus.sample)) {
      lastSample = bus.sample;
      sampleChangedAt = now;
      haveSample = true;
    }
    uint32_t activeFaults = 0;
    if (!haveSample || !bus.online || now - bus.lastResponse > FeedbackMaxAgeMs ||
        now - sampleChangedAt > FeedbackMaxAgeMs) {
      activeFaults |= FaultCommunication;
    } else if (bus.flags) {
      activeFaults |= FaultSensor;
    } else if (OvercurrentLimitMa > 0 && fabsf(bus.current) >= OvercurrentLimitMa) {
      activeFaults |= FaultOvercurrent;
    }

    if (state == MotorState::Run && abs(current_pwm) >= NoPulseMinPwm && pulses == 0) {
      noPulseUs = min(noPulseUs + elapsedUs, NoPulseTimeoutUs);
      if (noPulseUs >= NoPulseTimeoutUs) activeFaults |= FaultNoEncoderPulses;
    } else {
      noPulseUs = 0;
    }
    if (state == MotorState::Run && elapsedUs >= 2 * periodUs) activeFaults |= FaultTiming;

    const EventBits_t requests = xEventGroupClearBits(motorRequests, StopRequest | ResetRequest);
    const bool stop = requests & StopRequest;
    const bool initializing = state == MotorState::Init;
    if (initializing && !activeFaults) state = MotorState::Ready;
    if ((state == MotorState::Ready || state == MotorState::Run) && activeFaults) {
      latchedFaults = activeFaults;
      state = MotorState::Fault;
    } else if (state == MotorState::Fault) {
      state = MotorState::SafeState;
    } else if (state == MotorState::SafeState && (requests & ResetRequest) &&
               !stop && !activeFaults && pulses == 0 && fabsf(filtered_rpm) < 0.5f) {
      latchedFaults = 0;
      state = MotorState::Ready;
    }

    if (stop || (requests & ResetRequest) || initializing ||
        state == MotorState::Fault || state == MotorState::SafeState) {
      xQueueReset(commands);
      target_pwm = current_pwm = 0;
      target_rpm = 0;
      pid_integral = pid_prev_error = 0;
      control_mode = MODE_PWM;
      applyPwmHardware(0);
      if (state == MotorState::Run) state = MotorState::Ready;
    } else {
      ControlCommand command;
      if (xQueueReceive(commands, &command, 0) == pdPASS) {
        control_mode = command.mode;
        if (control_mode == MODE_PWM) {
          target_pwm   = constrain((int)command.value, -255, 255);
          target_rpm   = (target_pwm / 255.0f) * MAX_MOTOR_RPM;
          pid_integral = 0.0f;
        } else {
          target_rpm = constrain(command.value, -MAX_MOTOR_RPM, MAX_MOTOR_RPM);
          if (fabsf(target_rpm) < 1.0f) {
            target_rpm     = 0.0f;
            pid_integral   = 0.0f;
            pid_prev_error = 0.0f;
          }
        }
      }

      if (control_mode == MODE_PWM) {
        if (current_pwm < target_pwm) {
          current_pwm = min(current_pwm + 15, target_pwm);
        } else if (current_pwm > target_pwm) {
          current_pwm = max(current_pwm - 15, target_pwm);
        }
        applyPwmHardware(current_pwm);
      } else {
        if (fabsf(target_rpm) < 1.0f) {
          current_pwm    = 0;
          target_pwm     = 0;
          pid_integral   = 0.0f;
          pid_prev_error = 0.0f;
        } else {
          float error = target_rpm - filtered_rpm;
          pid_integral = constrain(pid_integral + error * dt, -160.0f, 160.0f);
          float derivative = (error - pid_prev_error) / dt;
          pid_prev_error = error;

          float out = KP * error + KI * pid_integral + KD * derivative;
          if (target_rpm > 0.0f && out > 0.0f && out < 55.0f) out = 55.0f;
          if (target_rpm < 0.0f && out < 0.0f && out > -55.0f) out = -55.0f;

          current_pwm = constrain((int)roundf(out), -255, 255);
          target_pwm  = current_pwm;
        }
        applyPwmHardware(current_pwm);
      }
      state = (current_pwm != 0 || target_rpm != 0) ? MotorState::Run : MotorState::Ready;
    }
    const MotorSnapshot snapshot{control_mode, target_pwm, current_pwm,
      target_rpm, filtered_rpm, last_pps, maxJitterUs, missedPeriods, state, latchedFaults};
    xQueueOverwrite(motorSnapshots, &snapshot);
  }
}

void reportTelemetry() {
  static uint32_t last_report_ms = 0;
  if (millis() - last_report_ms >= 500) {
    MotorSnapshot motor{};
    ModbusSnapshot bus{};
    xQueuePeek(motorSnapshots, &motor, 0);
    xQueuePeek(modbusSnapshots, &bus, 0);
    const uint32_t now = millis();
    last_report_ms = now;
    bool rs485_ok = bus.online && (now-bus.lastResponse <= 1600);

    if (mqttClient.connected()) {
      char jsonPayload[640];
      snprintf(jsonPayload, sizeof(jsonPayload),
               "{\"temp\":%.2f,\"hum\":%.2f,\"volt\":%.2f,\"curr\":%.1f,\"adc\":%.2f,"
               "\"target_pwm\":%d,\"real_pwm\":%d,\"target_rpm\":%.1f,\"real_rpm\":%.1f,"
               "\"enc\":%lu,\"mode\":%d,\"rs485\":%d,\"mb_tx\":%lu,\"mb_timeout\":%lu,\"mb_crc\":%lu,\"mb_exception\":%lu,\"mb_recovery\":%lu,\"sensor_flags\":%u,\"sample\":%u,\"freshness\":\"%s\",\"motor_state\":\"%s\",\"motor_fault\":%lu}",
               bus.temp, bus.humidity, bus.voltage, bus.current, bus.adc,
               motor.targetPwm, motor.pwm, motor.targetRpm, motor.rpm,
               (unsigned long)motor.pulsesPerSecond, motor.mode, rs485_ok ? 1 : 0, (unsigned long)bus.tx, (unsigned long)bus.timeout, (unsigned long)bus.crc, (unsigned long)bus.exceptions, (unsigned long)bus.recoveries, (unsigned)bus.flags, (unsigned)bus.sample, !bus.lastResponse ? "INVALID" : (!rs485_ok || now-bus.lastResponse>1000 ? "STALE" : (bus.flags ? "INVALID" : "VALID")),
               motorStateName(motor.state), (unsigned long)motor.faults);
      mqttClient.publish(TOPIC_TELEMETRY, jsonPayload);
    }

    Serial.printf("[MAIN] RS485:%s | TX:%lu Timeout:%lu CRC:%lu Exception:%lu | RPM: %.1f/%.1f | PWM: %4d/%4d | Enc:%4lu/s | U:%5.2fV | I:%6.1fmA | ADC:%4.2fV | T:%.1fC | H:%.1f%% | JitterMax:%luus Missed:%lu | State:%s Fault:0x%02lx\n",
                  rs485_ok ? "ON " : "OFF", (unsigned long)bus.tx,
                  (unsigned long)bus.timeout, (unsigned long)bus.crc, (unsigned long)bus.exceptions,
                  motor.rpm, motor.targetRpm, motor.pwm, motor.targetPwm,
                  (unsigned long)motor.pulsesPerSecond, bus.voltage, bus.current, bus.adc, bus.temp, bus.humidity,
                  (unsigned long)motor.maxJitterUs, (unsigned long)motor.missedPeriods,
                  motorStateName(motor.state), (unsigned long)motor.faults);
  }
}

void FaultMonitorTask(void*) {
  bool wasOnline = false;
  uint32_t lastMissedPeriods = 0;
  uint32_t lastFaults = 0;
  for (;;) {
    ModbusSnapshot bus{};
    MotorSnapshot motor{};
    xQueuePeek(modbusSnapshots, &bus, 0);
    xQueuePeek(motorSnapshots, &motor, 0);
    const bool linkOnline = bus.online && millis() - bus.lastResponse <= 1600;
    if (linkOnline != wasOnline) {
      Serial.printf("[FAULT] RS485:%s\n", linkOnline ? "ON" : "OFF");
      wasOnline = linkOnline;
    }
    if (motor.missedPeriods != lastMissedPeriods) {
      Serial.printf("[FAULT] MotorControl missed=%lu\n", (unsigned long)motor.missedPeriods);
      lastMissedPeriods = motor.missedPeriods;
    }
    if (motor.faults != lastFaults) {
      Serial.printf("[FAULT] %s mask=0x%02lx\n", motorStateName(motor.state),
                    (unsigned long)motor.faults);
      lastFaults = motor.faults;
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

void SupervisorTask(void*) {
  for (;;) {
    while (Serial.available()) {
      const int input = Serial.read();
      ControlCommand command{MODE_PWM, 0};
      switch (input) {
        case '0': xEventGroupSetBits(motorRequests, StopRequest); continue;
        case 'r':
        case 'R': xEventGroupSetBits(motorRequests, ResetRequest); continue;
        case '1': command.value = 150; break;
        case '2': command.value = -150; break;
        case '3': command.value = 220; break;
        default: continue;
      }
      xQueueOverwrite(commands, &command);
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

void setup() {
  Serial.begin(115200);
  delay(800);

  pinMode(IN1_PIN, OUTPUT);
  pinMode(IN2_PIN, OUTPUT);
  applyPwmHardware(0);

  pinMode(ENC_C2_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(ENC_C2_PIN), onEncoderPulse, RISING);

  RS485Serial.setRxBufferSize(1024);
  RS485Serial.begin(9600, SERIAL_8N1, RS485_RX_PIN, RS485_TX_PIN);

  Serial.println("=== MAIN CONTROL NODE (COM7) KHOI DONG ===");
  Serial.printf("[MAIN] Overcurrent limit: %.1f mA (0 = disabled)\n", OvercurrentLimitMa);
  commands = xQueueCreate(1, sizeof(ControlCommand));
  motorSnapshots = xQueueCreate(1, sizeof(MotorSnapshot));
  modbusSnapshots = xQueueCreate(1, sizeof(ModbusSnapshot));
  motorRequests = xEventGroupCreate();
  if (!motorRequests || !commands || !motorSnapshots || !modbusSnapshots ||
      xTaskCreatePinnedToCore(ModbusTask, "Modbus", 4096, nullptr, 2, nullptr, 1) != pdPASS ||
      xTaskCreatePinnedToCore(WiFiTelemetryTask, "WiFiTelemetry", 6144, nullptr, 1, nullptr, 0) != pdPASS ||
      xTaskCreatePinnedToCore(FaultMonitorTask, "FaultMonitor", 3072, nullptr, 1, nullptr, 0) != pdPASS ||
      xTaskCreatePinnedToCore(SupervisorTask, "Supervisor", 3072, nullptr, 1, nullptr, 0) != pdPASS ||
      xTaskCreatePinnedToCore(MotorControlTask, "MotorControl", 4096, nullptr, 3, nullptr, 1) != pdPASS) {
    Serial.println("[MAIN] Loi khoi tao task/queue");
  }
}


void loop() {
  vTaskDelay(portMAX_DELAY);
}
