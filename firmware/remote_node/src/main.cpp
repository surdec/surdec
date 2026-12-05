#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_AHTX0.h>
#include <Adafruit_INA219.h>
#include <freertos/queue.h>

// ================= KHAI BAO CHAN PHAN CUNG (COM9) =================
#define I2C_SDA_PIN    11
#define I2C_SCL_PIN    12
#define ADC_INPUT_PIN  1

#define RS485_TX_PIN   17    // Noi TXD tren XY-485
#define RS485_RX_PIN   16    // Noi RXD tren XY-485

HardwareSerial RS485Serial(2);
Adafruit_AHTX0 aht;
Adafruit_INA219 ina219;

bool hasAht = false;
bool hasIna = false;
struct SensorSnapshot { uint16_t registers[8]; };
QueueHandle_t sensorSnapshots;
struct ModbusStats { uint32_t rxBytes, rejectedFrames, replies; };
QueueHandle_t modbusStats;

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
uint8_t frame[256]; size_t used=0; bool overflow=false; uint32_t lastByte=0;
uint32_t rxBytes=0, rejectedFrames=0, replies=0;
void exceptionReply(uint8_t fn,uint8_t code) { uint8_t b[5]={1,uint8_t(fn|0x80),code}; sendFrame(b,3); }
void serve() {
  while(RS485Serial.available()) { int c=RS485Serial.read(); ++rxBytes; if(used<sizeof(frame)) frame[used++]=c; else overflow=true; lastByte=micros(); }
  if(!used || uint32_t(micros()-lastByte)<4200) return;
  size_t n=used; used=0; bool bad=overflow; overflow=false;
  if(bad || n<4 || frame[0]!=1 || crc16(frame,n-2)!=(uint16_t(frame[n-1])<<8|frame[n-2])) {
    ++rejectedFrames;
    return;
  }
  if(frame[1]!=3) { exceptionReply(frame[1],1); return; }
  if(n!=8) { exceptionReply(3,3); return; }
  uint16_t addr=(uint16_t(frame[2])<<8)|frame[3], count=(uint16_t(frame[4])<<8)|frame[5];
  if(!count || count>125) { exceptionReply(3,3); return; }
  if(addr>=8 || count>8-addr) { exceptionReply(3,2); return; }
  SensorSnapshot snapshot;
  xQueuePeek(sensorSnapshots, &snapshot, 0);
  const auto& regs = snapshot.registers;
  uint8_t out[21]={1,3,uint8_t(count*2)};
  for(int i=0;i<count;i++) { out[3+i*2]=regs[addr+i]>>8; out[4+i*2]=regs[addr+i]&255; }
  sendFrame(out,3+count*2);
  ++replies;
}
void SensorTask(void*) {
  SensorSnapshot snapshot{};
  auto& regs = snapshot.registers;
  TickType_t wake = xTaskGetTickCount();
  for (;;) {
    float temp = 0.0f;
    float hum  = 0.0f;
    if (hasAht) {
      sensors_event_t humidity, temperature;
      aht.getEvent(&humidity, &temperature);
      temp = temperature.temperature;
      hum  = humidity.relative_humidity;
    }

    float busVoltageV = 0.0f;
    float current_mA  = 0.0f;
    if (hasIna) {
      busVoltageV = ina219.getBusVoltage_V();
      current_mA  = ina219.getCurrent_mA();
      if (fabsf(current_mA) < 1.5f) current_mA = 0.0f; // Loc nhieu 0 khi khong tai
    }

    // Doc dien ap bien tro GPIO 1 (su dung hieu chuan noi bo mV)
    uint32_t adc_mv = analogReadMilliVolts(ADC_INPUT_PIN);

    bool tOk=hasAht && isfinite(temp) && isfinite(hum) && temp>=-40 && temp<=85 && hum>=0 && hum<=100;
    bool iOk=hasIna && isfinite(busVoltageV) && isfinite(current_mA) && busVoltageV>=0 && busVoltageV<=26 && fabsf(current_mA)<=3200;
    bool aOk=adc_mv<=3300;
    regs[0]=tOk?uint16_t(int16_t(roundf(temp*100))):0x8000;
    regs[1]=tOk?uint16_t(roundf(hum*100)):0xFFFF;
    regs[2]=iOk?uint16_t(roundf(busVoltageV*100)):0xFFFF;
    regs[3]=iOk?uint16_t(int16_t(roundf(current_mA*10))):0x8000;
    regs[4]=aOk?adc_mv:0xFFFF;
    regs[6]=(!tOk?1:0)|(!iOk?2:0)|(!aOk?4:0);
    regs[5]=regs[6]?0:1; ++regs[7];
    xQueueOverwrite(sensorSnapshots, &snapshot);
    vTaskDelayUntil(&wake, pdMS_TO_TICKS(500));
  }
}

