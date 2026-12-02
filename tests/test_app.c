#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "app.h"
#include "app_config.h"
#include "lcd.h"
#include "console.h"
#include "tick.h"
#include "i2c.h"
#include "main.h"

GPIO_TypeDef sim_GPIOA, sim_GPIOB, sim_GPIOC;
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FALLA l.%d: %s\n", __LINE__, #c); fails++; } } while (0)

void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *hi2c);
void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c);

#include "sim_lcd.inc"

/* ---- teclado simulado ---- */
static int rowLevel[4] = {1,1,1,1};
static GPIO_TypeDef *const rp[4] = { KP_R1_GPIO_Port, KP_R2_GPIO_Port, KP_R3_GPIO_Port, KP_R4_GPIO_Port };
static const uint16_t rpin[4] = { KP_R1_Pin, KP_R2_Pin, KP_R3_Pin, KP_R4_Pin };
static GPIO_TypeDef *const cp[4] = { KP_C1_GPIO_Port, KP_C2_GPIO_Port, KP_C3_GPIO_Port, KP_C4_GPIO_Port };
static const uint16_t cpin[4] = { KP_C1_Pin, KP_C2_Pin, KP_C3_Pin, KP_C4_Pin };
static uint32_t now_ms;
static int pressR = -1, pressC = -1;
void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint16_t pin, GPIO_PinState s)
{ for (int r = 0; r < 4; r++) if (p == rp[r] && pin == rpin[r]) rowLevel[r] = (s == GPIO_PIN_SET); }
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *p, uint16_t pin)
{
    for (int c = 0; c < 4; c++) if (p == cp[c] && pin == cpin[c])
        for (int r = 0; r < 4; r++) if (rowLevel[r] == 0 && r == pressR && c == pressC) return GPIO_PIN_RESET;
    return GPIO_PIN_SET;
}

/* ---- tick y consola falsos ---- */
void     Tick_Init(void) {}
uint32_t Tick_Ms(void) { return now_ms; }
static char txbuf[8192]; static int ntx;
static uint8_t rxq[512]; static int rxh, rxt;
void Console_Init(void) {}
void Console_Service(void) {}
bool Console_ReadByte(uint8_t *b) { if (rxh == rxt) return false; *b = rxq[rxt++]; return true; }
bool Console_WriteBytes(const uint8_t *p, uint16_t n) { if (ntx + n >= (int)sizeof txbuf) return false; memcpy(&txbuf[ntx], p, n); ntx += n; txbuf[ntx] = 0; return true; }
bool Console_Write(const char *s) { return Console_WriteBytes((const uint8_t *)s, (uint16_t)strlen(s)); }
uint16_t Console_TxFree(void) { return 512; }
uint32_t Console_RxFaultCount(void) { return 0; }
void Console_GetStats(ConsoleStats *o) { (void)o; }

static void step(void)
{
    now_ms++; now_us = (long)now_ms * 1000;
    isr_phase();
    App_Loop();
}
static void run(int ms) { for (int i = 0; i < ms; i++) step(); }
static void press(char key)
{
    const char *map = "123A456B789C*0#D"; const char *p = strchr(map, key);
    int idx = (int)(p - map); pressR = idx / 4; pressC = idx % 4; run(80); pressR = pressC = -1; run(80);
}
static void uart(const char *s) { for (; *s; s++) rxq[rxh++] = (uint8_t)*s; run(20); }
static const char *take(void) { static char t[8192]; strcpy(t, txbuf); ntx = 0; txbuf[0] = 0; return t; }

