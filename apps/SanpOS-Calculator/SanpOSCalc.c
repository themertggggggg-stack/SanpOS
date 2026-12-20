/* SanpOS Calculator 1.0 - scientific calculator for SanpOS (Zune / MUI).
   One self-contained program: carries its own icon, follows the Zune colour preferences (light / dark),
   shows the busy pointer (zZ) while a long calculation, the clipboard or a file is being worked on.
   All code in this program is original. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/io.h>
#include <exec/tasks.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <devices/clipboard.h>
#include <libraries/mui.h>
#include <libraries/gadtools.h>
#include <intuition/intuition.h>
#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <graphics/rastport.h>
#include <graphics/text.h>
#include <utility/tagitem.h>
#include <clib/alib_protos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/utility.h>
#include <proto/muimaster.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "selficon.h"
#include "calc_icon.h"
#include "calc_engine.h"

#define MAXEXPR   500
#define HMAX      100
#define VERSION   "1.0"

#ifndef XGET
#define XGET(o, a) ({ IPTR x__ = 0; GetAttr((a), (o), &x__); x__; })
#endif

/* ------------------------------------------------------------------ globals */
static CalcCtx C;
static Object *app, *win, *strExpr, *txtResult, *txtInfo, *txtMem;
static Object *cycAngle, *cycFmt, *cycDec;
static Object *lstHist, *lstFunc, *lstConst, *tabs;
static Object *strConv, *txtConvRes, *cycCat, *pgConv;
static struct MUI_CustomClass *KeyClass;
static int  justEval, fmtMode, decIdx, haveVal, memUsed, gBusy, nHist, convHave;
static double lastVal;
static char lastRes[80], commitText[CE_BUF], convText[80];
static ULONG gT0;

static char hExpr[HMAX][MAXEXPR + 4];
static char hRes[HMAX][48];

static const char *ANGLES[] = { "Degrees", "Radians", "Gradians", NULL };
static const char *FMTS[]   = { "Auto", "Fixed", "Scientific", "Engineering", NULL };
static const char *DECS[]   = { "2", "3", "4", "6", "8", "10", "12", NULL };
static const int   decTab[] = { 2, 3, 4, 6, 8, 10, 12 };
static const char *TABS[]   = { "History", "Math", "Constants", "Units", NULL };

enum { CID_EVAL = 1, CID_PREVIEW, CID_ANGLE, CID_FMT, CID_DEC, CID_COPY, CID_PASTE, CID_CLEARH, CID_CLEARV, CID_ABOUT,
       CID_HDBL, CID_FDBL, CID_CDBL, CID_CONV, CID_CAT, CID_SWAP, CID_USE, CID_HUSE, KEYBASE = 100 };

enum { A_INS = 0, A_CLEAR, A_BKSP, A_EQ, A_NEG, A_MC, A_MR, A_MP, A_MM, A_MS };
enum { IC_NONE = 0, IC_COPY, IC_PASTE, IC_TRASH, IC_BKSP, IC_USE, IC_SWAP, IC_CLOCK };
enum { KK_NORMAL = 0, KK_OP, KK_EQ, KK_TOOL };

typedef struct { const char *label; const char *ins; short act; short kind; short icon; const char *help; } Key;

static const Key sciKeys[30] =
{
    { "MC", 0, A_MC, KK_NORMAL, 0, "Memory clear" }, { "MR", 0, A_MR, KK_NORMAL, 0, "Insert the memory value" },
    { "M+", 0, A_MP, KK_NORMAL, 0, "Add the result to memory" }, { "M-", 0, A_MM, KK_NORMAL, 0, "Subtract the result from memory" },
    { "MS", 0, A_MS, KK_NORMAL, 0, "Store the result in memory" },
    { "sin", "sin(", A_INS, 0, 0, 0 }, { "cos", "cos(", A_INS, 0, 0, 0 }, { "tan", "tan(", A_INS, 0, 0, 0 },
    { "pi", "pi", A_INS, 0, 0, "3.14159..." }, { "e", "e", A_INS, 0, 0, "2.71828..." },
    { "asin", "asin(", A_INS, 0, 0, 0 }, { "acos", "acos(", A_INS, 0, 0, 0 }, { "atan", "atan(", A_INS, 0, 0, 0 },
    { "x\262", "^2", A_INS, 0, 0, "Square" }, { "x^y", "^", A_INS, 0, 0, "Power" },
    { "sinh", "sinh(", A_INS, 0, 0, 0 }, { "cosh", "cosh(", A_INS, 0, 0, 0 }, { "tanh", "tanh(", A_INS, 0, 0, 0 },
    { "sqrt", "sqrt(", A_INS, 0, 0, "Square root" }, { "cbrt", "cbrt(", A_INS, 0, 0, "Cube root" },
    { "ln", "ln(", A_INS, 0, 0, "Natural logarithm" }, { "log", "log(", A_INS, 0, 0, "Logarithm base 10 (log(x,b) for any base)" },
    { "log2", "log2(", A_INS, 0, 0, 0 }, { "e^x", "exp(", A_INS, 0, 0, 0 }, { "10^x", "10^", A_INS, 0, 0, 0 },
    { "x!", "!", A_INS, 0, 0, "Factorial" }, { "nCr", "ncr(", A_INS, 0, 0, "Combinations: ncr(n,r)" },
    { "nPr", "npr(", A_INS, 0, 0, "Permutations: npr(n,r)" }, { "abs", "abs(", A_INS, 0, 0, "Absolute value" },
    { "ans", "ans", A_INS, 0, 0, "The previous answer" }
};

static const Key numKeys[24] =
{
    { "(", "(", A_INS, KK_OP, 0, 0 }, { ")", ")", A_INS, KK_OP, 0, 0 }, { ",", ",", A_INS, KK_OP, 0, "Separator for functions with several values" },
    { "x", "x", A_INS, 0, 0, "The variable x" },
    { "AC", 0, A_CLEAR, KK_OP, 0, "Clear the expression" }, { "", 0, A_BKSP, KK_OP, IC_BKSP, "Delete the last character" },
    { "%", "%", A_INS, KK_OP, 0, "Percent (or remainder between two numbers)" }, { "\367", "/", A_INS, KK_OP, 0, "Divide" },
    { "7", "7", A_INS, 0, 0, 0 }, { "8", "8", A_INS, 0, 0, 0 }, { "9", "9", A_INS, 0, 0, 0 }, { "\327", "*", A_INS, KK_OP, 0, "Multiply" },
    { "4", "4", A_INS, 0, 0, 0 }, { "5", "5", A_INS, 0, 0, 0 }, { "6", "6", A_INS, 0, 0, 0 }, { "-", "-", A_INS, KK_OP, 0, "Subtract" },
    { "1", "1", A_INS, 0, 0, 0 }, { "2", "2", A_INS, 0, 0, 0 }, { "3", "3", A_INS, 0, 0, 0 }, { "+", "+", A_INS, KK_OP, 0, "Add" },
    { "+/-", 0, A_NEG, 0, 0, "Change the sign" }, { "0", "0", A_INS, 0, 0, 0 }, { ".", ".", A_INS, 0, 0, 0 }, { "=", 0, A_EQ, KK_EQ, 0, "Calculate (or press Return)" }
};
#define NKEYS 54
static const Key *allKeys[NKEYS];

