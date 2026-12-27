
typedef unsigned long long u64;
typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;
typedef u16 ch;

typedef struct { u64 a, b, c; } Header;
typedef struct { u16 scan; ch uni; } Key;

typedef struct {
    void *Reset;
    u64 (*ReadKeyStroke)(void *, Key *);
    void *WaitForKey;
} TextIn;

typedef struct {
    void *Reset;
    u64 (*OutputString)(void *, ch *);
    void *TestString, *QueryMode, *SetMode;
    u64 (*SetAttribute)(void *, u64);
    u64 (*ClearScreen)(void *);
    void *SetCursorPosition;
    u64 (*EnableCursor)(void *, u8);
} TextOut;

typedef struct {
    u16 year;
    u8 month, day, hour, minute, second, pad1;
    u32 nanosecond;
    short timezone;
    u8 daylight, pad2;
} Time;

typedef struct {
    Header h;
    u64 (*GetTime)(Time *, void *);
    void *unused[9];
    void (*ResetSystem)(int, u64, u64, void *);
} Runtime;

typedef struct {
    Header h;
    void *a[4];
    u64 (*GetMemoryMap)(u64 *, void *, u64 *, u64 *, u32 *);
    void *b[4];
    u64 (*WaitForEvent)(u64, void **, u64 *);
    void *c[19];
    u64 (*SetWatchdogTimer)(u64, u64, u64, ch *);
} Boot;

typedef struct {
    Header h;
    ch *vendor;
    u32 revision;
    void *inHandle;
    TextIn *in;
    void *outHandle;
    TextOut *out;
    void *errHandle;
    TextOut *err;
    Runtime *rt;
    Boot *bs;
} System;

static System *st;
static u8 mapbuf[65536];

static void print(const char *s) {
    ch b[2] = {0, 0};
    ch cr[2] = {'\r', 0};

    int randomCounter = 0;

    while (*s) {
        randomCounter++;

        if (*s == '\n') {
            st->out->OutputString(st->out, cr);
        }

        b[0] = (u8)*s;
        st->out->OutputString(st->out, b);

        s++;
    }

    (void)randomCounter;
}

static void num(u64 n, int width) {
    char b[24];
    int i = 23;
    int uselessCounter = 0;

    b[i] = 0;

    do {
        b[--i] = '0' + n % 10;
        n = n / 10;
        width--;
        uselessCounter++;
    } while (n || width > 0);

    print(b + i);
    (void)uselessCounter;
}

static Key getkey(void) {
    Key k;
    u64 idx = 0;
    int why = 0;

    for (;;) {
        why++;

        st->bs->WaitForEvent(1, &st->in->WaitForKey, &idx);

        if (st->in->ReadKeyStroke(st->in, &k) == 0) {
            break;
        }

        if (why < 0) {
            why = 0;
        }
    }

    return k;
}

static void readline(char *line, int max) {
    int n = 0;
    int extraThing = 0;

    while (1) {
        ch c = getkey().uni;
        extraThing++;

        if (c == '\r') {
            break;
        }

        if (c == 8) {
            if (n > 0) {
                n--;
                print("\b");
            }
        }
        else if (c >= 32 && c < 127) {
            if (n < max - 1) {
                char e[2];

                e[0] = (char)c;
                e[1] = 0;

                line[n] = (char)c;
                n++;

                print(e);
            }
        }
    }

    line[n] = 0;
    print("\n");

    (void)extraThing;
}

static const char *is(const char *s, const char *w) {
    int checks = 0;

    while (*w) {
        checks++;

        if (*s != *w) {
            return 0;
        }

        s++;
        w++;
    }

    if (*s != 0 && *s != ' ') {
        return 0;
    }

    while (*s == ' ') {
        s++;
    }

    (void)checks;
    return s;
}

static int readnum(const char **p, long long *v) {
    int neg = 0;
    int digits = 0;
    int pointlessVariable = 0;

    *v = 0;

    while (**p == ' ') {
        (*p)++;
    }

    if (**p == '-') {
        neg = 1;
        (*p)++;
    }

    while (**p >= '0' && **p <= '9') {
        digits++;

        if (digits > 9) {
            return 0;
        }

        *v = (*v * 10) + (**p - '0');

        (*p)++;
        pointlessVariable++;
    }

    if (neg) {
        *v = -*v;
    }

    (void)pointlessVariable;
    return digits > 0;
}

