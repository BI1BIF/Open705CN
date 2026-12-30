/* SPDX-License-Identifier: GPL-3.0-or-later
 * OTA authority is an immutable build input.  Nothing on FAT or received over
 * the network can change either the public key or the release repository. */
#include "bi_trust.h"

#if defined(BI_TRUST_RELEASE) && defined(BI_TRUST_TEST)
#error "Select a single trust profile"
#endif
#if !defined(BI_TRUST_RELEASE) && !defined(BI_TRUST_TEST)
#if defined(BI_TRUST_PROFILE) || defined(BI_TRUST_PUBLIC) || defined(BI_TRUST_REPO)
#error "Trust header supplied without an explicit profile"
#endif

const struct bi_ota_feed *bi_ota_source(void)
{
    return 0;
}

int bi_trust_step(const struct bi_ota_feed *feed, const struct bi_manifest *manifest,
                  void *scratch, unsigned bytes)
{
    (void)feed; (void)manifest; (void)scratch; (void)bytes;
    return 0;
}
void bi_trust_cancel(void) {}

#else
#if defined(BI_TRUST_TEST)
#if BI_TRUST_TEST != 1 || BI_TRUST_PROFILE != 1
#error "Test builds require a generated TEST header"
#endif
#else
#if BI_TRUST_RELEASE != 1 || BI_TRUST_PROFILE != 2
#error "Release builds require a generated RELEASE header"
#endif
#endif

/* Unmodified Monocypher including its optional RFC 8032 Ed25519 API. Both
 * sources are compiled together so disabling the provider drops the whole
 * library. Only the verifier and its dependencies survive --gc-sections.
 * Disambiguate the two private helpers and redefined local macros. */
#define hash_reduce bi_sha512_hash_reduce
#include "bi_trust_vendor/src/optional/monocypher-ed25519.c"
#undef hash_reduce
#undef FOR
#undef COPY
#undef ZERO
#undef WIPE_CTX
#undef WIPE_BUFFER
#undef MIN
#include "bi_trust_vendor/src/monocypher.c"

static const uint8_t ota_public[] = BI_TRUST_PUBLIC;
static const char ota_repo[] = BI_TRUST_REPO;
_Static_assert(sizeof ota_public == 32, "Ed25519 raw public key");
_Static_assert(sizeof ota_repo >= 4 && sizeof ota_repo <= 101, "owner/repository");

static int equal_ci(const char *a, const char *lower)
{
    while (*a) {
        char c = *a++;
        if (c >= 'A' && c <= 'Z') c += 'a'-'A';
        if (c != *lower++) return 0;
    }
    return !*lower;
}

/* Reject endpoints with path traversal, URL parameters, escapes, control
 * characters or more than one '/'. Only a fixed GitHub slug is accepted. */
static int valid_authority(void)
{
    unsigned slash = 0;
    unsigned nonzero = 0;
    for (unsigned i=0; i<sizeof ota_public; ++i) nonzero |= ota_public[i];
    if (!nonzero || equal_ci(ota_repo,"sq6emm/open705")) return 0;
#if defined(BI_TRUST_TEST)
    if (!equal_ci(ota_repo,"simulated/bi-ota")) return 0;
#else
    if (!equal_ci(ota_repo,"bi1bif/ic-705-firmware")) return 0;
#endif
    for (unsigned i=0; i<sizeof ota_repo-1; ++i) {
        char c = ota_repo[i];
        int alnum = (c>='A' && c<='Z') || (c>='a' && c<='z') || (c>='0' && c<='9');
        if (!i && !alnum) return 0;
        if (c=='/') {
            if (slash || i>39 || ota_repo[i-1]=='-' || !ota_repo[i+1]) return 0;
            slash=i;
        } else if (!alnum && c!='-' && !(slash && (c=='_' || c=='.'))) return 0;
        if (c=='.' && (ota_repo[i-1]=='/' || ota_repo[i-1]=='.' || !ota_repo[i+1])) return 0;
    }
    return slash!=0;
}

static int verify_application(const void *data, uint32_t size, const uint8_t sig[64])
{
    if (!data || !sig || size!=sizeof(struct bi_manifest)-64u) return 0;
    return crypto_ed25519_check(sig,ota_public,data,size)==0;
}

const struct bi_ota_feed *bi_ota_source(void)
{
    static const struct bi_ota_feed feed = {ota_repo,verify_application};
    return valid_authority() ? &feed : 0;
}

#if defined(__arm__)
#include "../../h264/vcoro.h"
extern uint32_t rt_us_now(void);

/* The compiler's function-entry hooks provide scheduling points inside the
 * unchanged verifier. Only this object uses -finstrument-functions. No
 * cryptographic decisions depend on time or the number of scheduling points. */
enum { TRUST_STACK=8192, SLICE_US=2500 };
static struct {
    vcoro_t co;
    const struct bi_manifest *manifest;
    uint32_t start;
    unsigned visits;
    int result;
} task;
uint32_t bi_trust_stack_peak, bi_trust_slices;

#define NOHOOK __attribute__((no_instrument_function))
void NOHOOK __cyg_profile_func_enter(void *fn, void *caller)
{
    (void)fn; (void)caller;
    if (!task.co.running || (++task.visits & 15u)) return;
    if (rt_us_now() - task.start >= SLICE_US) vcoro_yield();
}
void NOHOOK __cyg_profile_func_exit(void *fn, void *caller)
{
    (void)fn; (void)caller;
}

static void NOHOOK run_verifier(void *arg)
{
    const struct bi_ota_feed *feed = arg;
    const struct bi_manifest *m = task.manifest;
    task.result = feed->verify(m,sizeof *m-sizeof m->sig,m->sig)==1;
}

void NOHOOK bi_trust_cancel(void)
{
    /* Suspension is at a plain function boundary. No files, locks or heap
     * resources are owned by this coroutine. Never resume a discarded stack. */
    task.manifest=0;
    task.result=0;
}

int NOHOOK bi_trust_step(const struct bi_ota_feed *feed, const struct bi_manifest *m,
                         void *scratch, unsigned bytes)
{
    if (!feed || feed!=bi_ota_source() || !m || !scratch ||
        ((uintptr_t)scratch & 7u) || bytes<TRUST_STACK || task.co.running ||
        (task.manifest && (task.manifest!=m || task.co.stack!=scratch))) {
        bi_trust_cancel();
        return 0;
    }
    if (!task.manifest) {
        task.manifest=m;
        task.visits=0;
        task.result=0;
        vcoro_init(&task.co,scratch,TRUST_STACK,run_verifier,(void *)feed);
    }
    task.start=rt_us_now();
    if (vcoro_resume(&task.co)) return -1;
    unsigned used=vcoro_stack_used(&task.co);
    if (used>bi_trust_stack_peak) bi_trust_stack_peak=used;
    bi_trust_slices=task.co.resumes;
    int verified=task.result && used<TRUST_STACK-128 && task.visits;
    bi_trust_cancel();
    return verified;
}
#else
/* Host regression uses the identical verifier without the ARM scheduler. */
void bi_trust_cancel(void) {}
int bi_trust_step(const struct bi_ota_feed *feed, const struct bi_manifest *m,
                  void *scratch, unsigned bytes)
{
    if (!feed || feed!=bi_ota_source() || !m || !scratch ||
        ((uintptr_t)scratch & 7u) || bytes<8192) return 0;
    return feed->verify(m,sizeof *m-sizeof m->sig,m->sig)==1;
}
#endif
#endif