typedef struct { const char *show; const char *ins; } Item;
static const Item mathItems[] =
{
    { "sin(x)   cos(x)   tan(x)", "sin(" }, { "sec(x)   csc(x)   cot(x)", "sec(" }, { "asin(x)   acos(x)   atan(x)", "asin(" },
    { "atan2(y, x)   angle of a point", "atan2(" }, { "sinh   cosh   tanh   asinh   acosh   atanh", "sinh(" },
    { "ln(x)   natural logarithm", "ln(" }, { "log(x)   base 10  -  log(x, base)", "log(" }, { "log2(x)", "log2(" }, { "exp(x)   e to the power x", "exp(" },
    { "sqrt(x)   cbrt(x)   nroot(n, x)", "sqrt(" }, { "pow(x, y)   hypot(a, b)", "pow(" },
    { "abs   sign   floor   ceil   trunc   frac", "abs(" }, { "round(x)   round(x, digits)", "round(" },
    { "fact(n)   gamma(x)   or  n!", "fact(" }, { "ncr(n, r)   npr(n, r)", "ncr(" }, { "gcd(a, b, ...)   lcm(a, b, ...)", "gcd(" }, { "mod(a, b)   or  a mod b", "mod(" },
    { "min   max   mean   median   stdev   total", "mean(" }, { "deg(x)   rad(x)   convert angles", "deg(" },
    { "rand()   randint(a, b)", "randint(" }, { "fib(n)   isprime(n)", "fib(" },
    { "sum(f(x), a, b)   series, e.g. sum(x^2, 1, 10)", "sum(" }, { "prod(f(x), a, b)   product", "prod(" },
    { "int(f(x), a, b)   integral, e.g. int(sin(x), 0, pi)", "int(" }, { "deriv(f(x), x0)   derivative", "deriv(" },
    { "solve(f(x), guess)   root, e.g. solve(x^2-2, 1)", "solve(" },
    { "a and b   a or b   a xor b   not a   (bits)", " and " }, { "a shl n   a shr n   (bit shift)", " shl " },
    { "x%   percent: 200 + 10% = 220", "%" }, { "a = 5   store a number in a letter (a-z)", "a=" },
    { "0x1F   0b1011   0o17   other number bases", "0x" }, { "ans   the previous answer      mem   the memory", "ans" },
    { 0, 0 }
};

static const Item constItems[] =
{
    { "c   speed of light   299792458 m/s", "299792458" }, { "G   gravitation   6.6743e-11", "6.6743e-11" },
    { "h   Planck   6.62607015e-34", "6.62607015e-34" }, { "hbar   reduced Planck   1.054571817e-34", "1.054571817e-34" },
    { "k   Boltzmann   1.380649e-23", "1.380649e-23" }, { "NA   Avogadro   6.02214076e23", "6.02214076e23" },
    { "R   gas constant   8.314462618", "8.314462618" }, { "F   Faraday   96485.33212", "96485.33212" },
    { "qe   elementary charge   1.602176634e-19", "1.602176634e-19" }, { "me   electron mass   9.1093837015e-31", "9.1093837015e-31" },
    { "mp   proton mass   1.67262192369e-27", "1.67262192369e-27" }, { "mn   neutron mass   1.67492749804e-27", "1.67492749804e-27" },
    { "u   atomic mass unit   1.66053906660e-27", "1.6605390666e-27" }, { "g   standard gravity   9.80665", "9.80665" },
    { "eps0   permittivity   8.8541878128e-12", "8.8541878128e-12" }, { "mu0   permeability   1.25663706212e-6", "1.25663706212e-6" },
    { "sigma   Stefan-Boltzmann   5.670374419e-8", "5.670374419e-8" }, { "alpha   fine-structure   7.2973525693e-3", "7.2973525693e-3" },
    { "Ry   Rydberg   10973731.568160", "10973731.56816" }, { "a0   Bohr radius   5.29177210903e-11", "5.29177210903e-11" },
    { "AU   astronomical unit   149597870700 m", "149597870700" }, { "ly   light-year   9460730472580800 m", "9460730472580800" },
    { "Earth mass   5.9722e24 kg", "5.9722e24" }, { "Earth radius   6.371e6 m", "6.371e6" }, { "Sun mass   1.98847e30 kg", "1.98847e30" },
    { "phi   golden ratio   1.618033988749895", "phi" }, { 0, 0 }
};

/* ------------------------------------------------------------------ unit converter tables */
typedef struct { const char *name; double f; } Unit;
static const Unit U_LEN[]  = { {"mm", 0.001}, {"cm", 0.01}, {"m", 1}, {"km", 1000}, {"in", 0.0254}, {"ft", 0.3048}, {"yd", 0.9144}, {"mi", 1609.344}, {"nmi", 1852}, {0, 0} };
static const Unit U_MASS[] = { {"mg", 1e-6}, {"g", 0.001}, {"kg", 1}, {"t", 1000}, {"oz", 0.028349523125}, {"lb", 0.45359237}, {"st", 6.35029318}, {0, 0} };
static const Unit U_TEMP[] = { {"\260C", 1}, {"\260F", 1}, {"K", 1}, {0, 0} };
static const Unit U_TIME[] = { {"ms", 0.001}, {"s", 1}, {"min", 60}, {"h", 3600}, {"day", 86400}, {"week", 604800}, {"year", 31557600}, {0, 0} };
static const Unit U_AREA[] = { {"mm\262", 1e-6}, {"cm\262", 1e-4}, {"m\262", 1}, {"ha", 1e4}, {"km\262", 1e6}, {"in\262", 6.4516e-4}, {"ft\262", 0.09290304}, {"acre", 4046.8564224}, {"mi\262", 2589988.110336}, {0, 0} };
static const Unit U_VOL[]  = { {"mL", 0.001}, {"L", 1}, {"m\263", 1000}, {"tsp", 0.00492892159375}, {"tbsp", 0.01478676478125}, {"fl oz", 0.0295735295625}, {"cup", 0.2365882365}, {"pint", 0.473176473}, {"quart", 0.946352946}, {"gallon", 3.785411784}, {0, 0} };
static const Unit U_SPD[]  = { {"m/s", 1}, {"km/h", 0.27777777777777778}, {"mph", 0.44704}, {"knot", 0.51444444444444444}, {"ft/s", 0.3048}, {0, 0} };
static const Unit U_NRG[]  = { {"J", 1}, {"kJ", 1000}, {"cal", 4.184}, {"kcal", 4184}, {"Wh", 3600}, {"kWh", 3.6e6}, {"eV", 1.602176634e-19}, {"BTU", 1055.05585262}, {0, 0} };
static const Unit U_PRS[]  = { {"Pa", 1}, {"kPa", 1000}, {"bar", 1e5}, {"atm", 101325}, {"psi", 6894.757293168}, {"mmHg", 133.322387415}, {0, 0} };
static const Unit U_DATA[] = { {"bit", 0.125}, {"B", 1}, {"KB", 1000}, {"KiB", 1024}, {"MB", 1e6}, {"MiB", 1048576}, {"GB", 1e9}, {"GiB", 1073741824}, {"TB", 1e12}, {0, 0} };
static const Unit U_ANG[]  = { {"deg", 1}, {"rad", 57.295779513082321}, {"grad", 0.9}, {"turn", 360}, {"arcmin", 0.016666666666666666}, {"arcsec", 0.0002777777777777778}, {0, 0} };

typedef struct { const char *name; const Unit *u; } Cat;
#define NCAT 11
static const Cat cats[NCAT] =
{
    { "Length", U_LEN }, { "Mass", U_MASS }, { "Temperature", U_TEMP }, { "Time", U_TIME }, { "Area", U_AREA }, { "Volume", U_VOL },
    { "Speed", U_SPD }, { "Energy", U_NRG }, { "Pressure", U_PRS }, { "Data", U_DATA }, { "Angle", U_ANG }
};
static const char *catNames[NCAT + 1];
static const char *unitNames[NCAT][16];
static Object *cycFrom[NCAT], *cycTo[NCAT];

/* ------------------------------------------------------------------ busy pointer */
static void Busy(int on)
{
    if (!app) return;
    if (on && !gBusy) { set(app, MUIA_Application_Sleep, TRUE); gBusy = 1; }
    else if (!on && gBusy) { set(app, MUIA_Application_Sleep, FALSE); gBusy = 0; }
}

static ULONG NowTicks(void)
{
    struct DateStamp ds;
    DateStamp(&ds);
    return (ULONG)ds.ds_Days * 4320000UL + (ULONG)ds.ds_Minute * 3000UL + (ULONG)ds.ds_Tick;
}

static void Info(const char *s) { set(txtInfo, MUIA_Text_Contents, (IPTR)s); }

