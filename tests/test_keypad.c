#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "keypad.h"
#include "main.h"
#include "app_config.h"

GPIO_TypeDef sim_GPIOA, sim_GPIOB, sim_GPIOC;
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FALLA l.%d: %s\n", __LINE__, #c); fails++; } } while (0)

/* nivel de cada pin de fila (1 = alto) */
static int rowLevel[4] = {1,1,1,1};
static GPIO_TypeDef *const rp[4] = { KP_R1_GPIO_Port, KP_R2_GPIO_Port, KP_R3_GPIO_Port, KP_R4_GPIO_Port };
static const uint16_t rpin[4] = { KP_R1_Pin, KP_R2_Pin, KP_R3_Pin, KP_R4_Pin };
static GPIO_TypeDef *const cp[4] = { KP_C1_GPIO_Port, KP_C2_GPIO_Port, KP_C3_GPIO_Port, KP_C4_GPIO_Port };
static const uint16_t cpin[4] = { KP_C1_Pin, KP_C2_Pin, KP_C3_Pin, KP_C4_Pin };

static int now_ms;
/* contacto(r,c,t): lo define cada escenario */
static int (*contact)(int r, int c, int t);

void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint16_t pin, GPIO_PinState s)
{
    for (int r = 0; r < 4; r++) if (p == rp[r] && pin == rpin[r]) rowLevel[r] = (s == GPIO_PIN_SET);
}
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *p, uint16_t pin)
{
    for (int c = 0; c < 4; c++) if (p == cp[c] && pin == cpin[c]) {
        for (int r = 0; r < 4; r++)
            if (rowLevel[r] == 0 && contact(r, c, now_ms)) return GPIO_PIN_RESET;
        return GPIO_PIN_SET;
    }
    printf("pin de columna desconocido\n"); exit(2);
}

static char got[64]; static int ngot;
static void run(int ms)
{
    char k;
    for (int i = 0; i < ms; i++) {
        now_ms++;
        Keypad_Service();
        while (Keypad_GetKey(&k)) { if (ngot < 63) got[ngot++] = k; }
    }
}
static void reset(int (*f)(int,int,int))
{
    contact = f; now_ms = 0; ngot = 0; got[0] = 0;
    for (int r = 0; r < 4; r++) rowLevel[r] = 1;
    Keypad_Init();
}
#define RESULT() (got[ngot] = 0, got)

/* --- escenarios --- */
static int sc_clean(int r, int c, int t)  { return r == 1 && c == 1 && t >= 100 && t < 400; }           /* '5' */
static unsigned rngs = 12345; static int rnd(void) { rngs = rngs * 1103515245u + 12345u; return (int)((rngs >> 16) & 1); }
static int sc_bounce(int r, int c, int t)
{
    if (!(r == 0 && c == 3)) return 0;                                                                   /* 'A' */
    if (t < 100) return 0;
    if (t < 110) return rnd();            /* rebote al pulsar: 10 ms */
    if (t < 500) return 1;
    if (t < 510) return rnd();            /* rebote al soltar: 10 ms */
    return 0;
}
static int sc_glitch5(int r, int c, int t)  { return r == 2 && c == 2 && t >= 100 && t < 105; }
static int sc_short15(int r, int c, int t)  { return r == 2 && c == 2 && t >= 100 && t < 115; }
static int sc_press40(int r, int c, int t)  { return r == 2 && c == 2 && t >= 100 && t < 140; }         /* '9' */
static int sc_seq(int r, int c, int t)
{
    if (r == 0 && c == 3 && t >= 100 && t < 200) return 1;       /* A */
    if (r == 3 && c == 2 && t >= 260 && t < 360) return 1;       /* # */
    return 0;
}
static int sc_hold(int r, int c, int t)   { return r == 3 && c == 1 && t >= 100 && t < 3100; }          /* '0' 3 s */
static int sc_two(int r, int c, int t)
{
    if (r == 0 && c == 0 && t >= 100 && t < 400) return 1;       /* 1 */
    if (r == 2 && c == 2 && t >= 100 && t < 400) return 1;       /* 9 */
    return 0;
}
static int sc_flood(int r, int c, int t)
{   /* 12 pulsaciones en la misma tecla cada 100 ms, sin que nadie lea la cola */
    if (!(r == 1 && c == 2)) return 0;
    return (t >= 100) && (((t - 100) % 100) < 50) && (t < 100 + 100*12);
}
static int sc_all_r, sc_all_c;
static int sc_all(int r, int c, int t) { return r == sc_all_r && c == sc_all_c && t >= 50 && t < 200; }

int main(void)
{
    reset(sc_clean);   run(600); CHECK(!strcmp(RESULT(), "5"));
    reset(sc_bounce);  run(700); CHECK(!strcmp(RESULT(), "A"));
    reset(sc_glitch5); run(400); CHECK(ngot == 0);
    reset(sc_short15); run(400); CHECK(ngot == 0);
    reset(sc_press40); run(400); CHECK(!strcmp(RESULT(), "9"));
    reset(sc_seq);     run(600); CHECK(!strcmp(RESULT(), "A#"));
    reset(sc_hold);    run(4000); CHECK(!strcmp(RESULT(), "0"));
    reset(sc_two);     run(600); CHECK(ngot == 2 && ((got[0]=='1' && got[1]=='9') || (got[0]=='9' && got[1]=='1')));
    /* cola llena: no se lee durante la prueba */
    reset(sc_flood);
    for (int i = 0; i < 1600; i++) { now_ms++; Keypad_Service(); }
    CHECK(Keypad_Dropped() >= 1);
    { char k; int n = 0; while (Keypad_GetKey(&k)) { n++; CHECK(k == '6'); } CHECK(n == (int)KP_QUEUE_SIZE - 1); }

    /* los 16 botones */
    { const char *map = "123A456B789C*0#D";
      for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) {
          sc_all_r = r; sc_all_c = c; reset(sc_all); run(400);
          CHECK(ngot == 1 && got[0] == map[r*4+c]);
      } }

    /* latencia: de la pulsacion a la entrega */
    reset(sc_clean);
    { int t0 = 100, t1 = -1; char k;
      for (int i = 0; i < 400; i++) { now_ms++; Keypad_Service(); if (Keypad_GetKey(&k) && t1 < 0) t1 = now_ms; }
      printf("latencia de la tecla: %d ms\n", t1 - t0); CHECK(t1 - t0 <= 40); }

    printf(fails ? "RESULTADO teclado: %d fallas\n" : "RESULTADO teclado: todo bien (%d fallas)\n", fails);
    return fails != 0;
}
