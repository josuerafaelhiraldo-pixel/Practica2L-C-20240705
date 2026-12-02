/* keypad.c - Teclado matricial 4x4 con antirrebote (GPIO-01).
 * Pines: filas KP_R1..KP_R4 (salida) y columnas KP_C1..KP_C4 (entrada con pull-up); los nombres
 * los genera CubeMX en main.h a partir de las etiquetas del .ioc. */
#include "keypad.h"
#include "app_config.h"
#include "main.h"

static GPIO_TypeDef *const k_rowPort[KP_ROWS] = {
    KP_R1_GPIO_Port, KP_R2_GPIO_Port, KP_R3_GPIO_Port, KP_R4_GPIO_Port
};
static const uint16_t k_rowPin[KP_ROWS] = { KP_R1_Pin, KP_R2_Pin, KP_R3_Pin, KP_R4_Pin };

static GPIO_TypeDef *const k_colPort[KP_COLS] = {
    KP_C1_GPIO_Port, KP_C2_GPIO_Port, KP_C3_GPIO_Port, KP_C4_GPIO_Port
};
static const uint16_t k_colPin[KP_COLS] = { KP_C1_Pin, KP_C2_Pin, KP_C3_Pin, KP_C4_Pin };

static const char k_keymap[KP_ROWS][KP_COLS] = KP_KEYMAP;

/* Todo esto lo usa solo main: no hay interrupciones en este modulo. */
static uint8_t  s_row;              /* fila que esta en bajo ahora */
static uint16_t s_scan;             /* barrido en curso: bit (fila * 4 + columna) = tecla presionada */
static uint16_t s_last;             /* ultimo barrido completo */
static uint8_t  s_same;             /* barridos completos seguidos iguales a s_last */
static uint16_t s_stable;           /* teclas aceptadas (ya sin rebote) */

static char     s_q[KP_QUEUE_SIZE];
static uint8_t  s_qHead;
static uint8_t  s_qTail;
static uint32_t s_dropped;

static void q_put(char c)
{
    uint8_t next = (uint8_t)((s_qHead + 1U) & (KP_QUEUE_SIZE - 1U));

    if (next == s_qTail) {
        s_dropped++;            /* cola llena: se pierde la tecla y se cuenta */
        return;
    }
    s_q[s_qHead] = c;
    s_qHead = next;
}

void Keypad_Init(void)
{
    uint8_t r;

    for (r = 0U; r < KP_ROWS; r++) {
        HAL_GPIO_WritePin(k_rowPort[r], k_rowPin[r], GPIO_PIN_SET);
    }
    s_row = 0U;
    s_scan = 0U;
    s_last = 0U;
    s_same = 0U;
    s_stable = 0U;
    s_qHead = 0U;
    s_qTail = 0U;
    s_dropped = 0U;
    HAL_GPIO_WritePin(k_rowPort[0], k_rowPin[0], GPIO_PIN_RESET);   /* empieza por la fila 1 */
}

/* Se llama al terminar un barrido completo (las 4 filas leidas). */
static void end_of_scan(void)
{
    if (s_scan == s_last) {
        if (s_same < 255U) {
            s_same++;
        }
    } else {
        s_last = s_scan;
        s_same = 1U;
    }

    if ((s_same >= KP_STABLE_SCANS) && (s_scan != s_stable)) {
        uint16_t newly = (uint16_t)(s_scan & (uint16_t)~s_stable);   /* teclas recien presionadas */
        uint8_t  bit;

        s_stable = s_scan;
        for (bit = 0U; bit < (KP_ROWS * KP_COLS); bit++) {
            if ((newly & (uint16_t)(1U << bit)) != 0U) {
                q_put(k_keymap[bit / KP_COLS][bit % KP_COLS]);
            }
        }
    }
}

void Keypad_Service(void)
{
    uint8_t  c;
    uint16_t rowBits = 0U;

    /* 1) La fila actual lleva 1 ms en bajo: una tecla presionada baja su columna. */
    for (c = 0U; c < KP_COLS; c++) {
        if (HAL_GPIO_ReadPin(k_colPort[c], k_colPin[c]) == GPIO_PIN_RESET) {
            rowBits |= (uint16_t)(1U << ((s_row * KP_COLS) + c));
        }
    }
    s_scan = (uint16_t)((s_scan & (uint16_t)~(0x0FU << (s_row * KP_COLS))) | rowBits);

    /* 2) Se suelta la fila y se pasa a la siguiente. */
    HAL_GPIO_WritePin(k_rowPort[s_row], k_rowPin[s_row], GPIO_PIN_SET);
    s_row++;
    if (s_row >= KP_ROWS) {
        s_row = 0U;
        end_of_scan();
    }
    HAL_GPIO_WritePin(k_rowPort[s_row], k_rowPin[s_row], GPIO_PIN_RESET);
}

bool Keypad_GetKey(char *key)
{
    if (s_qTail == s_qHead) {
        return false;
    }
    *key = s_q[s_qTail];
    s_qTail = (uint8_t)((s_qTail + 1U) & (KP_QUEUE_SIZE - 1U));
    return true;
}

uint16_t Keypad_Mask(void)
{
    return s_stable;
}

uint32_t Keypad_Dropped(void)
{
    return s_dropped;
}
