/* Self-check for udp_audio_sink: run with ctest */
#include <arpa/inet.h>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>

#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "udp_audio_sink.h"

#define CHECK(cond) \
    do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); return 1; } } while (0)

static void run(const udp_audio_sink_sptr &sink, const std::vector<float> &x)
{
    gr_vector_const_void_star in{x.data()};
    gr_vector_void_star out;
    sink->work((int)x.size(), in, out);
}

int main()
{
    const int N = udp_audio_sink::PACKET_SAMPLES;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in addr{};
    socklen_t len = sizeof(addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    CHECK(bind(fd, (sockaddr *)&addr, sizeof(addr)) == 0);
    CHECK(getsockname(fd, (sockaddr *)&addr, &len) == 0);
    timeval tv{0, 200000};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    auto sink = make_udp_audio_sink("127.0.0.1", ntohs(addr.sin_port), 0.5f);
    unsigned char buf[4096];
    auto sample = [&buf](int i) { return (int16_t)(buf[2 * i] | (buf[2 * i + 1] << 8)); };

    // One packet, split over two work() calls: gain, sign, clipping and NaN
    std::vector<float> x(N, 0.5f);
    x[1] = -0.5f;
    x[2] = 10.0f;
    x[3] = -10.0f;
    x[4] = NAN;
    run(sink, std::vector<float>(x.begin(), x.begin() + 100));
    run(sink, std::vector<float>(x.begin() + 100, x.end()));
    CHECK(recv(fd, buf, sizeof(buf), 0) == 2 * N);
    CHECK(sample(0) == 8192);
    CHECK(sample(1) == -8192);
    CHECK(sample(2) == 32767);
    CHECK(sample(3) == -32767);
    CHECK(sample(4) == 0);
    CHECK(sample(N - 1) == 8192);

    // Muted: one empty datagram, then nothing, and a partial packet does not
    // leak through
    run(sink, std::vector<float>(10, 1.0f));
    sink->set_muted(true);
    run(sink, std::vector<float>(3 * N, 1.0f));
    run(sink, std::vector<float>(3 * N, 1.0f));
    CHECK(recv(fd, buf, sizeof(buf), 0) == 0);
    CHECK(recv(fd, buf, sizeof(buf), 0) < 0);
    sink->set_muted(false);
    run(sink, std::vector<float>(N, 0.0f));
    CHECK(recv(fd, buf, sizeof(buf), 0) == 2 * N);
    CHECK(sample(0) == 0);
    close(fd);

    // Nobody listening any more: must not fail or block
    run(sink, std::vector<float>(10 * N, 0.1f));

    bool thrown = false;
    try { make_udp_audio_sink("127.0.0.1", 0, 1.0f); }
    catch (std::runtime_error &) { thrown = true; }
    CHECK(thrown);

    std::printf("udp_audio_sink OK\n");
    return 0;
}