/* called by the engine every 1024 steps of a long calculation */
static int UiTick(void *u)
{
    ULONG t = NowTicks();
    (void)u;
    if (!gBusy && t - gT0 >= 8)                      /* more than 0.16 s: show the zZ pointer */
    {
        Info("Calculating...");
        Busy(1);
    }
    return (t - gT0 > 1500UL) ? 1 : 0;               /* give up after 30 seconds */
}

/* ------------------------------------------------------------------ small helpers */
static void FocusStr(void) { if (win && strExpr) set(win, MUIA_Window_ActiveObject, (IPTR)strExpr); }

static void FormatVal(double v, char *buf, int max)
{
    ce_format(v, fmtMode, decTab[decIdx], buf, max);
}

static void ShowMem(void)
{
    char b[80], t[100];
    if (!memUsed) { set(txtMem, MUIA_Text_Contents, (IPTR)""); return; }
    ce_format(C.mem, FMT_AUTO, 6, b, sizeof b);
    t[0] = 0; ce_cat(t, sizeof t, "Memory: "); ce_cat(t, sizeof t, b);
    set(txtMem, MUIA_Text_Contents, (IPTR)t);
}

/* mode 0: result will be kept (variables stay assigned), with the busy pointer
   mode 1: live preview - small step budget, variables restored, no busy pointer
   mode 2: like 0 but variables restored */
static int EvalNow(const char *t, double *v, int mode)
{
    double sv[26]; unsigned char ss[26]; int ok;
    memcpy(sv, C.var, sizeof sv); memcpy(ss, C.vset, sizeof ss);
    if (mode == 1) { C.tick = NULL; C.budget = 30000UL; }
    else { C.tick = UiTick; C.tickUser = NULL; C.budget = 0; gT0 = NowTicks(); }
    ok = ce_eval(&C, t, v);
    C.budget = 0; C.tick = NULL;
    if (mode != 1) Busy(0);
    if (mode != 0) { memcpy(C.var, sv, sizeof sv); memcpy(C.vset, ss, sizeof ss); }
    return ok;
}

static void ShowValue(double v)
{
    char b[96], inf[200];
    FormatVal(v, b, sizeof b);
    strcpy(lastRes, b);
    set(txtResult, MUIA_Text_Contents, (IPTR)b);
    ce_info(v, inf, sizeof inf);
    Info(inf);
}

static void Preview(void)
{
    const char *t = (const char *)XGET(strExpr, MUIA_String_Contents);
    double v;
    if (!t || !*t) { haveVal = 0; strcpy(lastRes, "0"); set(txtResult, MUIA_Text_Contents, (IPTR)"0"); Info(""); return; }
    if (EvalNow(t, &v, 1)) { lastVal = v; haveVal = 1; ShowValue(v); }
    else if (C.stopped == 2) { haveVal = 0; set(txtResult, MUIA_Text_Contents, (IPTR)"..."); Info("Press = (or Return) to calculate"); }
    else { haveVal = 0; set(txtResult, MUIA_Text_Contents, (IPTR)""); Info(""); }
}

static void AddHistory(const char *expr, const char *res)
{
    char line[MAXEXPR + 80];
    int i;
    if (nHist == HMAX)
    {
        nHist--;
        DoMethod(lstHist, MUIM_List_Remove, MUIV_List_Remove_Last);
    }
    for (i = nHist; i > 0; i--) { memcpy(hExpr[i], hExpr[i - 1], sizeof hExpr[0]); memcpy(hRes[i], hRes[i - 1], sizeof hRes[0]); }
    strncpy(hExpr[0], expr, MAXEXPR); hExpr[0][MAXEXPR] = 0;
    { char *q; for (q = hExpr[0]; *q; q++) if (*q == '\t' || *q == '\n' || *q == '\r') *q = ' '; }
    strncpy(hRes[0], res, 47); hRes[0][47] = 0;
    nHist++;
    line[0] = 0;
    ce_cat(line, sizeof line, expr); ce_cat(line, sizeof line, "  =  "); ce_cat(line, sizeof line, res);
    DoMethod(lstHist, MUIM_List_InsertSingle, (IPTR)line, MUIV_List_Insert_Top);
}

static void Commit(void)
{
    const char *t = (const char *)XGET(strExpr, MUIA_String_Contents);
    double v;
    if (!t || !*t) return;
    strncpy(commitText, t, sizeof commitText - 1); commitText[sizeof commitText - 1] = 0;
    if (EvalNow(commitText, &v, 0))
    {
        char b[96];
        C.ans = v; C.hasAns = 1; lastVal = v; haveVal = 1;
        ShowValue(v);
        FormatVal(v, b, sizeof b);
        AddHistory(commitText, b);
        justEval = 1;
    }
    else
    {
        haveVal = 0; justEval = 0;
        set(txtResult, MUIA_Text_Contents, (IPTR)"Error");
        Info(C.err);
        if (C.errpos >= 0) set(strExpr, MUIA_String_BufferPos, (IPTR)C.errpos);
        FocusStr();
    }
}

static void InsertText(const char *t)
{
    char cur[CE_BUF], nb[CE_BUF];
    const char *c = (const char *)XGET(strExpr, MUIA_String_Contents);
    long pos, len, tl = (long)strlen(t);
    if (!c) c = "";
    if (justEval && strcmp(c, commitText) == 0)
    {
        justEval = 0;
        if (strchr("+-*/^%!", t[0]) && t[0]) { strcpy(cur, "ans"); pos = 3; }
        else { cur[0] = 0; pos = 0; }
    }
    else
    {
        justEval = 0;
        strncpy(cur, c, sizeof cur - 1); cur[sizeof cur - 1] = 0;
        pos = (long)XGET(strExpr, MUIA_String_BufferPos);
    }
    len = (long)strlen(cur);
    if (pos < 0 || pos > len) pos = len;
    if (len + tl >= MAXEXPR) { Info("The expression is too long"); return; }
    memcpy(nb, cur, (size_t)pos); memcpy(nb + pos, t, (size_t)tl); strcpy(nb + pos + tl, cur + pos);
    set(strExpr, MUIA_String_Contents, (IPTR)nb);
    set(strExpr, MUIA_String_BufferPos, (IPTR)(pos + tl));
    FocusStr();
}

static void ClearAll(void)
{
    justEval = 0; commitText[0] = 0;
    set(strExpr, MUIA_String_Contents, (IPTR)"");
    FocusStr();
}

static void Backspace(void)
{
    char nb[CE_BUF];
    const char *c = (const char *)XGET(strExpr, MUIA_String_Contents);
    long pos, len, del = 1;
    if (!c) return;
    if (justEval && strcmp(c, commitText) == 0) { ClearAll(); return; }
    pos = (long)XGET(strExpr, MUIA_String_BufferPos);
    len = (long)strlen(c);
    if (pos > len) pos = len;
    if (pos <= 0) { FocusStr(); return; }
    if (c[pos - 1] == '(')
    {
        long k = pos - 1;
        while (k > 0 && ce_isalp((unsigned char)c[k - 1])) k--;
        if (pos - 1 - k >= 2) del = pos - k;           /* remove a whole "sin(" */
    }
    memcpy(nb, c, (size_t)(pos - del)); strcpy(nb + pos - del, c + pos);
    set(strExpr, MUIA_String_Contents, (IPTR)nb);
    set(strExpr, MUIA_String_BufferPos, (IPTR)(pos - del));
    FocusStr();
}

static int IsPlainNumber(const char *s)
{
    int any = 0;
    if (*s == '-') s++;
    for (; *s; s++) { if (ce_isdig((unsigned char)*s) || *s == '.') any = 1; else return 0; }
    return any;
}

