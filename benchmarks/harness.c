#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

extern int64_t benchArith(int64_t);
extern int64_t benchCow(int64_t);
extern int64_t benchDecimal(int64_t);
extern int64_t benchEffects(int64_t);
extern int64_t benchElide(int64_t);
extern int64_t benchIntern(int64_t);
extern int64_t benchLayout(int64_t);
extern int64_t benchMirVerify(int64_t);
extern int64_t benchMvs(int64_t);
extern int64_t benchPool(int64_t);
extern int64_t benchScan(int64_t);
extern int64_t benchSeq(int64_t);
extern int64_t benchTypes(int64_t);
extern int64_t benchUtf8(int64_t);

typedef struct {
  const char *name;
  const char *op;
  int64_t (*fn)(int64_t);
} BenchCase;

static double now_ns(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}

int main(int argc, char **argv) {
  int64_t iters = argc > 1 ? atoll(argv[1]) : 20000000LL;
  int rounds = argc > 2 ? atoi(argv[2]) : 7;
  BenchCase cases[] = {
      {"arith", "addOkI64", benchArith},
      {"cow", "decideWrite", benchCow},
      {"decimal", "roundStep10(HalfEven)", benchDecimal},
      {"effects", "effCallAllowed", benchEffects},
      {"elide", "decideElide(BodySite)", benchElide},
      {"intern", "lookup(4-slot)", benchIntern},
      {"layout", "recordFieldStep", benchLayout},
      {"mir_verify", "verifyLocalAccess", benchMirVerify},
      {"mvs", "accessConflict", benchMvs},
      {"pool", "decideLookup", benchPool},
      {"scan", "digitVal(Hex)", benchScan},
      {"seq", "subSlice", benchSeq},
      {"types", "tyAssignable", benchTypes},
      {"utf8", "decodeUtf8_3", benchUtf8},
  };
  int count = (int)(sizeof(cases) / sizeof(cases[0]));
  for (int i = 0; i < count; i++) {
    volatile int64_t sink = 0;
    double best_ns = 1e30;
    // Warmup
    sink = cases[i].fn(iters / 20 > 1000 ? iters / 20 : 1000);
    for (int r = 0; r < rounds; r++) {
      double t0 = now_ns();
      sink = cases[i].fn(iters);
      double dt = now_ns() - t0;
      if (dt < best_ns) best_ns = dt;
    }
    double ns_per_op = best_ns / (double)iters;
    double mops = (double)iters / (best_ns / 1e3);
    printf("{\"kernel\":\"%s\",\"op\":\"%s\",\"iters\":%lld,\"best_ms\":%.3f,\"ns_per_op\":%.3f,\"mops_s\":%.2f,\"checksum\":%lld}\n",
           cases[i].name, cases[i].op, (long long)iters, best_ns / 1e6, ns_per_op, mops, (long long)sink);
  }
  return 0;
}
