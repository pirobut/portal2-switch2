// Profileur du code traduit (diagnostic, Switch compris : pas de signal) :
// P2_GUEST_PROFILE=<fichier>. Un thread lève toutes les millisecondes un bit
// de rt_sigchld_pending, que le code généré teste déjà à chaque appel
// (rt_poll). Le prochain appel note c->eip : la dernière cible d'un transfert,
// donc l'entrée de la fonction invitée en cours ou un retour d'appel dans
// celle-ci. Le temps d'une fonction sans appel (et d'un import) revient à
// son appelant. Toutes les 10 s, l'histogramme complet est réécrit dans le
// fichier ; tools/guest_profile.py le regroupe par fonction et par module.
#include "rt.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define SLOTS (1u << 17)
typedef struct { uint32_t eip, thread, count; } Slot;
static Slot slots[SLOTS];
static _Atomic uint64_t ticks, missed, samples, lost;
static _Atomic unsigned next_thread;
static _Thread_local unsigned thread_id;

void rt_guest_profile_sample(CPU *c) {
    if (!(atomic_fetch_and_explicit(&rt_sigchld_pending, ~RT_PROFILE_PENDING, memory_order_relaxed) & RT_PROFILE_PENDING)) return;
    if (!thread_id) thread_id = atomic_fetch_add(&next_thread, 1) + 1;
    uint32_t eip = c->eip;
    ++samples;
    uint32_t h = ((eip >> 2) * 2654435761u ^ thread_id) & (SLOTS - 1);
    for (unsigned probe = 0; probe < 64; ++probe, h = (h + 1) & (SLOTS - 1)) {
        Slot *s = &slots[h];
        uint32_t seen = __atomic_load_n(&s->thread, __ATOMIC_ACQUIRE);
        if (!seen) {
            // Sous le verrou invité, mais sans s'y fier : réservation atomique.
            if (!__atomic_compare_exchange_n(&s->thread, &seen, ~0u, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) continue;
            s->eip = eip;
            __atomic_store_n(&s->count, 1, __ATOMIC_RELAXED);
            __atomic_store_n(&s->thread, thread_id, __ATOMIC_RELEASE);
            return;
        }
        if (seen == thread_id && s->eip == eip) { __atomic_fetch_add(&s->count, 1, __ATOMIC_RELAXED); return; }
    }
    ++lost;
}

static void write_profile(const char *path) {
    char temporary[1024];
    snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    FILE *out = fopen(temporary, "w");
    if (!out) { fprintf(stderr, "[profil] écriture de %s impossible\n", temporary); return; }
    fprintf(out, "# ticks %llu manques %llu echantillons %llu perdus %llu\n",
            (unsigned long long)ticks, (unsigned long long)missed,
            (unsigned long long)samples, (unsigned long long)lost);
    for (unsigned i = 0; i < SLOTS; ++i) {
        uint32_t thread = __atomic_load_n(&slots[i].thread, __ATOMIC_ACQUIRE);
        if (thread && thread != ~0u)
            fprintf(out, "%u %08x %u\n", thread, slots[i].eip, __atomic_load_n(&slots[i].count, __ATOMIC_RELAXED));
    }
    fclose(out);
    remove(path);   // rename de la Switch refuse une cible existante
    rename(temporary, path);
}

static void *sampler(void *path) {
    struct timespec period = {0, 1000000}, last;
    clock_gettime(CLOCK_MONOTONIC, &last);
    for (;;) {
        nanosleep(&period, NULL);
        ++ticks;
        // Bit encore levé : aucun appel traduit depuis 1 ms (thread invité en
        // attente, dans un import long ou une boucle sans appel).
        if (atomic_fetch_or_explicit(&rt_sigchld_pending, RT_PROFILE_PENDING, memory_order_relaxed) & RT_PROFILE_PENDING) ++missed;
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        if (now.tv_sec - last.tv_sec >= 10) { last = now; write_profile(path); }
    }
    return NULL;
}

void rt_guest_profile_start(void) {
    const char *path = getenv("P2_GUEST_PROFILE");
    if (!path || !*path) return;
    pthread_t thread;
    if (pthread_create(&thread, NULL, sampler, (void *)path)) return;
    pthread_detach(thread);
    fprintf(stderr, "[profil] code traduit échantillonné toutes les 1 ms, écrit dans %s toutes les 10 s\n", path);
}
