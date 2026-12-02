#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "lcd.h"
#include "app_config.h"
#include "i2c.h"

GPIO_TypeDef sim_GPIOA, sim_GPIOB, sim_GPIOC;
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *p, uint16_t pin) { (void)p; (void)pin; return GPIO_PIN_SET; }
void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint16_t pin, GPIO_PinState s) { (void)p; (void)pin; (void)s; }

void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *hi2c);
void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c);

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FALLA l.%d: %s\n", __LINE__, #c); fails++; } } while (0)

/* ================= Simulacion del hardware ================= */
I2C_HandleTypeDef hi2c1;
static long now_us;                 /* tiempo simulado en us */
static int  devAddr = 0x27;         /* direccion del modulo (0 = sin modulo) */
static bool hung;                   /* el bus no responde: nunca llega la interrupcion */
static int  injectNack;             /* cuantas transferencias siguientes fallan con NACK */
static int  recoverCalls, deinitCalls, doubleStart, xfers;

/* transferencia pendiente */
static bool   pend; static uint8_t pbuf[16]; static int plen, paddr, pnack;

/* ---- HD44780 simulado ---- */
static bool   mode8 = true;
static int    n30;                  /* cantidad de 0x30 recibidos en modo 8 bits */
static long   tPower = 0, tFirst30 = -1, tSecond30 = -1;
static long   busyUntil;
static bool   haveHi; static uint8_t hiNib; static bool hiRs;
static int    ddaddr; static bool incr = true;
static bool   dispOn, funcOk, entryOk, cleared;
static char   ddram[0x80];
static int    viol;                 /* violaciones de tiempo o de protocolo */
static int    charWrites;
static uint8_t prevE;

static void viol_(const char *m) { if (viol < 5) printf("  violacion: %s (t=%ld us)\n", m, now_us); viol++; }

static void lcd_exec(bool rs, uint8_t b)
{
    if (now_us < busyUntil) viol_("comando enviado con el LCD ocupado");
    if (!rs) {
        if (b == 0x01) { memset(ddram, ' ', sizeof ddram); ddaddr = 0; busyUntil = now_us + 1520; cleared = true; }
        else if (b == 0x28) { funcOk = true; busyUntil = now_us + 37; }
        else if (b == 0x08) { dispOn = false; busyUntil = now_us + 37; }
        else if (b == 0x0C) { dispOn = true; busyUntil = now_us + 37; }
        else if (b == 0x06) { incr = true; entryOk = true; busyUntil = now_us + 37; }
        else if (b & 0x80)  { ddaddr = b & 0x7F; busyUntil = now_us + 37; }
        else viol_("comando desconocido");
    } else {
        if (!(funcOk && cleared)) viol_("dato antes de terminar el arranque");
        ddram[ddaddr & 0x7F] = (char)b; charWrites++;
        if (incr) ddaddr++;
        busyUntil = now_us + 37;
    }
}

static void lcd_nibble(bool rs, uint8_t nib)
{
    if (mode8) {
        uint8_t cmd = (uint8_t)(nib << 4);
        if (rs) { viol_("dato en modo 8 bits"); return; }
        if (cmd == 0x30) {
            n30++;
            if (n30 == 1) { if (now_us - tPower < 15000) viol_("primer 0x30 antes de 15 ms"); tFirst30 = now_us; }
            if (n30 == 2) { if (now_us - tFirst30 < 4100) viol_("segundo 0x30 antes de 4,1 ms"); tSecond30 = now_us; }
            if (n30 == 3) { if (now_us - tSecond30 < 100) viol_("tercer 0x30 antes de 100 us"); }
        } else if (cmd == 0x20 && n30 >= 3) {
            if (now_us < busyUntil) viol_("0x20 antes de tiempo");
            mode8 = false; haveHi = false;
        } else viol_("secuencia de arranque incorrecta");
        busyUntil = now_us + 100;
        return;
    }
    if (!haveHi) { haveHi = true; hiNib = nib; hiRs = rs; }
    else { haveHi = false; if (rs != hiRs) viol_("RS cambio entre nibbles"); lcd_exec(rs, (uint8_t)((hiNib << 4) | nib)); }
}