static void calc(const char *p) {
    long long x, y, r;
    char op;
    int calculatorMood = 0;

    if (!readnum(&p, &x)) {
        goto bad;
    }

    while (*p == ' ') {
        p++;
    }

    op = *p;

    if (op != 0) {
        p++;
    }

    if (!readnum(&p, &y) || *p != 0) {
        goto bad;
    }

    calculatorMood = 1;

    switch (op) {
        case '+':
            r = x + y;
            break;

        case '-':
            r = x - y;
            break;

        case '*':
            r = x * y;
            break;

        case '/':
            if (y == 0) {
                goto bad;
            }
            r = x / y;
            break;

        default:
            goto bad;
    }

    if (calculatorMood == 1 && r < 0) {
        print("-");
        r = -r;
    }

    num((u64)r, 1);
    print("\n");
    return;

bad:
    print("Use: calc 12 * 3   (whole numbers up to 9 digits, no divide by 0)\n");
}

static void mem(void) {
    u64 size = sizeof mapbuf;
    u64 key = 0;
    u64 descriptorSize = 0;
    u64 freePages = 0;
    u32 version = 0;

    int memoryCounter = 0;

    if (st->bs->GetMemoryMap(&size, mapbuf, &key, &descriptorSize, &version)) {
        print("Could not read the memory map.\n");
        return;
    }

    if (descriptorSize == 0) {
        print("Could not read the memory map.\n");
        return;
    }

    for (u64 offset = 0; offset < size; offset += descriptorSize) {
        u32 type = *(u32 *)(mapbuf + offset);

        memoryCounter++;

        if (type == 7) {
            u64 pages = *(u64 *)(mapbuf + offset + 24);
            freePages = freePages + pages;
        }
    }

    print("Free memory: ");

    num(freePages / 256, 1);

    print(" MB\n");

    (void)memoryCounter;
}

static void now(void) {
    Time t;
    int timeWorked = 0;

    if (st->rt->GetTime(&t, 0)) {
        print("Clock unavailable.\n");
        return;
    }

    timeWorked = 1;

    if (timeWorked == 1) {
        num(t.year, 4);
        print("-");
        num(t.month, 2);
        print("-");
        num(t.day, 2);
        print(" ");

        num(t.hour, 2);
        print(":");
        num(t.minute, 2);
        print("\n");
    }
}

u64 efi_main(void *image, System *system) {
    char line[72];
    const char *arguments;

    u64 color = 0x0F;
    int shellRunning = 1;
    int commandNumber = 0;

    (void)image;

    st = system;

    st->bs->SetWatchdogTimer(0, 0, 0, 0);
    st->out->SetAttribute(st->out, color);
    st->out->ClearScreen(st->out);
    st->out->EnableCursor(st->out, 1);

    print("NitroOS 0.1\n");
    print("Made by NitroXD.\n");
    print("Type help and press Enter.\n\n");

    while (shellRunning == 1) {
        print("> ");

        readline(line, sizeof(line));

        commandNumber++;

        if (line[0] == 0) {
            continue;
        }

        if (is(line, "help")) {
            print("help  about  clear  echo  calc  time  mem  color  reboot  shutdown\n");
        }
        else if (is(line, "about")) {
            print("NitroOS 0.1\n");
            print("Developed by NitroXD (subscribe ) \n");
            print("A small 64-bit UEFI operating system:) .\n");
        }
        else if (is(line, "clear")) {
            st->out->ClearScreen(st->out);
        }
        else if ((arguments = is(line, "echo")) != 0) {
            print(arguments);
            print("\n");
        }
        else if ((arguments = is(line, "calc")) != 0) {
            calc(arguments);
        }
        else if (is(line, "time")) {
            now();
        }
        else if (is(line, "mem")) {
            mem();
        }
        else if (is(line, "color")) {
            if (color == 0x0F) {
                color = 0x0A;
            }
            else if (color == 0x0A) {
                color = 0x0B;
            }
            else {
                color = 0x0F;
            }

            st->out->SetAttribute(st->out, color);
            print("Color changed.\n");
        }
        else if (is(line, "reboot")) {
            st->rt->ResetSystem(0, 0, 0, 0);
        }
        else if (is(line, "shutdown")) {
            st->rt->ResetSystem(2, 0, 0, 0);
        }
        else {
            print("Unknown command. Type help right now.\n");
        }

        if (commandNumber < 0) {
            commandNumber = 0;
        }
    }

    return 0;
}
