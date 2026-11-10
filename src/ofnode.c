/* ofnode — OpenField telemetry evidence node for QNX 8.0.
 *
 * Listens for MAVLink v1/v2 over UDP (ArduPilot/PX4 GCS stream, default port 14550), decodes the
 * telemetry subset OpenField uses (HEARTBEAT, SYS_STATUS, GPS_RAW_INT, GLOBAL_POSITION_INT,
 * MISSION_CURRENT, BATTERY_STATUS, STATUSTEXT) and writes every frame into an append-only,
 * hash-chained, HMAC-signed journal. A link watchdog writes LINK_LOST / LINK_RESTORED events when
 * HEARTBEAT stops for longer than the deadline.
 *
 * On QNX the receive path runs at a SCHED_FIFO priority, the watchdog is driven by a QNX timer that
 * delivers pulses to a channel (ChannelCreate / TimerCreate / MsgReceivePulse), and receive-to-journal
 * latency is measured with ClockCycles(). On other POSIX hosts the same code builds with portable
 * fallbacks so the logic can be unit-tested on the development machine. */
#define _POSIX_C_SOURCE 200809L
#ifdef __QNX__
#define _QNX_SOURCE /* keep QNX extensions (SIGEV_PULSE_INIT, ClockCycles) visible next to strict POSIX */
#endif
#include "journal.h"
#include "mavlink_min.h"
#include "sha256.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#ifdef __QNX__
#include <sys/neutrino.h>
#include <sys/syspage.h>
#include <sys/siginfo.h>
#include <inttypes.h>
#endif

static volatile sig_atomic_t g_stop = 0;
static pthread_mutex_t g_jlock = PTHREAD_MUTEX_INITIALIZER;
static of_journal g_journal;
static _Atomic uint64_t g_last_hb_ns = 0;
static _Atomic int g_link_up = 0;
static uint64_t g_deadline_ns = 3000000000ull;

static uint64_t mono_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

/* High-resolution cycle counter for latency measurement. */
static uint64_t cycles_now(void) {
#ifdef __QNX__
    return ClockCycles();
#else
    return mono_ns();
#endif
}
static double cycles_to_ns(uint64_t c) {
#ifdef __QNX__
    static double ns_per_cycle = 0;
    if (ns_per_cycle == 0) ns_per_cycle = 1e9 / (double)SYSPAGE_ENTRY(qtime)->cycles_per_sec;
    return (double)c * ns_per_cycle;
#else
    return (double)c;
#endif
}

static void on_signal(int s) { (void)s; g_stop = 1; }

static void journal_event(const char *kind, const char *detail) {
    char frame[256];
    snprintf(frame, sizeof frame, "{\"msg\":\"%s\",\"detail\":\"%s\"}", kind, detail);
    pthread_mutex_lock(&g_jlock);
    of_journal_append(&g_journal, mono_ns(), 0, "ofnode", frame);
    pthread_mutex_unlock(&g_jlock);
    fprintf(stderr, "[ofnode] %s %s\n", kind, detail);
}

static void watchdog_tick(void) {
    uint64_t last = atomic_load(&g_last_hb_ns);
    if (last == 0) return;
    uint64_t age = mono_ns() - last;
    if (atomic_load(&g_link_up) && age > g_deadline_ns) {
        atomic_store(&g_link_up, 0);
        char d[96];
        snprintf(d, sizeof d, "no HEARTBEAT for %llu ms", (unsigned long long)(age / 1000000ull));
        journal_event("LINK_LOST", d);
    }
}

/* Watchdog: on QNX a periodic kernel timer sends a pulse to our channel every 250 ms. */
static void *watchdog_main(void *arg) {
    (void)arg;
#ifdef __QNX__
    int chid = ChannelCreate(_NTO_CHF_PRIVATE);
    int coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
    struct sigevent ev;
    SIGEV_PULSE_INIT(&ev, coid, SIGEV_PULSE_PRIO_INHERIT, _PULSE_CODE_MINAVAIL, 0);
    timer_t tid;
    if (timer_create(CLOCK_MONOTONIC, &ev, &tid) != 0) { perror("timer_create"); return NULL; }
    struct itimerspec its = {{0, 250000000}, {0, 250000000}};
    timer_settime(tid, 0, &its, NULL);
    struct _pulse pulse;
    while (!g_stop) {
        if (MsgReceivePulse(chid, &pulse, sizeof pulse, NULL) == -1) { if (errno == EINTR) continue; break; }
        if (pulse.code == _PULSE_CODE_MINAVAIL) watchdog_tick();
    }
    timer_delete(tid);
    ConnectDetach(coid);
    ChannelDestroy(chid);
#else
    struct timespec ts = {0, 250000000};
    while (!g_stop) { nanosleep(&ts, NULL); watchdog_tick(); }
#endif
    return NULL;
}