static void feed_bytes(const uint8_t *p, int n)
{
    for (int i = 0; i < n; i++) {
        uint8_t b = p[i]; uint8_t E = (b & 0x04) ? 1 : 0;
        if (!(b & 0x08)) viol_("luz de fondo apagada");
        if (b & 0x02) viol_("RW en alto");
        if (prevE && !E) lcd_nibble(b & 0x01, (uint8_t)(b >> 4));
        prevE = E;
        now_us += 23;               /* un byte a 400 kHz */
    }
}

HAL_StatusTypeDef HAL_I2C_Master_Transmit_IT(I2C_HandleTypeDef *h, uint16_t addr, uint8_t *p, uint16_t n)
{
    (void)h;
    if (pend) { doubleStart++; return HAL_BUSY; }
    xfers++;
    pend = true; paddr = addr; plen = n; memcpy(pbuf, p, n);
    pnack = (injectNack > 0) || ((addr >> 1) != devAddr);
    if (injectNack > 0) injectNack--;
    return HAL_OK;
}
HAL_StatusTypeDef HAL_I2C_DeInit(I2C_HandleTypeDef *h) { (void)h; deinitCalls++; pend = false; return HAL_OK; }
void MX_I2C1_Init(void) { recoverCalls++; }

/* La "ISR": completa la transferencia pendiente (como mucho una por ms) */
static void isr_phase(void)
{
    if (!pend || hung) return;
    if (pnack) { pend = false; HAL_I2C_ErrorCallback(&hi2c1); return; }
    feed_bytes(pbuf, plen);
    pend = false;
    HAL_I2C_MasterTxCpltCallback(&hi2c1);
}

static void run_ms(int ms)
{
    for (int i = 0; i < ms; i++) {
        long t0 = now_us;
        isr_phase();
        Lcd_Service();
        now_us = t0 + 1000;
    }
}

static void hw_reset(int addr)
{
    memset(ddram, ' ', sizeof ddram);
    mode8 = true; n30 = 0; haveHi = false; ddaddr = 0; dispOn = funcOk = entryOk = cleared = false;
    busyUntil = 0; viol = 0; charWrites = 0; prevE = 0; pend = false; hung = false; injectNack = 0;
    recoverCalls = deinitCalls = doubleStart = xfers = 0;
    devAddr = addr; now_us = 0; tPower = 0;
}
static void show(char out[2][17])
{
    for (int r = 0; r < 2; r++) { memcpy(out[r], &ddram[r ? 0x40 : 0], 16); out[r][16] = 0; }
}
static bool disp_is(const char *l0, const char *l1)
{
    char d[2][17], a[17], b[17]; show(d);
    snprintf(a, sizeof a, "%-16s", l0); snprintf(b, sizeof b, "%-16s", l1);
    return !strcmp(d[0], a) && !strcmp(d[1], b);
}