static void Negate(void)
{
    char nb[CE_BUF], inner[CE_BUF];
    const char *c = (const char *)XGET(strExpr, MUIA_String_Contents);
    size_t len;
    if (!c || !*c) { InsertText("-"); return; }
    justEval = 0;
    len = strlen(c);
    if (len + 4 >= MAXEXPR) { Info("The expression is too long"); return; }
    if (IsPlainNumber(c))
    {
        if (c[0] == '-') strcpy(nb, c + 1); else { nb[0] = '-'; strcpy(nb + 1, c); }
    }
    else
    {
        int wrapped = 0;
        if (len > 3 && c[0] == '-' && c[1] == '(' && c[len - 1] == ')')
        {
            size_t i; int depth = 0; wrapped = 1;
            for (i = 1; i < len; i++)
            {
                if (c[i] == '(') depth++;
                else if (c[i] == ')') { depth--; if (depth == 0 && i != len - 1) { wrapped = 0; break; } }
            }
        }
        if (wrapped) { memcpy(inner, c + 2, len - 3); inner[len - 3] = 0; strcpy(nb, inner); }
        else { strcpy(nb, "-("); strcat(nb, c); strcat(nb, ")"); }
    }
    set(strExpr, MUIA_String_Contents, (IPTR)nb);
    set(strExpr, MUIA_String_BufferPos, (IPTR)strlen(nb));
    FocusStr();
}

static void MemOp(int act)
{
    double v = 0;
    if (act == A_MR) { InsertText("mem"); return; }
    if (act == A_MC) { C.mem = 0; memUsed = 0; ShowMem(); FocusStr(); return; }
    {
        const char *t = (const char *)XGET(strExpr, MUIA_String_Contents);
        if (t && *t) { if (!EvalNow(t, &v, 2)) { Info(C.err); FocusStr(); return; } }
        else if (haveVal) v = lastVal;
    }
    if (act == A_MS) C.mem = v; else if (act == A_MP) C.mem += v; else C.mem -= v;
    memUsed = 1; ShowMem(); FocusStr();
}

static void HandleKey(const Key *k)
{
    switch (k->act)
    {
    case A_INS:   InsertText(k->ins); break;
    case A_CLEAR: ClearAll(); break;
    case A_BKSP:  Backspace(); break;
    case A_EQ:    Commit(); break;
    case A_NEG:   Negate(); break;
    default:      MemOp(k->act); break;
    }
}

/* ------------------------------------------------------------------ clipboard (clipboard.device, FTXT) */
static int ClipPut(const char *text)
{
    struct MsgPort *mp = CreateMsgPort();
    struct IOClipReq *io;
    int ok = 0;
    ULONG len = (ULONG)strlen(text), padded = len + (len & 1), total = 20 + padded;
    UBYTE *buf;
    if (!mp) return 0;
    io = (struct IOClipReq *)CreateIORequest(mp, sizeof(struct IOClipReq));
    if (!io) { DeleteMsgPort(mp); return 0; }
    if (OpenDevice((STRPTR)"clipboard.device", 0, (struct IORequest *)io, 0) == 0)
    {
        buf = (UBYTE *)AllocVec(total, MEMF_ANY | MEMF_CLEAR);
        if (buf)
        {
            ULONG form = total - 8;
            memcpy(buf, "FORM", 4);
            buf[4] = form >> 24; buf[5] = form >> 16; buf[6] = form >> 8; buf[7] = form;
            memcpy(buf + 8, "FTXT", 4); memcpy(buf + 12, "CHRS", 4);
            buf[16] = len >> 24; buf[17] = len >> 16; buf[18] = len >> 8; buf[19] = len;
            memcpy(buf + 20, text, len);
            io->io_Data = (STRPTR)buf; io->io_Length = total; io->io_Offset = 0; io->io_ClipID = 0;
            io->io_Command = CMD_WRITE;
            DoIO((struct IORequest *)io);
            if (io->io_Error == 0)
            {
                io->io_Command = CMD_UPDATE;
                DoIO((struct IORequest *)io);
                ok = (io->io_Error == 0);
            }
            FreeVec(buf);
        }
        CloseDevice((struct IORequest *)io);
    }
    DeleteIORequest((struct IORequest *)io);
    DeleteMsgPort(mp);
    return ok;
}

/* reads the clipboard text into out (NUL terminated); returns length or -1 */
static int ClipGet(char *out, int max)
{
    struct MsgPort *mp = CreateMsgPort();
    struct IOClipReq *io;
    int result = -1;
    UBYTE *buf; ULONG cap = 8192, pos = 0;
    if (!mp) return -1;
    io = (struct IOClipReq *)CreateIORequest(mp, sizeof(struct IOClipReq));
    if (!io) { DeleteMsgPort(mp); return -1; }
    if (OpenDevice((STRPTR)"clipboard.device", 0, (struct IORequest *)io, 0) == 0)
    {
        buf = (UBYTE *)AllocVec(cap, MEMF_ANY | MEMF_CLEAR);
        if (buf)
        {
            UBYTE scratch[256];
            io->io_ClipID = 0; io->io_Offset = 0;
            for (;;)
            {
                io->io_Command = CMD_READ;
                if (pos < cap) { io->io_Data = (STRPTR)(buf + pos); io->io_Length = cap - pos; }
                else { io->io_Data = (STRPTR)scratch; io->io_Length = sizeof scratch; }
                DoIO((struct IORequest *)io);
                if (io->io_Error || io->io_Actual == 0) break;
                if (pos < cap) pos += io->io_Actual;
            }
            if (io->io_Error == 0)
            {
                result = 0; out[0] = 0;
                if (pos >= 12 && !memcmp(buf, "FORM", 4) && !memcmp(buf + 8, "FTXT", 4))
                {
                    ULONG p = 12;
                    while (p + 8 <= pos)
                    {
                        ULONG sz = ((ULONG)buf[p + 4] << 24) | ((ULONG)buf[p + 5] << 16) | ((ULONG)buf[p + 6] << 8) | buf[p + 7];
                        if (!memcmp(buf + p, "CHRS", 4))
                        {
                            ULONG n = sz; ULONG i;
                            if (p + 8 + n > pos) n = pos - p - 8;
                            if (n > (ULONG)(max - 1)) n = (ULONG)(max - 1);
                            for (i = 0; i < n; i++) out[i] = (char)buf[p + 8 + i];
                            out[n] = 0; result = (int)n;
                            break;
                        }
                        p += 8 + sz + (sz & 1);
                    }
                }
            }
            FreeVec(buf);
        }
        CloseDevice((struct IORequest *)io);
    }
    DeleteIORequest((struct IORequest *)io);
    DeleteMsgPort(mp);
    return result;
}

/* ------------------------------------------------------------------ settings + history on disk */
static void MkDrawer(const char *p)
{
    BPTR l = Lock((STRPTR)p, SHARED_LOCK);
    if (l) { UnLock(l); return; }
    l = CreateDir((STRPTR)p);
    if (l) UnLock(l);
}

static void LoadPrefs(void)
{
    FILE *f = fopen("ENVARC:SanpOS/Calculator.prefs", "r");
    char line[96]; int v;
    C.angle = ANG_DEG; fmtMode = 0; decIdx = 3;
    if (!f) return;
    while (fgets(line, sizeof line, f))
    {
        if (sscanf(line, "angle=%d", &v) == 1 && v >= 0 && v <= 2) C.angle = v;
        else if (sscanf(line, "format=%d", &v) == 1 && v >= 0 && v <= 3) fmtMode = v;
        else if (sscanf(line, "digits=%d", &v) == 1 && v >= 0 && v <= 6) decIdx = v;
    }
    fclose(f);
}

static void SavePrefsAndHistory(void)
{
    FILE *f; int i;
    Busy(1);
    MkDrawer("ENVARC:SanpOS");
    f = fopen("ENVARC:SanpOS/Calculator.prefs", "w");
    if (f) { fprintf(f, "angle=%d\nformat=%d\ndigits=%d\n", C.angle, fmtMode, decIdx); fclose(f); }
    f = fopen("ENVARC:SanpOS/Calculator.history", "w");
    if (f)
    {
        for (i = 0; i < nHist; i++) fprintf(f, "%s\t%s\n", hRes[i], hExpr[i]);
        fclose(f);
    }
    Busy(0);
}

