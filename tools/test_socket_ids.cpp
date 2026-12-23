// A LAN play socket that stays open keeps its number while the game opens and closes others.
#include "nn/socket/socket.cpp"

#include <stdio.h>

static int g_sent;
extern "C" {
int d3_ldn_is_own_address(uint32_t) { return 1; }
void d3_ldn_send(const void *, size_t, uint32_t) { g_sent++; }
long d3_ldn_receive(void *, size_t, uint32_t *) { return -1; }
}
int d3_ps4_lan_active(void) { return 0; }
int d3_ps4_lan_open(void) { return -1; }
void d3_ps4_lan_close(int) {}
int d3_ps4_lan_bind(int, uint32_t, uint16_t) { return 0; }
long d3_ps4_lan_send(int, const void *, size_t, uint32_t, uint16_t) { return 0; }
long d3_ps4_lan_receive(int, void *, size_t, uint32_t *, uint16_t *) { return 0; }

int main()
{
    using namespace nn::socket;
    SwitchAddress a = {};
    a.length = sizeof(a);
    a.family = 2;
    const sockaddr * address = reinterpret_cast<const sockaddr *>(&a);
    const int lan = Socket(2, 2, 0);
    Bind(lan, address, sizeof(a));
    bool ok = true;
    for (int i = 0; i < 3 * kSockets; i++)
    {
        const int other = Socket(2, 1, 0);
        ok = other >= 0 && other != lan && ok;
        Close(other);
    }
    SendTo(lan, "x", 1, 0, address, sizeof(a));
    ok = g_sent == 1 && ok;
    // Every number in use: opening another fails, and the LAN socket still works.
    int last = -1;
    for (int i = 1; i < kSockets; i++)
    {
        last = Socket(2, 1, 0);
        ok = last >= 0 && last != lan && ok;
    }
    ok = Socket(2, 1, 0) == -1 && GetLastErrno() == kTooMany && ok;
    SendTo(lan, "x", 1, 0, address, sizeof(a));
    ok = g_sent == 2 && ok;
    Close(last);
    ok = Socket(2, 1, 0) == last && ok;     // one closed: its number is free again
    if (!ok)
    {
        fprintf(stderr, "Socket number test failed\n");
    }
    return ok ? 0 : 1;
}
