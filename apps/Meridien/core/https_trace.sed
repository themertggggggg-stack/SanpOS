s|^static int SendFn.*|void (*Https_Trace)(const char *) = 0; static int g_rc;\n#define HT(s) do { if (Https_Trace) Https_Trace(s); } while (0)\nstatic int SendFn(void *c, unsigned char *b, size_t l) { int r; HT("send"); r = (int)send(*(long *)c, (APTR)b, (long)l, 0); return r; }|
s|^static int RecvFn.*|static int RecvFn(void *c, unsigned char *b, size_t l) { int r, lg = (++g_rc < 40 \|\| g_rc % 16 == 0); char m[40]; if (lg) { snprintf(m, sizeof m, "recv wait #%d", g_rc); HT(m); } r = (int)recv(*(long *)c, (APTR)b, (long)l, 0); if (lg) { snprintf(m, sizeof m, "recv got %d", r); HT(m); } return r; }|
s|TR("net: opening bsdsocket.library\\n");|g_rc = 0; HT("request begin"); &|
s|^\( *\)he = gethostbyname((char \*)host);|\1HT("dns begin"); he = gethostbyname((char *)host); HT("dns end");|
s|^\( *\)s = socket(AF_INET, SOCK_STREAM, 0);|\1HT("socket"); s = socket(AF_INET, SOCK_STREAM, 0);|
s|^\( *\)if (connect(s,|\1HT("connect begin"); if (connect(s,|
s|TR("net: connected\\n");|HT("connected"); &|
s|rc = SanpTls_Request(&s|HT("tls begin"); rc = SanpTls_Request(\&s|
s|^done:|done: HT("request end");|
