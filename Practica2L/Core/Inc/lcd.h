/* lcd.h - LCD 16x2 HD44780 en modo de 4 bits, por un modulo I2C con PCF8574 (GPIO-02, I2C-01).
 *
 * Driver propio y sin esperas: Lcd_Service() se llama cada 1 ms y hace como maximo UNA
 * transferencia I2C por interrupcion (un caracter o un comando). El texto se escribe en una copia
 * en memoria y el servicio solo manda las celdas que cambiaron. La secuencia de arranque del
 * HD44780 y sus esperas son una maquina de estados, no retardos.
 *
 * Conexion del PCF8574 (la mas comun): P0 = RS, P1 = RW, P2 = E, P3 = luz de fondo,
 * P4..P7 = D4..D7. La direccion es 0x27 o 0x3F: el driver prueba las dos. */
#ifndef LCD_H
#define LCD_H

#include <stdint.h>

typedef enum {
    LCD_INIT = 0,       /* ejecutando la secuencia de arranque */
    LCD_READY,          /* funcionando */
    LCD_FAILED          /* el modulo no responde: se reintenta cada LCD_RETRY_MS */
} LcdState;

void     Lcd_Init(void);                 /* despues de MX_I2C1_Init(); no espera */
void     Lcd_Service(void);              /* cada 1 ms */

/* Escriben en la copia en memoria; el texto aparece en el LCD en los siguientes milisegundos. */
void     Lcd_SetLine(uint8_t row, const char *s);                    /* fila completa, rellena con espacios */
void     Lcd_PutText(uint8_t row, uint8_t col, const char *s);       /* desde una columna, sin borrar el resto */

LcdState Lcd_GetState(void);
uint8_t  Lcd_GetAddr(void);              /* direccion de 7 bits en uso */

#endif /* LCD_H */
