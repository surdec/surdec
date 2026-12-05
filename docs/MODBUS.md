# Stage 1 – Modbus RTU prototype
9600 8N1 (kept for existing hardware; strict Modbus serial default is 8E1, or 8N2 without parity). Slave 1, FC03, offsets 0–7, read only. Automatic direction XY-485 assumed.

| Address | Type | Scale | Invalid |
|---|---|---|---|
|40001 temperature °C|int16|100|0x8000|
|40002 humidity %|uint16|100|0xFFFF|
|40003 voltage V|uint16|100|0xFFFF|
|40004 current mA|int16|10|0x8000|
|40005 analog V|uint16|1000|0xFFFF|
|40006 status|uint16|1=valid|0|
|40007 faults|uint16|bit0 AHT, bit1 INA, bit2 ADC|n/a|
|40008 sample counter|uint16|1|n/a|

Poll 500 ms, timeout 200 ms, offline after 3 consecutive failures, next poll retries. Gap 4200 us. Test with motor supply disconnected first. Flash both nodes; set Wi-Fi in secrets.h. Check serial and dashboard. Disconnect RS485 and reconnect; verify counters and freshness.

Limitations: no hardware test or PlatformIO build performed. Sensor read can block remote response; gap detection uses software polling, not strict UART timing validation. Sensor status is basic range/init check, not full fault diagnosis. MQTT concurrency and control safety remain V1; do not run motor unattended. No watchdog or full FreeRTOS task refactor yet.