int main(void)
{
    /* ---- A: modulo en 0x27 ---- */
    hw_reset(0x27);
    Lcd_Init();
    Lcd_SetLine(0, "MAN ANG:090.0");
    Lcd_SetLine(1, "D:123.4cm T:25.5");
    { int t = 0; while (Lcd_GetState() != LCD_READY && t < 500) { run_ms(1); t++; }
      printf("A: LCD listo a los %d ms (arranque)\n", t);
      CHECK(Lcd_GetState() == LCD_READY); CHECK(t < 120); }
    run_ms(150);
    printf("A: fila0=[%.16s] fila1=[%.16s] violaciones=%d\n", &ddram[0], &ddram[0x40], viol);
    CHECK(disp_is("MAN ANG:090.0", "D:123.4cm T:25.5"));
    CHECK(viol == 0); CHECK(Lcd_GetAddr() == 0x27); CHECK(doubleStart == 0); CHECK(dispOn);

    /* ---- D: solo se reescriben las celdas que cambian ---- */
    { int before = charWrites;
      Lcd_SetLine(0, "MAN ANG:095.0");
      run_ms(50);
      CHECK(disp_is("MAN ANG:095.0", "D:123.4cm T:25.5"));
      printf("D: celdas reescritas = %d (esperado 1)\n", charWrites - before);
      CHECK(charWrites - before == 1); }
    { int t = 0; Lcd_SetLine(0, "ABCDEFGHIJKLMNOP"); Lcd_SetLine(1, "0123456789ABCDEF");
      long t0 = now_us; while (!disp_is("ABCDEFGHIJKLMNOP", "0123456789ABCDEF") && t < 300) { run_ms(1); t++; }
      printf("D: refresco completo de 32 celdas en %ld ms\n", (now_us - t0) / 1000);
      CHECK(t < 100); CHECK(viol == 0); }
    Lcd_SetLine(0, "FALLA  * = RESET"); Lcd_SetLine(1, "");
    run_ms(150); CHECK(disp_is("FALLA  * = RESET", "")); CHECK(viol == 0);
    Lcd_PutText(1, 3, "xyz"); run_ms(30); CHECK(disp_is("FALLA  * = RESET", "   xyz")); 
    Lcd_SetLine(0, "a\tb"); run_ms(30); CHECK(disp_is("a?b", "   xyz"));
    Lcd_SetLine(5, "no debe pasar nada"); Lcd_PutText(0, 40, "xx"); run_ms(20); CHECK(disp_is("a?b", "   xyz"));

    /* ---- E: un NACK suelto en pleno funcionamiento ---- */
    Lcd_SetLine(0, "AFTER NACK 12345");
    injectNack = 2; run_ms(200);
    CHECK(disp_is("AFTER NACK 12345", "   xyz")); CHECK(Lcd_GetState() == LCD_READY);
    printf("E: tras 2 NACK sueltos: estado=%d violaciones=%d\n", (int)Lcd_GetState(), viol);

    /* ---- B: modulo en 0x3F ---- */
    hw_reset(0x3F);
    Lcd_Init(); Lcd_SetLine(0, "DIR 3F"); Lcd_SetLine(1, "OK");
    run_ms(400);
    printf("B: estado=%d dir=0x%02X violaciones=%d\n", (int)Lcd_GetState(), Lcd_GetAddr(), viol);
    CHECK(Lcd_GetState() == LCD_READY); CHECK(Lcd_GetAddr() == 0x3F); CHECK(disp_is("DIR 3F", "OK")); CHECK(viol == 0);

    /* ---- C: sin modulo; luego aparece ---- */
    hw_reset(0);
    Lcd_Init(); Lcd_SetLine(0, "LLEGUE TARDE");
    run_ms(300);
    printf("C: sin modulo -> estado=%d (esperado 2=FAILED)\n", (int)Lcd_GetState());
    CHECK(Lcd_GetState() == LCD_FAILED);
    run_ms(2500); CHECK(Lcd_GetState() == LCD_FAILED); CHECK(recoverCalls >= 2);
    devAddr = 0x27; mode8 = true; n30 = 0; viol = 0;
    run_ms(3000);
    printf("C: aparece el modulo -> estado=%d fila0=[%.16s] violaciones=%d\n", (int)Lcd_GetState(), &ddram[0], viol);
    CHECK(Lcd_GetState() == LCD_READY); CHECK(disp_is("LLEGUE TARDE", ""));

    /* ---- F: bus colgado (la interrupcion nunca llega) ---- */
    hw_reset(0x27);
    Lcd_Init(); Lcd_SetLine(0, "COLGADO");
    run_ms(200); CHECK(Lcd_GetState() == LCD_READY);
    hung = true; Lcd_SetLine(0, "OTRO TEXTO");
    run_ms(300);                                        /* no debe quedarse esperando */
    printf("F: bus colgado -> estado=%d reinicios del I2C=%d\n", (int)Lcd_GetState(), recoverCalls);
    CHECK(Lcd_GetState() == LCD_FAILED); CHECK(recoverCalls >= 1);
    hung = false; pend = false;
    mode8 = true; n30 = 0; haveHi = false;              /* el LCD tambien se reinicio */
    run_ms(3000);
    CHECK(Lcd_GetState() == LCD_READY); CHECK(disp_is("OTRO TEXTO", ""));
    CHECK(doubleStart == 0);

    printf(fails ? "RESULTADO LCD: %d fallas\n" : "RESULTADO LCD: todo bien (%d fallas)\n", fails);
    return fails != 0;
}