int main(void)
{
    hw_reset(0x27);
    App_Init();

    /* PA-1: bienvenida y MANUAL en menos de 3 s */
    run(200);
    printf("PA-1 a los 200 ms: [%.16s] / [%.16s]\n", &ddram[0], &ddram[0x40]);
    CHECK(!strncmp(&ddram[0], "   SonarStep    ", 16));
    run(1000);
    printf("PA-1 a los 1200 ms: [%.16s] / [%.16s]\n", &ddram[0], &ddram[0x40]);
    CHECK(disp_is("MAN ANG:000.0", "D:---.-cm T:20.0"));

    /* PA-2: A 1 3 5 # */
    press('A'); press('1'); press('3');
    CHECK(disp_is("MAN SET:13_", "D:---.-cm T:20.0"));
    press('5');
    CHECK(disp_is("MAN SET:135_", "D:---.-cm T:20.0"));
    press('#');
    printf("PA-2: [%.16s]\n", &ddram[0]);
    CHECK(disp_is("MAN ANG:135.0", "D:---.-cm T:20.0"));

    /* modos con teclas */
    press('B'); CHECK(disp_is("SCN ANG:135.0", "D:---.-cm T:20.0"));
    press('C'); CHECK(disp_is("ALM ANG:135.0", "D:---.-cm T:20.0"));
    press('A'); CHECK(disp_is("MAN ANG:135.0", "D:---.-cm T:20.0"));
    /* borrar con * y valor fuera de rango */
    press('9'); press('9'); press('*'); CHECK(disp_is("MAN ANG:135.0", "D:---.-cm T:20.0"));
    press('9'); press('9'); press('9'); press('#');
    CHECK(disp_is("VALOR 0 A 180", "D:---.-cm T:20.0"));
    run(1300); CHECK(disp_is("MAN ANG:135.0", "D:---.-cm T:20.0"));
    press('1'); press('8'); press('0'); press('#'); CHECK(disp_is("MAN ANG:180.0", "D:---.-cm T:20.0"));
    press('1'); press('2'); press('3'); press('4'); CHECK(disp_is("MAN SET:123_", "D:---.-cm T:20.0")); /* el cuarto digito se ignora */
    press('*');
    press('#'); CHECK(disp_is("MAN ANG:180.0", "D:---.-cm T:20.0"));  /* # sin digitos no cambia nada */
    press('D'); CHECK(disp_is("MAN ANG:180.0", "D:---.-cm T:20.0"));

    /* UART */
    take();
    uart("GOTO 135\r\n"); CHECK(!strcmp(take(), "OK\r\n")); run(300); CHECK(disp_is("MAN ANG:135.0", "D:---.-cm T:20.0"));
    uart("MEAS\r\n");     { char exp[80]; snprintf(exp, sizeof exp, "D,%u,135.0,---,20.0\r\nOK\r\n", (unsigned)now_ms - 20 + 0); const char *g = take();
                            CHECK(!strncmp(g, "D,", 2) && strstr(g, ",135.0,---,20.0\r\nOK\r\n") != NULL); (void)exp; printf("MEAS -> %s", g); }
    uart("TEMP\r\n");     CHECK(!strcmp(take(), "T,20.0,343.4\r\nOK\r\n"));
    uart("STATUS\r\n");   CHECK(!strcmp(take(), "S,MAN,135.0,50,20.0\r\nOK\r\n"));
    uart("MODE SCAN\r\n"); CHECK(!strcmp(take(), "OK\r\n")); run(150); CHECK(disp_is("SCN ANG:135.0", "D:---.-cm T:20.0"));
    uart("STATUS\r\n");   CHECK(!strcmp(take(), "S,SCAN,135.0,50,20.0\r\nOK\r\n"));
    uart("GOTO 45\r\n");  CHECK(!strcmp(take(), "OK\r\n")); run(150); CHECK(disp_is("MAN ANG:045.0", "D:---.-cm T:20.0"));
    uart("MODE ALARM\r\n"); CHECK(!strcmp(take(), "OK\r\n"));
    uart("GOTO 200\r\n"); CHECK(!strcmp(take(), "ERR 2\r\n"));
    uart("GOTO\r\n");     CHECK(!strcmp(take(), "ERR 2\r\n"));
    uart("HOLA\r\n");     CHECK(!strcmp(take(), "ERR 1\r\n"));
    uart("mode man\r\n"); CHECK(!strcmp(take(), "ERR 1\r\n"));
    uart("\r\n");         CHECK(!strcmp(take(), ""));                       /* linea vacia: sin respuesta */
    uart("STOP\r\n");     CHECK(!strcmp(take(), "OK\r\n")); run(150); CHECK(disp_is("FALLA  * = RESET", "D:---.-cm T:20.0"));
    uart("MODE MAN\r\n"); CHECK(!strcmp(take(), "ERR 2\r\n"));
    uart("GOTO 10\r\n");  CHECK(!strcmp(take(), "ERR 2\r\n"));
    press('A');           CHECK(disp_is("FALLA  * = RESET", "D:---.-cm T:20.0"));   /* en FALLA solo sirve * */
    uart("RESET\r\n");    CHECK(!strcmp(take(), "OK\r\n")); run(150); CHECK(disp_is("MAN ANG:045.0", "D:---.-cm T:20.0"));
    uart("STOP\r\n"); take(); run(150); press('*'); CHECK(disp_is("MAN ANG:045.0", "D:---.-cm T:20.0"));
    uart("RESET\r\n");    CHECK(!strcmp(take(), "OK\r\n"));                 /* RESET fuera de FALLA no hace dano */
    uart("MEAS\nTEMP\n"); CHECK(strstr(take(), "T,20.0,343.4\r\nOK\r\n") != NULL);     /* LF solo tambien sirve */
    uart("12345678901234567890123456789012345\r\n"); CHECK(!strcmp(take(), "ERR 1\r\n"));  /* linea muy larga */

    printf("violaciones del LCD simulado: %d  arranques dobles: %d\n", viol, doubleStart);
    CHECK(viol == 0); CHECK(doubleStart == 0);
    printf(fails ? "RESULTADO app: %d fallas\n" : "RESULTADO app: todo bien (%d fallas)\n", fails);
    return fails != 0;
}