static void LoadHistory(void)
{
    FILE *f = fopen("ENVARC:SanpOS/Calculator.history", "r");
    char line[MAXEXPR + 80];
    if (!f) return;
    Busy(1);
    set(lstHist, MUIA_List_Quiet, TRUE);
    while (nHist < HMAX && fgets(line, sizeof line, f))
    {
        char *tab = strchr(line, '\t'), *nl;
        char disp[MAXEXPR + 80];
        if (!tab) continue;
        *tab = 0;
        nl = strchr(tab + 1, '\n'); if (nl) *nl = 0;
        if (!tab[1] || !line[0]) continue;
        strncpy(hRes[nHist], line, 47); hRes[nHist][47] = 0;
        strncpy(hExpr[nHist], tab + 1, MAXEXPR); hExpr[nHist][MAXEXPR] = 0;
        disp[0] = 0; ce_cat(disp, sizeof disp, hExpr[nHist]); ce_cat(disp, sizeof disp, "  =  "); ce_cat(disp, sizeof disp, hRes[nHist]);
        DoMethod(lstHist, MUIM_List_InsertSingle, (IPTR)disp, MUIV_List_Insert_Bottom);
        nHist++;
    }
    set(lstHist, MUIA_List_Quiet, FALSE);
    fclose(f);
    Busy(0);
}

/* ------------------------------------------------------------------ unit conversion */
static double TempToK(int u, double v) { return u == 0 ? v + 273.15 : u == 1 ? (v - 32.0) * 5.0 / 9.0 + 273.15 : v; }
static double TempFromK(int u, double k) { return u == 0 ? k - 273.15 : u == 1 ? (k - 273.15) * 9.0 / 5.0 + 32.0 : k; }

static void DoConvert(void)
{
    int cat = (int)XGET(cycCat, MUIA_Cycle_Active), a, b;
    const char *vt = (const char *)XGET(strConv, MUIA_String_Contents);
    double v, res; char num[96], out[160];
    convHave = 0;
    if (cat < 0 || cat >= NCAT) return;
    a = (int)XGET(cycFrom[cat], MUIA_Cycle_Active); b = (int)XGET(cycTo[cat], MUIA_Cycle_Active);
    if (!vt || !*vt) { set(txtConvRes, MUIA_Text_Contents, (IPTR)""); return; }
    if (!EvalNow(vt, &v, 1)) { set(txtConvRes, MUIA_Text_Contents, (IPTR)"?"); return; }
    if (cat == 2) res = TempFromK(b, TempToK(a, v));
    else res = v * cats[cat].u[a].f / cats[cat].u[b].f;
    ce_format(res, FMT_AUTO, 6, num, sizeof num);
    strncpy(convText, num, sizeof convText - 1); convText[sizeof convText - 1] = 0;
    out[0] = 0;
    ce_cat(out, sizeof out, num); ce_cat(out, sizeof out, " "); ce_cat(out, sizeof out, cats[cat].u[b].name);
    set(txtConvRes, MUIA_Text_Contents, (IPTR)out);
    convHave = 1;
}

/* ------------------------------------------------------------------ the button class: text and/or a drawn icon, Zune pens */
#define KA_Label (TAG_USER | 0x5A0001)
#define KA_Icon  (TAG_USER | 0x5A0002)
#define KA_Kind  (TAG_USER | 0x5A0003)

struct KeyData { char label[28]; int icon, kind; };

static void Ln(struct RastPort *rp, int x1, int y1, int x2, int y2, int thick)
{
    Move(rp, x1, y1); Draw(rp, x2, y2);
    if (thick) { Move(rp, x1 + 1, y1); Draw(rp, x2 + 1, y2); if (x1 == x2) { Move(rp, x1, y1); Draw(rp, x2, y2); } else { Move(rp, x1, y1 + 1); Draw(rp, x2, y2 + 1); } }
}
static void Box(struct RastPort *rp, int x1, int y1, int x2, int y2, int thick)
{
    Ln(rp, x1, y1, x2, y1, thick); Ln(rp, x2, y1, x2, y2, thick); Ln(rp, x2, y2, x1, y2, thick); Ln(rp, x1, y2, x1, y1, thick);
}

/* draws icon 'id' inside an s*s square at (x,y), 16-unit grid, in pen 'pen' */
static void DrawIcon(struct RastPort *rp, int id, int x, int y, int s, UWORD pen)
{
#define PX(n) (x + (s * (n)) / 16)
#define PY(n) (y + (s * (n)) / 16)
    int th = s >= 14;
    SetAPen(rp, pen);
    switch (id)
    {
    case IC_COPY:
        Box(rp, PX(5), PY(1), PX(14), PY(11), th); Box(rp, PX(2), PY(5), PX(11), PY(15), th);
        break;
    case IC_PASTE:
        Box(rp, PX(2), PY(3), PX(14), PY(15), th); RectFill(rp, PX(5), PY(1), PX(11), PY(5));
        Ln(rp, PX(5), PY(8), PX(11), PY(8), th); Ln(rp, PX(5), PY(11), PX(11), PY(11), th);
        break;
    case IC_TRASH:
        Ln(rp, PX(2), PY(4), PX(14), PY(4), th); Box(rp, PX(6), PY(1), PX(10), PY(4), 0);
        Ln(rp, PX(3), PY(4), PX(4), PY(15), th); Ln(rp, PX(4), PY(15), PX(12), PY(15), th); Ln(rp, PX(12), PY(15), PX(13), PY(4), th);
        Ln(rp, PX(6), PY(6), PX(6), PY(13), 0); Ln(rp, PX(8), PY(6), PX(8), PY(13), 0); Ln(rp, PX(10), PY(6), PX(10), PY(13), 0);
        break;
    case IC_BKSP:
        Ln(rp, PX(1), PY(8), PX(5), PY(3), th); Ln(rp, PX(5), PY(3), PX(15), PY(3), th); Ln(rp, PX(15), PY(3), PX(15), PY(13), th);
        Ln(rp, PX(15), PY(13), PX(5), PY(13), th); Ln(rp, PX(5), PY(13), PX(1), PY(8), th);
        Ln(rp, PX(7), PY(6), PX(12), PY(10), th); Ln(rp, PX(12), PY(6), PX(7), PY(10), th);
        break;
    case IC_USE:
        Ln(rp, PX(8), PY(1), PX(8), PY(10), th); Ln(rp, PX(4), PY(6), PX(8), PY(10), th); Ln(rp, PX(12), PY(6), PX(8), PY(10), th);
        Ln(rp, PX(2), PY(14), PX(14), PY(14), th); Ln(rp, PX(2), PY(11), PX(2), PY(14), th); Ln(rp, PX(14), PY(11), PX(14), PY(14), th);
        break;
    case IC_SWAP:
        Ln(rp, PX(5), PY(14), PX(5), PY(2), th); Ln(rp, PX(2), PY(5), PX(5), PY(2), th); Ln(rp, PX(8), PY(5), PX(5), PY(2), th);
        Ln(rp, PX(11), PY(2), PX(11), PY(14), th); Ln(rp, PX(8), PY(11), PX(11), PY(14), th); Ln(rp, PX(14), PY(11), PX(11), PY(14), th);
        break;
    case IC_CLOCK:
        DrawEllipse(rp, PX(8), PY(8), s / 2 - 1, s / 2 - 1);
        Ln(rp, PX(8), PY(8), PX(8), PY(4), th); Ln(rp, PX(8), PY(8), PX(11), PY(10), th);
        break;
    default: break;
    }
#undef PX
#undef PY
}

static void KeyPaint(Object *obj, struct KeyData *d)
{
    struct RastPort *rp = _rp(obj);
    struct TextFont *f = _font(obj);
    int sel, th, tw = 0, iw = 0, total, x, y, mw = _mwidth(obj), mh = _mheight(obj), len = (int)strlen(d->label);
    UWORD pen;
    if (!rp || !f || mw < 4 || mh < 4) return;
    sel = (muiAreaData(obj)->mad_Flags & MADF_SELECTED) ? 1 : 0;
    SetFont(rp, f); SetDrMd(rp, JAM1);
    pen = _pens(obj)[MPEN_TEXT];
    th = f->tf_YSize;
    if (len) tw = TextLength(rp, d->label, len);
    if (d->icon) { iw = th + 2; if (iw > mh - 4) iw = mh - 4; }
    total = tw + (iw ? iw + (tw ? 6 : 0) : 0);
    x = _mleft(obj) + (mw - total) / 2 + sel;
    if (iw)
    {
        DrawIcon(rp, d->icon, x, _mtop(obj) + (mh - iw) / 2 + sel, iw, pen);
        x += iw + (tw ? 6 : 0);
    }
    if (len)
    {
        y = _mtop(obj) + (mh - th) / 2 + f->tf_Baseline + sel;
        SetAPen(rp, pen);
        Move(rp, x, y); Text(rp, d->label, len);
        if (d->kind == KK_OP || d->kind == KK_EQ) { Move(rp, x + 1, y); Text(rp, d->label, len); }     /* operators are drawn bold */
    }
}