void ModbusServerTask(void*) {
  for (;;) {
    serve();
    const ModbusStats snapshot{rxBytes, rejectedFrames, replies};
    xQueueOverwrite(modbusStats, &snapshot);
    vTaskDelay(1);
  }
}

void HealthMonitorTask(void*) {
  TickType_t wake = xTaskGetTickCount();
  for (;;) {
    vTaskDelayUntil(&wake, pdMS_TO_TICKS(2000));
    ModbusStats stats{};
    SensorSnapshot sensors{};
    xQueuePeek(modbusStats, &stats, 0);
    xQueuePeek(sensorSnapshots, &sensors, 0);
    Serial.printf("[REMOTE RS485] rx_bytes=%lu rejected=%lu replies=%lu | AHT10:%s INA219:%s ADC:%s sample:%u\n",
                  (unsigned long)stats.rxBytes, (unsigned long)stats.rejectedFrames,
                  (unsigned long)stats.replies,
                  !hasAht ? "INIT_FAIL" : (sensors.registers[6] & 1) ? "INVALID" : "OK",
                  !hasIna ? "INIT_FAIL" : (sensors.registers[6] & 2) ? "INVALID" : "OK",
                  (sensors.registers[6] & 4) ? "INVALID" : "OK",
                  (unsigned)sensors.registers[7]);
  }
}

void setup() {
  Serial.begin(115200);
  delay(800);

  // Khoi tao I2C cho AHT10 & INA219
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);

  if (aht.begin(&Wire)) {
    hasAht = true;
    Serial.println("[AHT10] Khoi tao thanh cong!");
  } else {
    Serial.println("[AHT10] Khong tim thay cam bien tren GPIO 11/12!");
  }

  if (ina219.begin(&Wire)) {
    hasIna = true;
    Serial.println("[INA219] Khoi tao thanh cong!");
  } else {
    Serial.println("[INA219] Khong tim thay cam bien tren GPIO 11/12!");
  }

  // Cau hinh ADC 12-bit cho bien tro GPIO 1
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  // Khoi tao UART2 cho RS485
  RS485Serial.begin(9600, SERIAL_8N1, RS485_RX_PIN, RS485_TX_PIN);

  Serial.println("=== REMOTE I/O NODE (COM9) KHOI DONG ===");
  sensorSnapshots = xQueueCreate(1, sizeof(SensorSnapshot));
  modbusStats = xQueueCreate(1, sizeof(ModbusStats));
  if (!sensorSnapshots || !modbusStats) {
    Serial.println("[REMOTE] Loi khoi tao queue");
    return;
  }
  const SensorSnapshot initial{{0x8000, 0xFFFF, 0xFFFF, 0x8000, 0xFFFF, 0, 3, 0}};
  xQueueOverwrite(sensorSnapshots, &initial);
  if (xTaskCreatePinnedToCore(SensorTask, "Sensor", 4096, nullptr, 1, nullptr, 0) != pdPASS ||
      xTaskCreatePinnedToCore(HealthMonitorTask, "HealthMonitor", 3072, nullptr, 1, nullptr, 0) != pdPASS ||
      xTaskCreatePinnedToCore(ModbusServerTask, "ModbusServer", 4096, nullptr, 2, nullptr, 1) != pdPASS) {
    Serial.println("[REMOTE] Loi khoi tao task");
  }
}

void loop() {
  vTaskDelay(portMAX_DELAY);
}