static void set_rt_priority(int prio) {
    if (prio <= 0) return;
    struct sched_param sp = {.sched_priority = prio};
    int rc = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
    if (rc != 0) fprintf(stderr, "[ofnode] SCHED_FIFO %d not applied (%s); continuing\n", prio, strerror(rc));
    else fprintf(stderr, "[ofnode] receive thread at SCHED_FIFO priority %d\n", prio);
}

static void usage(const char *p) {
    fprintf(stderr,
            "usage: %s [-p udp_port] [-j journal.jsonl] [-k device.key] [-r rt_prio] [-d deadline_ms] [-n max_frames] [-s fsync_every]\n"
            "       %s -V journal.jsonl -k device.key     verify a journal\n", p, p);
}

int main(int argc, char **argv) {
    int port = 14550, prio = 20, fsync_every = 50;
    long max_frames = 0;
    const char *jpath = "openfield-journal.jsonl", *kpath = "device.key", *verify = NULL;
    int opt;
    while ((opt = getopt(argc, argv, "p:j:k:r:d:n:s:V:h")) != -1) {
        switch (opt) {
        case 'p': port = atoi(optarg); break;
        case 'j': jpath = optarg; break;
        case 'k': kpath = optarg; break;
        case 'r': prio = atoi(optarg); break;
        case 'd': g_deadline_ns = (uint64_t)atoll(optarg) * 1000000ull; break;
        case 'n': max_frames = atol(optarg); break;
        case 's': fsync_every = atoi(optarg); break;
        case 'V': verify = optarg; break;
        default: usage(argv[0]); return 2;
        }
    }
    uint8_t key[32];
    if (of_load_key(kpath, key) != 0) { fprintf(stderr, "[ofnode] need a 32-byte device key at %s\n", kpath); return 2; }

    if (verify) {
        char why[160];
        long n = of_journal_verify(verify, key, why, sizeof why);
        if (n < 0) { printf("FAIL %s\n", why); return 1; }
        printf("OK %ld entries verified (hash chain + HMAC)\n", n);
        return 0;
    }

    if (of_journal_open(&g_journal, jpath, key, fsync_every) != 0) { fprintf(stderr, "[ofnode] cannot open journal %s\n", jpath); return 1; }

    struct sigaction sa = {0};
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    int s = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port); a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a) != 0) { perror("bind"); return 1; }
    struct timeval tv = {0, 200000};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

    set_rt_priority(prio);
    pthread_t wd;
    pthread_create(&wd, NULL, watchdog_main, NULL);

    char start[96];
    snprintf(start, sizeof start, "udp %d deadline %llu ms", port, (unsigned long long)(g_deadline_ns / 1000000ull));
    journal_event("NODE_START", start);

    long frames = 0, rejected = 0;
    double lat_sum = 0, lat_max = 0;
    uint8_t buf[600];
    char json[1024], src[64];
    while (!g_stop && (max_frames == 0 || frames < max_frames)) {
        struct sockaddr_in from;
        socklen_t fl = sizeof from;
        ssize_t n = recvfrom(s, buf, sizeof buf, 0, (struct sockaddr *)&from, &fl);
        uint64_t c0 = cycles_now();
        if (n < 0) continue; /* timeout or EINTR */
        of_mav_frame f;
        const char *err = NULL;
        if (of_mav_parse(buf, (size_t)n, &f, &err) != 0) {
            rejected++;
            if (rejected <= 5 || rejected % 100 == 0) fprintf(stderr, "[ofnode] rejected datagram (%zd bytes): %s\n", n, err);
            continue;
        }
        if (of_mav_to_json(&f, json, sizeof json) < 0) continue;
        snprintf(src, sizeof src, "%s:%u", inet_ntoa(from.sin_addr), ntohs(from.sin_port));
        uint64_t now = mono_ns();
        if (f.msgid == OF_MSG_HEARTBEAT) {
            atomic_store(&g_last_hb_ns, now);
            if (!atomic_exchange(&g_link_up, 1)) journal_event("LINK_UP", src);
        }
        double lat = cycles_to_ns(cycles_now() - c0);
        pthread_mutex_lock(&g_jlock);
        of_journal_append(&g_journal, now, (uint64_t)lat, src, json);
        pthread_mutex_unlock(&g_jlock);
        lat_sum += lat; if (lat > lat_max) lat_max = lat;
        frames++;
    }
    g_stop = 1;
    pthread_join(wd, NULL);
    char fin[160];
    snprintf(fin, sizeof fin, "frames %ld rejected %ld decode avg %.0f ns max %.0f ns", frames, rejected,
             frames ? lat_sum / (double)frames : 0.0, lat_max);
    journal_event("NODE_STOP", fin);
    of_journal_close(&g_journal);
    close(s);
    printf("%s\n", fin);
    return 0;
}
