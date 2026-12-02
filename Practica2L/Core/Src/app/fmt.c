/* fmt.c - Escritura acotada de texto y de decimales, sin printf ni float. */
#include "fmt.h"

void Fmt_Init(FmtOut *o, char *buf, uint16_t capacity)
{
    o->start = buf;
    o->p     = buf;
    o->end   = buf + capacity;
    o->ok    = true;
}

void Fmt_Char(FmtOut *o, char c)
{
    if (o->p < o->end) {
        *o->p = c;
        o->p++;
    } else {
        o->ok = false;
    }
}

void Fmt_Str(FmtOut *o, const char *s)
{
    while (*s != '\0') {
        Fmt_Char(o, *s);
        s++;
    }
}

/* Escribe v con al menos minDigits cifras (rellena con ceros). */
static void put_digits(FmtOut *o, uint32_t v, uint8_t minDigits)
{
    char    tmp[10];
    uint8_t n = 0U;

    do {
        tmp[n] = (char)('0' + (char)(v % 10U));
        n++;
        v /= 10U;
    } while ((v != 0U) && (n < (uint8_t)sizeof(tmp)));
    while ((n < minDigits) && (n < (uint8_t)sizeof(tmp))) {
        tmp[n] = '0';
        n++;
    }
    while (n > 0U) {
        n--;
        Fmt_Char(o, tmp[n]);
    }
}

void Fmt_U32(FmtOut *o, uint32_t v)
{
    put_digits(o, v, 1U);
}

void Fmt_Tenths(FmtOut *o, int32_t tenths, uint8_t minInt)
{
    uint32_t a;

    if (tenths < 0) {
        Fmt_Char(o, '-');
        a = (uint32_t)(-(tenths + 1)) + 1U;     /* valor absoluto sin desbordar en el minimo */
    } else {
        a = (uint32_t)tenths;
    }
    put_digits(o, a / 10U, (minInt == 0U) ? 1U : minInt);
    Fmt_Char(o, '.');
    Fmt_Char(o, (char)('0' + (char)(a % 10U)));
}

void Fmt_PadTo(FmtOut *o, uint8_t width)
{
    while (((uint32_t)(o->p - o->start) < width) && (o->p < o->end)) {
        *o->p = ' ';
        o->p++;
    }
}

void Fmt_Terminate(FmtOut *o)
{
    *o->p = '\0';       /* el arreglo tiene un byte mas que la capacidad */
}

uint16_t Fmt_Len(const FmtOut *o)
{
    return (uint16_t)(o->p - o->start);
}

bool Fmt_Ok(const FmtOut *o)
{
    return o->ok;
}
