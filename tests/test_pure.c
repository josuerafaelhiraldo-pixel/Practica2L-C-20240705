#include <stdio.h>
#include <string.h>
#include "cmd.h"
#include "line.h"
#include "fmt.h"
#include "sonic.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FALLA l.%d: %s\n", __LINE__, #c); fails++; } } while (0)

static CmdType parse(const char *s, Cmd *c) { Cmd_Parse(s, c); return c->type; }

static void feed_str(LineReader *lr, const char *s, LineEvent *last, char *text)
{
    for (; *s; s++) {
        LineEvent e = Line_Feed(lr, (uint8_t)*s);
        if (e != LINE_NONE) { *last = e; if (e == LINE_READY) strcpy(text, Line_Text(lr)); }
    }
}

int main(void)
{
    Cmd c;
    char b[80];
    uint16_t n;

    /* ---- fmt ---- */
    { FmtOut o; char t[20];
      Fmt_Init(&o, t, 19); Fmt_Tenths(&o, 900, 3); Fmt_Terminate(&o); CHECK(!strcmp(t, "090.0"));
      Fmt_Init(&o, t, 19); Fmt_Tenths(&o, 1800, 3); Fmt_Terminate(&o); CHECK(!strcmp(t, "180.0"));
      Fmt_Init(&o, t, 19); Fmt_Tenths(&o, 0, 3); Fmt_Terminate(&o); CHECK(!strcmp(t, "000.0"));
      Fmt_Init(&o, t, 19); Fmt_Tenths(&o, 0, 1); Fmt_Terminate(&o); CHECK(!strcmp(t, "0.0"));
      Fmt_Init(&o, t, 19); Fmt_Tenths(&o, 255, 1); Fmt_Terminate(&o); CHECK(!strcmp(t, "25.5"));
      Fmt_Init(&o, t, 19); Fmt_Tenths(&o, -55, 1); Fmt_Terminate(&o); CHECK(!strcmp(t, "-5.5"));
      Fmt_Init(&o, t, 19); Fmt_Tenths(&o, -5, 1); Fmt_Terminate(&o); CHECK(!strcmp(t, "-0.5"));
      Fmt_Init(&o, t, 19); Fmt_Tenths(&o, (-2147483647 - 1), 1); Fmt_Terminate(&o); CHECK(Fmt_Ok(&o));
      Fmt_Init(&o, t, 3); Fmt_Str(&o, "ABCD"); CHECK(!Fmt_Ok(&o)); Fmt_Terminate(&o); CHECK(!strcmp(t, "ABC"));
      Fmt_Init(&o, t, 8); Fmt_Str(&o, "AB"); Fmt_PadTo(&o, 5); Fmt_Terminate(&o); CHECK(!strcmp(t, "AB   "));
      Fmt_Init(&o, t, 19); Fmt_U32(&o, 4294967295u); Fmt_Terminate(&o); CHECK(!strcmp(t, "4294967295"));
    }

    /* ---- sonic ---- */
    CHECK(Sonic_SpeedDms(200) == 3434);       /* 343,4 m/s a 20 C */
    CHECK(Sonic_SpeedDms(0) == 3313);
    CHECK(Sonic_SpeedDms(250) == 3465);       /* 331,3 + 15,15 = 346,45 -> 346,5 */
    CHECK(Sonic_SpeedDms(-100) == 3252);      /* 331.3 - 6.06 = 325.24 */
    CHECK(Sonic_DistTenths(5830, 200) == 1001);   /* 100,1 cm */
    CHECK(Sonic_DistTenths(0, 200) == 0);
    CHECK(Sonic_DistTenths(30000, 400) > 0);
    /* 58 us por cm a 20 C aprox: 580 us -> 9,95 cm */
    printf("v(25.0C)=%d  d(2915us,25C)=%d\n", Sonic_SpeedDms(250), Sonic_DistTenths(2915, 250));

    /* ---- cmd validos ---- */
    CHECK(parse("MODE MAN", &c) == CMD_MODE && c.mode == SONAR_MAN);
    CHECK(parse("MODE SCAN", &c) == CMD_MODE && c.mode == SONAR_SCAN);
    CHECK(parse("MODE ALARM", &c) == CMD_MODE && c.mode == SONAR_ALARM);
    CHECK(parse("GOTO 0", &c) == CMD_GOTO && c.angleTenths == 0);
    CHECK(parse("GOTO 90", &c) == CMD_GOTO && c.angleTenths == 900);
    CHECK(parse("GOTO 135", &c) == CMD_GOTO && c.angleTenths == 1350);
    CHECK(parse("GOTO 180", &c) == CMD_GOTO && c.angleTenths == 1800);
    CHECK(parse("GOTO 180.0", &c) == CMD_GOTO && c.angleTenths == 1800);
    CHECK(parse("GOTO 12.5", &c) == CMD_GOTO && c.angleTenths == 125);
    CHECK(parse("GOTO 007", &c) == CMD_GOTO && c.angleTenths == 70);
    CHECK(parse("MEAS", &c) == CMD_MEAS);
    CHECK(parse("TEMP", &c) == CMD_TEMP);
    CHECK(parse("STATUS", &c) == CMD_STATUS);
    CHECK(parse("STOP", &c) == CMD_STOP);
    CHECK(parse("RESET", &c) == CMD_RESET);

    /* ---- cmd invalidos ---- */
    CHECK(parse("HOLA", &c) == CMD_ERR_UNKNOWN);
    CHECK(parse("mode man", &c) == CMD_ERR_UNKNOWN);
    CHECK(parse("MODEMAN", &c) == CMD_ERR_UNKNOWN);
    CHECK(parse("MEASX", &c) == CMD_ERR_UNKNOWN);
    CHECK(parse(" MEAS", &c) == CMD_ERR_UNKNOWN);
    CHECK(parse("MODE", &c) == CMD_ERR_VALUE);
    CHECK(parse("MODE ", &c) == CMD_ERR_VALUE);
    CHECK(parse("MODE XYZ", &c) == CMD_ERR_VALUE);
    CHECK(parse("MODE MAN ", &c) == CMD_ERR_VALUE);
    CHECK(parse("MODE  MAN", &c) == CMD_ERR_VALUE);
    CHECK(parse("MODE man", &c) == CMD_ERR_VALUE);
    CHECK(parse("GOTO", &c) == CMD_ERR_VALUE);
    CHECK(parse("GOTO 181", &c) == CMD_ERR_VALUE);
    CHECK(parse("GOTO 180.1", &c) == CMD_ERR_VALUE);
    CHECK(parse("GOTO 200", &c) == CMD_ERR_VALUE);
    CHECK(parse("GOTO -5", &c) == CMD_ERR_VALUE);
    CHECK(parse("GOTO abc", &c) == CMD_ERR_VALUE);
    CHECK(parse("GOTO 9x", &c) == CMD_ERR_VALUE);
    CHECK(parse("GOTO 1000", &c) == CMD_ERR_VALUE);
    CHECK(parse("GOTO 5.", &c) == CMD_ERR_VALUE);
    CHECK(parse("GOTO 5.55", &c) == CMD_ERR_VALUE);
    CHECK(parse("GOTO 90 ", &c) == CMD_ERR_VALUE);
    CHECK(parse("MEAS 1", &c) == CMD_ERR_VALUE);
    CHECK(parse("STATUS ", &c) == CMD_ERR_VALUE);
    CHECK(parse("RESET NOW", &c) == CMD_ERR_VALUE);

    /* ---- formatos ---- */
    n = Cmd_FormatD(b, sizeof b, 152340u, 900, 1234, 255); b[n] = 0;
    CHECK(!strcmp(b, "D,152340,90.0,123.4,25.5\r\n"));
    n = Cmd_FormatD(b, sizeof b, 152540u, 950, -1, 255); b[n] = 0;
    CHECK(!strcmp(b, "D,152540,95.0,---,25.5\r\n"));
    n = Cmd_FormatStatus(b, sizeof b, SONAR_SCAN, 1800, 50, 200); b[n] = 0;
    CHECK(!strcmp(b, "S,SCAN,180.0,50,20.0\r\n"));
    n = Cmd_FormatTemp(b, sizeof b, 200); b[n] = 0;
    CHECK(!strcmp(b, "T,20.0,343.4\r\n"));
    CHECK(Cmd_FormatD(b, 10, 1u, 1, 1, 1) == 0);      /* no cabe */
    n = Cmd_FormatD(b, sizeof b, 4294967295u, 1800, 3000, -400); CHECK(n > 0 && n < 64);

    /* ---- line ---- */
    { LineReader lr; LineEvent e; char t[40];
      Line_Init(&lr);
      e = LINE_NONE; feed_str(&lr, "MEAS\r\n", &e, t); CHECK(e == LINE_EMPTY);   /* el LF sobrante */
      Line_Init(&lr); e = LINE_NONE; t[0]=0; feed_str(&lr, "MEAS\r", &e, t); CHECK(e == LINE_READY && !strcmp(t, "MEAS"));
      Line_Init(&lr); e = LINE_NONE; t[0]=0; feed_str(&lr, "MEAS\n", &e, t); CHECK(e == LINE_READY && !strcmp(t, "MEAS"));
      Line_Init(&lr); e = LINE_NONE; feed_str(&lr, "\r\n", &e, t); CHECK(e == LINE_EMPTY);
      Line_Init(&lr); e = LINE_NONE; feed_str(&lr, "AB\tC\n", &e, t); CHECK(e == LINE_ERROR);
      Line_Init(&lr); e = LINE_NONE; feed_str(&lr, "123456789012345678901234567890123\n", &e, t); CHECK(e == LINE_ERROR); /* 33 */
      Line_Init(&lr); e = LINE_NONE; t[0]=0; feed_str(&lr, "12345678901234567890123456789012\n", &e, t); CHECK(e == LINE_READY); /* 32 */
      Line_Init(&lr); e = LINE_NONE; feed_str(&lr, "ABC", &e, t); Line_Poison(&lr); feed_str(&lr, "\r", &e, t); CHECK(e == LINE_ERROR);
      /* tras un error, la linea siguiente sale limpia */
      Line_Init(&lr); e = LINE_NONE; feed_str(&lr, "A\tB\n", &e, t); CHECK(e == LINE_ERROR);
      e = LINE_NONE; t[0]=0; feed_str(&lr, "STOP\n", &e, t); CHECK(e == LINE_READY && !strcmp(t, "STOP"));
    }

    /* ---- M6 sintetico: 35 validos y 15 invalidos ---- */
    {
        const char *valid[] = { "MODE MAN","MODE SCAN","MODE ALARM","GOTO 0","GOTO 45","GOTO 90","GOTO 135","GOTO 180",
            "MEAS","TEMP","STATUS","STOP","RESET","MEAS","TEMP","STATUS","GOTO 10","GOTO 170","MODE MAN","MODE SCAN",
            "MODE ALARM","GOTO 5","GOTO 175","MEAS","TEMP","STATUS","STOP","RESET","GOTO 1","GOTO 179","MODE MAN",
            "MEAS","TEMP","STATUS","RESET" };
        const char *inval[] = { "HOLA","GOTO 200","GOTO -1","MODE XYZ","MODE","GOTO","GOTO abc","meas","STATUS 1","FOO BAR",
            "GOTO 181","MODE 5","TEMP?","GOTO 90 90","123" };
        int ok = 0, i;
        CHECK(sizeof valid/sizeof *valid == 35 && sizeof inval/sizeof *inval == 15);
        for (i = 0; i < 35; i++) { Cmd_Parse(valid[i], &c); if (c.type < CMD_ERR_UNKNOWN) ok++; }
        for (i = 0; i < 15; i++) { Cmd_Parse(inval[i], &c); if (c.type >= CMD_ERR_UNKNOWN) ok++; }
        CHECK(ok == 50);
    }

    printf(fails ? "RESULTADO: %d fallas\n" : "RESULTADO: todo bien (%d fallas)\n", fails);
    return fails != 0;
}
