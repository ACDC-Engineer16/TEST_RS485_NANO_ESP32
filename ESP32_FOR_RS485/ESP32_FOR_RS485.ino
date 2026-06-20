#define RS485_RX  16
#define RS485_TX  17

HardwareSerial RS485Serial(1);

String u0_buf = "";
String u1_buf = "";

void setup()
{
    Serial.begin(115200);
    RS485Serial.begin(9600, SERIAL_8N1, RS485_RX, RS485_TX);

    delay(2000);
    while (RS485Serial.available()) RS485Serial.read();

    Serial.println("=== ESP32 READY ===");
}

void loop()
{
    /* UART0 (Serial Monitor) -> UART1 (RS485 to MG51) */
    while (Serial.available())
    {
        char c = Serial.read();

        if (c == '\n')
        {
            u0_buf.trim();
            if (u0_buf.length() > 0)
            {
                RS485Serial.print(u0_buf);
                RS485Serial.print('\n');
                RS485Serial.flush();
                Serial.println("[SENT TO MG51] " + u0_buf);
                u0_buf = "";
            }
        }
        else if (c != '\r')
        {
            u0_buf += c;
        }
    }

    /* UART1 (RS485 from MG51) -> UART0 (Serial Monitor) */
    while (RS485Serial.available())
    {
        char c = RS485Serial.read();

        if (c == '\n')
        {
            u1_buf.trim();
            if (u1_buf.length() > 0)
            {
                Serial.println("[FROM MG51] " + u1_buf);
                u1_buf = "";
            }
        }
        else if (c != '\r')
        {
            u1_buf += c;
        }
    }
}
