#include "mer.h"
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#include <unistd.h>
static int xfer(int https, const char *host, int port, const char *req, size_t rl, char *out, size_t max, char *err, size_t em)
{
    struct hostent *he; struct sockaddr_in sa; int s, n; size_t tot = 0; (void)https;
    he = gethostbyname(host); if (!he) { snprintf(err, em, "dns"); return -1; }
    s = socket(AF_INET, SOCK_STREAM, 0); memset(&sa, 0, sizeof sa); sa.sin_family = AF_INET; sa.sin_port = htons((unsigned short)port); memcpy(&sa.sin_addr, he->h_addr_list[0], (size_t)he->h_length);
    if (connect(s, (struct sockaddr *)&sa, sizeof sa) < 0) { snprintf(err, em, "connect"); return -1; }
    if (write(s, req, rl) < 0) return -1;
    while ((n = (int)read(s, out + tot, max - tot)) > 0) tot += (size_t)n; close(s); return (int)tot;
}
int main(int c, char **v)
{
    NetResp r; char err[200]; int st; char o[512];
    url_resolve("http://a.com/x/y/z.html?q=1", "../img/a.png", o, sizeof o); printf("%s\n", o);
    url_resolve("https://a.com:8443/x/", "//cdn.b.com/s.css", o, sizeof o); printf("%s\n", o);
    url_resolve("http://a.com/x/y", "/root?k=2#f", o, sizeof o); printf("%s\n", o);
    if (c < 2) return 0;
    st = net_get(xfer, v[1], &r, err, sizeof err); printf("status=%d err=%s type=%s len=%zu final=%s\n", st, err, r.ctype, r.blen, r.final_url); if (st > 0) printf("%.60s\n", r.body);
    return 0;
}
