__attribute__((visibility("default"))) int host_add(int, int);
__attribute__((visibility("default"))) int host_missing(void);
__attribute__((visibility("default"), weak)) int host_maybe(void);
int hidden(int x) { return host_add(x, 7); }
static int (*s_table[])(int) = {hidden};
static int s_big[5000];
__attribute__((constructor)) static void start(void) { s_big[4999] = 1; }
__attribute__((visibility("default"))) int run(int x)
{
    return s_table[x == 77](x) + (host_maybe ? host_maybe() : 100) + (x == 99 ? host_missing() : 0) + s_big[x];
}