BOOPSI_DISPATCHER(IPTR, KeyDispatch, cl, obj, msg)
{
    struct KeyData *d;
    switch (msg->MethodID)
    {
    case OM_NEW:
    {
        struct opSet *ops = (struct opSet *)msg;
        obj = (Object *)DoSuperMethodA(cl, obj, msg);
        if (obj)
        {
            const char *lab = (const char *)GetTagData(KA_Label, (IPTR)"", ops->ops_AttrList);
            d = INST_DATA(cl, obj);
            memset(d, 0, sizeof *d);
            strncpy(d->label, lab ? lab : "", sizeof d->label - 1);
            d->icon = (int)GetTagData(KA_Icon, 0, ops->ops_AttrList);
            d->kind = (int)GetTagData(KA_Kind, 0, ops->ops_AttrList);
        }
        return (IPTR)obj;
    }
    case MUIM_AskMinMax:
    {
        struct MUIP_AskMinMax *m = (struct MUIP_AskMinMax *)msg;
        struct TextFont *f; struct RastPort tmp;
        int tw = 0, th = 8, w, h, len;
        DoSuperMethodA(cl, obj, msg);
        d = INST_DATA(cl, obj);
        f = _font(obj);
        len = (int)strlen(d->label);
        if (f)
        {
            th = f->tf_YSize;
            if (len) { InitRastPort(&tmp); SetFont(&tmp, f); tw = TextLength(&tmp, d->label, len); }
        }
        w = tw + (d->icon ? th + 2 + (tw ? 6 : 0) : 0) + 14;
        h = th + 10;
        m->MinMaxInfo->MinWidth += w; m->MinMaxInfo->DefWidth += w;
        m->MinMaxInfo->MinHeight += h; m->MinMaxInfo->DefHeight += h;
        if (d->kind == KK_TOOL) { m->MinMaxInfo->MaxWidth = m->MinMaxInfo->MinWidth + 24; m->MinMaxInfo->MaxHeight = m->MinMaxInfo->MinHeight + 6; }
        else { m->MinMaxInfo->MaxWidth = MUI_MAXMAX; m->MinMaxInfo->MaxHeight = MUI_MAXMAX; }
        return 0;
    }
    case MUIM_Draw:
    {
        struct MUIP_Draw *dm = (struct MUIP_Draw *)msg;
        IPTR r = DoSuperMethodA(cl, obj, msg);
        d = INST_DATA(cl, obj);
        if (dm->flags & (MADF_DRAWOBJECT | MADF_DRAWUPDATE)) KeyPaint(obj, d);
        return r;
    }
    }
    return DoSuperMethodA(cl, obj, msg);
}
BOOPSI_DISPATCHER_END

static Object *MkKey(const Key *k)
{
    return (Object *)NewObject(KeyClass->mcc_Class, NULL,
        KA_Label, (IPTR)k->label, KA_Icon, (IPTR)k->icon, KA_Kind, (IPTR)k->kind,
        MUIA_Frame, MUIV_Frame_Button, MUIA_Background, MUII_ButtonBack,
        MUIA_InputMode, MUIV_InputMode_RelVerify, MUIA_CycleChain, 0,
        MUIA_ShortHelp, (IPTR)k->help, TAG_DONE);
}

static Object *MkTool(const char *label, int icon, const char *help)
{
    return (Object *)NewObject(KeyClass->mcc_Class, NULL,
        KA_Label, (IPTR)label, KA_Icon, (IPTR)icon, KA_Kind, (IPTR)KK_TOOL,
        MUIA_Frame, MUIV_Frame_Button, MUIA_Background, MUII_ButtonBack,
        MUIA_InputMode, MUIV_InputMode_RelVerify, MUIA_CycleChain, 0,
        MUIA_ShortHelp, (IPTR)help, TAG_DONE);
}

static void ScreenSize(LONG *w, LONG *h)
{
    struct Screen *sc = LockPubScreen(NULL);
    *w = 1024; *h = 768;
    if (sc) { *w = sc->Width; *h = sc->Height; UnlockPubScreen(NULL, sc); }
}

static void About(void)
{
    struct EasyStruct es;
    es.es_StructSize = sizeof es; es.es_Flags = 0;
    es.es_Title = (UBYTE *)"About SanpOS Calculator";
    es.es_TextFormat = (UBYTE *)"SanpOS Calculator " VERSION "\n\nA scientific calculator for SanpOS.\n\n"
        "Type an expression and press Return, or use the keypad.\n"
        "Variables a-z, ans and mem, functions, sums, integrals,\n"
        "derivatives and equation solving are all built in.\n\n"
        "It follows your Zune colours (light and dark).";
    es.es_GadgetFormat = (UBYTE *)"OK";
    EasyRequest(NULL, &es, NULL);
}

