#include <SoftwareSerial.h>

#define RS485_RX 10    // RO pin
#define RS485_TX 8     // DI pin
#define RS485_DE_RE 9  // DE and RE connected together

SoftwareSerial RS485Serial(RS485_RX, RS485_TX);

String u0_buf = "";
String u1_buf = "";

void setup()
{
    Serial.begin(115200);
    RS485Serial.begin(9600);

    pinMode(RS485_DE_RE, OUTPUT);
    digitalWrite(RS485_DE_RE, LOW); // Start in receive mode

    delay(2000);

    while (RS485Serial.available())
        RS485Serial.read();

    Serial.println("=== ARDUINO UNO RS485 READY ===");
}

void loop()
{
    /* Serial Monitor -> RS485 */
    while (Serial.available())
    {
        char c = Serial.read();

        if (c == '\n')
        {
            u0_buf.trim();

            if (u0_buf.length() > 0)
            {
                digitalWrite(RS485_DE_RE, HIGH); // Enable TX

                RS485Serial.print(u0_buf);
                RS485Serial.print('\n');
                RS485Serial.flush();

                delay(2); // allow last byte to transmit

                digitalWrite(RS485_DE_RE, LOW); // Back to RX

                Serial.println("[SENT TO MG51] " + u0_buf);

                u0_buf = "";
            }
        }
        else if (c != '\r')
        {
            u0_buf += c;
        }
    }


    /* RS485 -> Serial Monitor */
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