/* ------------------------------------------------------------------ the program */
static IPTR RealMain(IPTR unused)
{
    Object *menu, *miCopy, *miPaste, *miClearH, *miClearV, *miAbout, *miQuit, *btnCopy, *btnPaste, *btnHUse, *btnHClear, *btnSwap, *btnUse;
    Object *sci, *num, *keypad, *display, *toolbar, *histTab, *mathTab, *constTab, *convTab, *lvHist, *lvFunc, *lvConst;
    Object *keyObj[NKEYS];
    LONG sw, sh, W, H;
    int i, run = 1;
    ULONG sigs = 0;
    (void)unused;

    SelfIcon_Ensure(icon_png, icon_png_len, icon_sel_png, icon_sel_png_len);
    ce_init(&C);
    LoadPrefs();
    for (i = 0; i < 30; i++) allKeys[i] = &sciKeys[i];
    for (i = 0; i < 24; i++) allKeys[30 + i] = &numKeys[i];
    for (i = 0; i < NCAT; i++)
    {
        int n = 0;
        catNames[i] = cats[i].name;
        while (cats[i].u[n].name && n < 15) { unitNames[i][n] = cats[i].u[n].name; n++; }
        unitNames[i][n] = NULL;
    }
    catNames[NCAT] = NULL;

    KeyClass = MUI_CreateCustomClass(NULL, MUIC_Area, NULL, sizeof(struct KeyData), (APTR)KeyDispatch);
    if (!KeyClass) { printf("SanpOS Calculator: cannot create the button class (is muimaster.library available?)\n"); return 20; }

    /* keypad */
    for (i = 0; i < NKEYS; i++) keyObj[i] = MkKey(allKeys[i]);
    sci = ColGroup(5), MUIA_Group_SameSize, TRUE, MUIA_Group_Spacing, 3, MUIA_HorizWeight, 125, Child, keyObj[0], End;
    num = ColGroup(4), MUIA_Group_SameSize, TRUE, MUIA_Group_Spacing, 3, MUIA_HorizWeight, 100, Child, keyObj[30], End;
    if (!sci || !num) { printf("SanpOS Calculator: out of memory\n"); return 20; }
    for (i = 1; i < 30; i++) DoMethod(sci, OM_ADDMEMBER, keyObj[i]);
    for (i = 1; i < 24; i++) DoMethod(num, OM_ADDMEMBER, keyObj[30 + i]);
    keypad = HGroup, MUIA_Group_HorizSpacing, 8, Child, sci, Child, num, End;

    /* display */
    strExpr = StringObject, StringFrame, MUIA_Font, MUIV_Font_Big, MUIA_String_MaxLen, MAXEXPR, MUIA_String_Contents, (IPTR)"", MUIA_CycleChain, 1, End;
    txtResult = TextObject, TextFrame, MUIA_Background, MUII_TextBack, MUIA_Font, MUIV_Font_Big, MUIA_Text_PreParse, (IPTR)"\33r",
        MUIA_Text_SetMin, FALSE, MUIA_Text_SetMax, FALSE, MUIA_Text_Contents, (IPTR)"0", End;
    txtInfo = TextObject, MUIA_Text_PreParse, (IPTR)"\33r", MUIA_Text_SetMin, FALSE, MUIA_Text_SetMax, FALSE, MUIA_Text_Contents, (IPTR)"", End;
    display = VGroup, GroupFrame, MUIA_Group_Spacing, 2, Child, strExpr, Child, txtResult, Child, txtInfo, End;

    /* toolbar */
    btnCopy = MkTool("Copy", IC_COPY, "Copy the result to the clipboard");
    btnPaste = MkTool("Paste", IC_PASTE, "Insert the clipboard text");
    txtMem = TextObject, MUIA_Text_SetMin, FALSE, MUIA_Text_SetMax, FALSE, MUIA_Text_PreParse, (IPTR)"\33c", MUIA_Text_Contents, (IPTR)"", End;
    cycAngle = CycleObject, MUIA_Font, MUIV_Font_Button, MUIA_Cycle_Entries, (IPTR)ANGLES, MUIA_Cycle_Active, C.angle, End;
    cycFmt = CycleObject, MUIA_Font, MUIV_Font_Button, MUIA_Cycle_Entries, (IPTR)FMTS, MUIA_Cycle_Active, fmtMode, End;
    cycDec = CycleObject, MUIA_Font, MUIV_Font_Button, MUIA_Cycle_Entries, (IPTR)DECS, MUIA_Cycle_Active, decIdx, End;
    toolbar = HGroup,
        Child, btnCopy, Child, btnPaste, Child, txtMem,
        Child, Label("Angle"), Child, cycAngle,
        Child, Label("Format"), Child, cycFmt,
        Child, Label("Digits"), Child, cycDec,
    End;

    /* right panel: history, math reference, constants, unit converter */
    lstHist = ListObject, InputListFrame, MUIA_List_ConstructHook, MUIV_List_ConstructHook_String, MUIA_List_DestructHook, MUIV_List_DestructHook_String, End;
    lvHist = ListviewObject, MUIA_Listview_List, lstHist, End;
    btnHUse = MkTool("Use", IC_USE, "Put the selected calculation back into the expression");
    btnHClear = MkTool("Clear", IC_TRASH, "Delete the whole history");
    histTab = VGroup,
        Child, lvHist,
        Child, LLabel("Double-click a calculation to use it again"),
        Child, HGroup, Child, btnHUse, Child, btnHClear, Child, HSpace(0), End,
    End;

    lstFunc = ListObject, InputListFrame, MUIA_List_ConstructHook, MUIV_List_ConstructHook_String, MUIA_List_DestructHook, MUIV_List_DestructHook_String, End;
    lvFunc = ListviewObject, MUIA_Listview_List, lstFunc, End;
    mathTab = VGroup, Child, lvFunc, Child, LLabel("Double-click to insert"), End;

    lstConst = ListObject, InputListFrame, MUIA_List_ConstructHook, MUIV_List_ConstructHook_String, MUIA_List_DestructHook, MUIV_List_DestructHook_String, End;
    lvConst = ListviewObject, MUIA_Listview_List, lstConst, End;
    constTab = VGroup, Child, lvConst, Child, LLabel("Double-click to insert the value"), End;

    cycCat = CycleObject, MUIA_Font, MUIV_Font_Button, MUIA_Cycle_Entries, (IPTR)catNames, End;
    strConv = StringObject, StringFrame, MUIA_String_MaxLen, 60, MUIA_String_Contents, (IPTR)"1", End;
    txtConvRes = TextObject, TextFrame, MUIA_Background, MUII_TextBack, MUIA_Font, MUIV_Font_Big, MUIA_Text_PreParse, (IPTR)"\33c",
        MUIA_Text_SetMin, FALSE, MUIA_Text_SetMax, FALSE, MUIA_Text_Contents, (IPTR)"", End;
    for (i = 0; i < NCAT; i++)
    {
        cycFrom[i] = CycleObject, MUIA_Font, MUIV_Font_Button, MUIA_Cycle_Entries, (IPTR)unitNames[i], MUIA_Cycle_Active, 0, End;
        cycTo[i] = CycleObject, MUIA_Font, MUIV_Font_Button, MUIA_Cycle_Entries, (IPTR)unitNames[i], MUIA_Cycle_Active, 1, End;
    }
    pgConv = PageGroup,
        Child, ColGroup(2), Child, Label("From"), Child, cycFrom[0], Child, Label("To"), Child, cycTo[0], End,
    End;
    for (i = 1; i < NCAT; i++)
    {
        Object *pg = ColGroup(2), Child, Label("From"), Child, cycFrom[i], Child, Label("To"), Child, cycTo[i], End;
        if (pg) DoMethod(pgConv, OM_ADDMEMBER, pg);
    }
    btnSwap = MkTool("Swap", IC_SWAP, "Swap the two units");
    btnUse = MkTool("Use", IC_USE, "Insert the converted number into the expression");
    convTab = VGroup,
        Child, HGroup, Child, Label("Type"), Child, cycCat, End,
        Child, HGroup, Child, Label("Value"), Child, strConv, End,
        Child, pgConv,
        Child, txtConvRes,
        Child, HGroup, Child, btnSwap, Child, btnUse, Child, HSpace(0), End,
        Child, VSpace(0),
    End;

    tabs = RegisterGroup(TABS), MUIA_HorizWeight, 70, Child, histTab, Child, mathTab, Child, constTab, Child, convTab, End;

    /* menus */
    miCopy = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Copy result", MUIA_Menuitem_Shortcut, (IPTR)"C", End;
    miPaste = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Paste", MUIA_Menuitem_Shortcut, (IPTR)"V", End;
    miClearH = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Clear history", End;
    miClearV = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Clear variables", End;
    miAbout = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"About...", End;
    miQuit = MenuitemObject, MUIA_Menuitem_Title, (IPTR)"Quit", MUIA_Menuitem_Shortcut, (IPTR)"Q", End;
    menu = MenustripObject,
        Child, MenuObjectT("Project"),
            Child, miCopy, Child, miPaste,
            Child, MenuitemObject, MUIA_Menuitem_Title, (IPTR)NM_BARLABEL, End,
            Child, miClearH, Child, miClearV,
            Child, MenuitemObject, MUIA_Menuitem_Title, (IPTR)NM_BARLABEL, End,
            Child, miAbout,
            Child, MenuitemObject, MUIA_Menuitem_Title, (IPTR)NM_BARLABEL, End,
            Child, miQuit,
        End,
    End;

    ScreenSize(&sw, &sh);
    W = sw * 62 / 100; if (W < 640) W = 640; if (W > 940) W = 940; if (W > sw - 16) W = sw - 16;
    H = sh * 70 / 100; if (H < 470) H = 470; if (H > 660) H = 660; if (H > sh - 48) H = sh - 48;

    win = WindowObject,
        MUIA_Window_Title, (IPTR)"SanpOS Calculator",
        MUIA_Window_Menustrip, menu,
        MUIA_Window_Width, W,
        MUIA_Window_Height, H,
        WindowContents, VGroup,
            Child, toolbar,
            Child, display,
            Child, HGroup, MUIA_Group_HorizSpacing, 8, Child, keypad, Child, tabs, End,
        End,
    End;

    app = ApplicationObject,
        MUIA_Application_Title, (IPTR)"SanpOS Calculator",
        MUIA_Application_Version, (IPTR)"$VER: SanpOS Calculator " VERSION " (12.11.2026)",
        MUIA_Application_Description, (IPTR)"Scientific calculator",
        MUIA_Application_Base, (IPTR)"SANPOSCALC",
        SubWindow, win,
    End;
    if (!app) { printf("SanpOS Calculator: cannot create the application\n"); MUI_DeleteCustomClass(KeyClass); return 20; }

    /* fill the lists */
    for (i = 0; mathItems[i].show; i++) DoMethod(lstFunc, MUIM_List_InsertSingle, (IPTR)mathItems[i].show, MUIV_List_Insert_Bottom);
    for (i = 0; constItems[i].show; i++) DoMethod(lstConst, MUIM_List_InsertSingle, (IPTR)constItems[i].show, MUIV_List_Insert_Bottom);

    /* notifications */
    for (i = 0; i < NKEYS; i++) DoMethod(keyObj[i], MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, KEYBASE + i);
    DoMethod(win, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    DoMethod(strExpr, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, CID_EVAL);
    DoMethod(strExpr, MUIM_Notify, MUIA_String_Contents, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, CID_PREVIEW);
    DoMethod(cycAngle, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, CID_ANGLE);
    DoMethod(cycFmt, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, CID_FMT);
    DoMethod(cycDec, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, CID_DEC);
    DoMethod(btnCopy, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, CID_COPY);
    DoMethod(btnPaste, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, CID_PASTE);
    DoMethod(btnHClear, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, CID_CLEARH);
    DoMethod(btnHUse, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, CID_HUSE);
    DoMethod(btnSwap, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, CID_SWAP);
    DoMethod(btnUse, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, CID_USE);
    DoMethod(lstHist, MUIM_Notify, MUIA_Listview_DoubleClick, TRUE, app, 2, MUIM_Application_ReturnID, CID_HDBL);
    DoMethod(lstFunc, MUIM_Notify, MUIA_Listview_DoubleClick, TRUE, app, 2, MUIM_Application_ReturnID, CID_FDBL);
    DoMethod(lstConst, MUIM_Notify, MUIA_Listview_DoubleClick, TRUE, app, 2, MUIM_Application_ReturnID, CID_CDBL);
    DoMethod(cycCat, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, CID_CAT);
    DoMethod(strConv, MUIM_Notify, MUIA_String_Contents, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, CID_CONV);
    for (i = 0; i < NCAT; i++)
    {
        DoMethod(cycFrom[i], MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, CID_CONV);
        DoMethod(cycTo[i], MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, CID_CONV);
    }
    DoMethod(miCopy, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, CID_COPY);
    DoMethod(miPaste, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, CID_PASTE);
    DoMethod(miClearH, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, CID_CLEARH);
    DoMethod(miClearV, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, CID_CLEARV);
    DoMethod(miAbout, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, CID_ABOUT);
    DoMethod(miQuit, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);

    set(win, MUIA_Window_Open, TRUE);
    FocusStr();
    LoadHistory();
    DoConvert();

    while (run)
    {
        ULONG id = DoMethod(app, MUIM_Application_NewInput, &sigs);

        if (id >= KEYBASE && id < (ULONG)(KEYBASE + NKEYS)) HandleKey(allKeys[id - KEYBASE]);
        else switch (id)
        {
        case MUIV_Application_ReturnID_Quit: run = 0; break;
        case CID_EVAL:    Commit(); break;
        case CID_PREVIEW: Preview(); break;
        case CID_ANGLE:   C.angle = (int)XGET(cycAngle, MUIA_Cycle_Active); Preview(); DoConvert(); break;
        case CID_FMT:     fmtMode = (int)XGET(cycFmt, MUIA_Cycle_Active); Preview(); break;
        case CID_DEC:     decIdx = (int)XGET(cycDec, MUIA_Cycle_Active); if (decIdx < 0 || decIdx > 6) decIdx = 3; Preview(); break;
        case CID_COPY:
            if (lastRes[0])
            {
                Busy(1);
                Info(ClipPut(lastRes) ? "Result copied to the clipboard" : "Could not reach the clipboard");
                Busy(0);
            }
            FocusStr();
            break;
        case CID_PASTE:
        {
            char tb[MAXEXPR + 8]; int n, j;
            Busy(1);
            n = ClipGet(tb, (int)sizeof tb);
            Busy(0);
            if (n > 0)
            {
                for (j = 0; tb[j]; j++) if (tb[j] == '\n' || tb[j] == '\r') { tb[j] = 0; break; }
                if (tb[0]) InsertText(tb); else Info("The clipboard has no text");
            }
            else Info("The clipboard has no text");
            FocusStr();
            break;
        }
        case CID_CLEARH:
            nHist = 0;
            DoMethod(lstHist, MUIM_List_Clear);
            FocusStr();
            break;
        case CID_CLEARV:
            memset(C.vset, 0, sizeof C.vset); memset(C.var, 0, sizeof C.var);
            C.mem = 0; memUsed = 0; ShowMem();
            Info("Variables and memory cleared");
            Preview(); FocusStr();
            break;
        case CID_ABOUT: About(); FocusStr(); break;
        case CID_HDBL: case CID_HUSE:
        {
            LONG a = (LONG)XGET(lstHist, MUIA_List_Active);
            if (a >= 0 && a < nHist)
            {
                justEval = 0;
                set(strExpr, MUIA_String_Contents, (IPTR)hExpr[a]);
                set(strExpr, MUIA_String_BufferPos, (IPTR)strlen(hExpr[a]));
                FocusStr();
            }
            break;
        }
        case CID_FDBL:
        {
            LONG a = (LONG)XGET(lstFunc, MUIA_List_Active);
            int n = 0; while (mathItems[n].show) n++;
            if (a >= 0 && a < n) InsertText(mathItems[a].ins);
            break;
        }
        case CID_CDBL:
        {
            LONG a = (LONG)XGET(lstConst, MUIA_List_Active);
            int n = 0; while (constItems[n].show) n++;
            if (a >= 0 && a < n) InsertText(constItems[a].ins);
            break;
        }
        case CID_CAT:
            set(pgConv, MUIA_Group_ActivePage, XGET(cycCat, MUIA_Cycle_Active));
            DoConvert();
            break;
        case CID_CONV: DoConvert(); break;
        case CID_SWAP:
        {
            int cat = (int)XGET(cycCat, MUIA_Cycle_Active);
            if (cat >= 0 && cat < NCAT)
            {
                IPTR a = XGET(cycFrom[cat], MUIA_Cycle_Active), b = XGET(cycTo[cat], MUIA_Cycle_Active);
                set(cycFrom[cat], MUIA_Cycle_Active, b); set(cycTo[cat], MUIA_Cycle_Active, a);
            }
            break;
        }
        case CID_USE:
            if (convHave) { set(win, MUIA_Window_ActiveObject, (IPTR)strExpr); InsertText(convText); }
            break;
        default: break;
        }
        if (run && sigs)
        {
            sigs = Wait(sigs | SIGBREAKF_CTRL_C);
            if (sigs & SIGBREAKF_CTRL_C) break;
        }
    }

    SavePrefsAndHistory();
    set(win, MUIA_Window_Open, FALSE);
    MUI_DisposeObject(app);
    MUI_DeleteCustomClass(KeyClass);
    return 0;
}

/* AROS starts Workbench programs with a small stack: run the real program on a roomy one */
int main(int argc, char **argv)
{
    struct Task *me = FindTask(NULL);
    IPTR avail = (IPTR)me->tc_SPUpper - (IPTR)me->tc_SPLower;
    if (argc > 1 && argv && argv[1] && strcmp(argv[1], "--icon") == 0)      /* used by the install script: only writes the icon */
    {
        SelfIcon_Ensure(icon_png, icon_png_len, icon_sel_png, icon_sel_png_len);
        return 0;
    }
    if (avail >= 120000UL) return (int)RealMain(0);
    {
        struct StackSwapStruct sss;
        struct StackSwapArgs ssa;
        IPTR size = 262144UL, r;
        UBYTE *mem = (UBYTE *)AllocVec(size, MEMF_ANY | MEMF_CLEAR);
        if (!mem) return (int)RealMain(0);
        sss.stk_Lower = mem; sss.stk_Upper = (APTR)((IPTR)mem + size); sss.stk_Pointer = sss.stk_Upper;
        memset(&ssa, 0, sizeof ssa);
        r = NewStackSwap(&sss, (APTR)RealMain, &ssa);
        FreeVec(mem);
        return (int)r;
    }
}
