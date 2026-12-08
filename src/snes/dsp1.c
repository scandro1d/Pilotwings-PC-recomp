// DSP-1 high-level emulation. The arithmetic follows the firmware's fixed-point algorithms as
// they were reverse engineered by the SNES emulation community (sine/cosine from a 256-entry
// table with linear interpolation, Newton-iterated inverse, normalise/truncate with explicit
// exponents, the projection and raster pipelines). The firmware's data-ROM tables are rebuilt
// from their mathematical definitions at startup instead of being copied.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
// #define DSP1_DEBUG_LOG  // PW_DSPLOG=file logs commands, PW_DSPRAW=file logs port traffic
#include "dsp1.h"

typedef struct Dsp1 {
  // host interface
  uint8_t command;
  uint8_t waitCmd;     // next DR write is a command byte
  uint8_t streaming;   // raster command keeps producing lines
  int16_t inCount, inIndex;    // parameter bytes expected / received
  int16_t outCount, outIndex;  // result bytes left / read
  uint8_t in[16];
  uint8_t out[16];
  // projection state (set by command $02)
  int16_t sinAas, cosAas, sinAzs, cosAzs, sinAZS, cosAZS;
  int16_t secAZS_C1, secAZS_E1, secAZS_C2, secAZS_E2;
  int16_t nx, ny, nz, gx, gy, gz;
  int16_t c_les, e_les, g_les;
  int16_t centreX, centreY, vOffset, vPlane_C, vPlane_E;
  int16_t rasterVs;
  // attitude matrices A, B, C (commands $01, $11, $21)
  int16_t matrix[3][3][3];
} Dsp1;

static Dsp1 d;
static int16_t s_sinTable[256];
static int16_t s_mulTable[256];
static bool s_tables;

static void build_tables(void) {
  for (int i = 0; i < 256; i++) {
    double v = sin(i * (2.0 * 3.14159265358979323846 / 256.0)) * 32768.0;
    int s = (int)(v >= 0 ? floor(v) : -floor(-v));
    if (s > 32767) s = 32767;
    s_sinTable[i] = (int16_t)s;
    s_mulTable[i] = (int16_t)((i * 4 * 0x6488) >> 15);
  }
  s_tables = true;
}

static inline int16_t mul15(int a, int b) { return (int16_t)((a * b) >> 15); }

static int16_t dsp_sin(int16_t angle) {
  if (angle < 0) {
    if (angle == -32768) return 0;
    return (int16_t)-dsp_sin((int16_t)-angle);
  }
  int s = s_sinTable[angle >> 8] + ((s_mulTable[angle & 0xff] * s_sinTable[0x40 + (angle >> 8)]) >> 15);
  if (s > 32767) s = 32767;
  return (int16_t)s;
}

static int16_t dsp_cos(int16_t angle) {
  if (angle < 0) {
    if (angle == -32768) return -32768;
    angle = (int16_t)-angle;
  }
  int s = s_sinTable[0x40 + (angle >> 8)] - ((s_mulTable[angle & 0xff] * s_sinTable[angle >> 8]) >> 15);
  if (s < -32768) s = -32767;
  return (int16_t)s;
}

// coefficient * 2^exponent: shift the mantissa left until its top two bits differ
static void normalize(int16_t m, int16_t* coef, int16_t* expo) {
  int16_t i = 0x4000, e = 0;
  if (m < 0) while ((m & i) && i) { i >>= 1; e++; }
  else while (!(m & i) && i) { i >>= 1; e++; }
  *coef = e > 0 ? (int16_t)((int32_t)m << e) : m;
  *expo = (int16_t)(*expo - e);
}

static void normalize_double(int32_t product, int16_t* coef, int16_t* expo) {
  int16_t n = (int16_t)(product & 0x7fff);
  int16_t m = (int16_t)(product >> 15);
  int16_t i = 0x4000, e = 0;
  if (m < 0) while ((m & i) && i) { i >>= 1; e++; }
  else while (!(m & i) && i) { i >>= 1; e++; }
  if (e > 0) {
    int16_t c = (int16_t)((int32_t)m << e);
    if (e < 15) {
      c = (int16_t)(c + (n >> (15 - e)));
    } else {
      i = 0x4000;
      if (m < 0) while ((n & i) && i) { i >>= 1; e++; }
      else while (!(n & i) && i) { i >>= 1; e++; }
      if (e > 15) c = (int16_t)((int32_t)n << (e - 15));
      else c = (int16_t)(c + n);
    }
    *coef = c;
  } else {
    *coef = m;
  }
  *expo = e;
}

static int16_t truncate_ce(int16_t c, int16_t e) {
  if (e > 0) {
    if (c > 0) return 32767;
    if (c < 0) return -32767;
    return 0;
  }
  if (e < 0) {
    if (e <= -16) return 0;  // the firmware's shift table ends there
    return (int16_t)(c >> -e);
  }
  return c;
}

static inline int16_t shift_r(int16_t c, int16_t e) {
  if (e <= 0) return c;
  if (e >= 16) return (int16_t)(c >> 15);
  return (int16_t)(c >> e);
}

// 1 / (coef * 2^expo) as icoef * 2^iexpo
static void inverse(int16_t coef, int16_t expo, int16_t* icoef, int16_t* iexpo) {
  if (coef == 0) { *icoef = 0x7fff; *iexpo = 0x002f; return; }
  int sign = 1;
  if (coef < 0) {
    if (coef < -32767) coef = -32767;
    coef = (int16_t)-coef;
    sign = -1;
  }
  while (coef < 0x4000) { coef = (int16_t)(coef << 1); expo--; }
  if (coef == 0x4000) {
    if (sign == 1) *icoef = 0x7fff;
    else { *icoef = -0x4000; expo--; }
  } else {
    // initial guess from a 128-step table of 1/x (built from its definition), then two
    // fixed-point Newton steps as the firmware does
    int idx = (coef - 0x4000) >> 7;
    int16_t i = (int16_t)((1 << 29) / (0x4000 + (idx << 7) + 64));
    i = (int16_t)((int16_t)(i + ((-i * ((coef * i) >> 15)) >> 15)) << 1);
    i = (int16_t)((int16_t)(i + ((-i * ((coef * i) >> 15)) >> 15)) << 1);
    *icoef = (int16_t)(i * sign);
  }
  *iexpo = (int16_t)(1 - expo);
}

// highest zenith angle the raster pipeline accepts, by exponent of the view-plane height
static const int16_t kMaxAZS_Exp[16] = {
  0x38b4, 0x38b7, 0x38ba, 0x38be, 0x38c0, 0x38c4, 0x38c7, 0x38ca,
  0x38ce, 0x38d0, 0x38d4, 0x38d7, 0x38da, 0x38dd, 0x38e0, 0x38e4};

// ---------------------------------------------------------------- $02 parameter
static void op_parameter(int16_t fx, int16_t fy, int16_t fz, int16_t lfe, int16_t les, int16_t aas, int16_t azs,
                         int16_t* vof, int16_t* vva, int16_t* cx, int16_t* cy) {
  int16_t c, e, cSec, maxAZS;
  int16_t AZS = azs;
  d.sinAas = dsp_sin(aas);
  d.cosAas = dsp_cos(aas);
  d.sinAzs = dsp_sin(azs);
  d.cosAzs = dsp_cos(azs);
  d.nx = mul15(d.sinAzs, -d.sinAas);
  d.ny = mul15(d.sinAzs, d.cosAas);
  d.nz = mul15(d.cosAzs, 0x7fff);

  d.centreX = (int16_t)(fx + mul15(lfe, d.nx));
  d.centreY = (int16_t)(fy + mul15(lfe, d.ny));
  int16_t centreZ = (int16_t)(fz + mul15(lfe, d.nz));

  d.gx = (int16_t)(d.centreX - mul15(les, d.nx));
  d.gy = (int16_t)(d.centreY - mul15(les, d.ny));
  d.gz = (int16_t)(centreZ - mul15(les, d.nz));

  d.e_les = 0;
  normalize(les, &d.c_les, &d.e_les);
  d.g_les = les;

  e = 0;
  normalize(centreZ, &c, &e);
  d.vPlane_C = c;
  d.vPlane_E = e;

  int ie = -e;
  if (ie < 0) ie = 0;
  if (ie > 15) ie = 15;
  maxAZS = kMaxAZS_Exp[ie];
  if (AZS < 0) {
    maxAZS = (int16_t)-maxAZS;
    if (AZS < maxAZS + 1) AZS = (int16_t)(maxAZS + 1);
  } else {
    if (AZS > maxAZS) AZS = maxAZS;
  }

  d.sinAZS = dsp_sin(AZS);
  d.cosAZS = dsp_cos(AZS);

  inverse(d.cosAZS, 0, &d.secAZS_C1, &d.secAZS_E1);
  normalize(mul15(c, d.secAZS_C1), &c, &e);
  e = (int16_t)(e + d.secAZS_E1);
  c = mul15(truncate_ce(c, e), d.sinAZS);

  d.centreX = (int16_t)(d.centreX + mul15(c, d.sinAas));
  d.centreY = (int16_t)(d.centreY - mul15(c, d.cosAas));
  *cx = d.centreX;
  *cy = d.centreY;

  // zenith angle beyond the clip: the rest of the tilt becomes a raster offset of the horizon
  *vof = 0;
  if (azs != AZS || azs == maxAZS) {
    int16_t z = azs == -32768 ? -32767 : azs;
    double delta = (double)(int16_t)(z - maxAZS) * (3.14159265358979323846 / 32768.0);
    double t = tan(delta);
    // the firmware's odd polynomial in ~(delta << 2) gives VOF = +tan(delta) * LES: looking up
    // past the clip moves the horizon down the screen
    int v = (int)(t * les);
    if (v > 32767) v = 32767;
    if (v < -32768) v = -32768;
    *vof = (int16_t)v;
    d.cosAZS = (int16_t)(d.cosAZS * cos(delta));
  }

  d.vOffset = mul15(les, d.cosAZS);

  e = 0;
  inverse(d.sinAZS, 0, &cSec, &e);
  normalize(d.vOffset, &c, &e);
  normalize(mul15(c, cSec), &c, &e);
  if (c == -32768) { c >>= 1; e++; }
  *vva = truncate_ce((int16_t)-c, e);

  inverse(d.cosAZS, 0, &d.secAZS_C2, &d.secAZS_E2);
}

// ---------------------------------------------------------------- $0A raster
static void op_raster(int16_t vs, int16_t* an, int16_t* bn, int16_t* cn, int16_t* dn) {
  int16_t c, e, c1, e1;
  inverse((int16_t)(mul15(vs, d.sinAzs) + d.vOffset), 7, &c, &e);
  e = (int16_t)(e + d.vPlane_E);
  c1 = mul15(c, d.vPlane_C);
  e1 = (int16_t)(e + d.secAZS_E2);
  normalize(c1, &c, &e);
  c = truncate_ce(c, e);
  *an = mul15(c, d.cosAas);
  *cn = mul15(c, d.sinAas);
  normalize(mul15(c1, d.secAZS_C2), &c, &e1);
  c = truncate_ce(c, e1);
  *bn = mul15(c, -d.sinAas);
  *dn = mul15(c, d.cosAas);
}

// ---------------------------------------------------------------- $06 project
static void op_project(int16_t x, int16_t y, int16_t z, int16_t* h, int16_t* v, int16_t* m) {
  int32_t aux, aux4;
  int16_t e = 0, e2 = 0, e3 = 0, e4 = 0, e6, e7, refE;
  int16_t c2, c4, c6, c8, c9, c10, c11, c12, c16, c17, c18, c19, c20, c21, c22, c23, c24, c25, c26;
  int16_t px, py, pz;

  normalize_double((int32_t)x - d.gx, &px, &e4);
  normalize_double((int32_t)y - d.gy, &py, &e);
  normalize_double((int32_t)z - d.gz, &pz, &e3);
  px >>= 1; e4--;
  py >>= 1; e--;
  pz >>= 1; e3--;

  refE = e < e3 ? e : e3;
  refE = refE < e4 ? refE : e4;
  px = shift_r(px, (int16_t)(e4 - refE));
  py = shift_r(py, (int16_t)(e - refE));
  pz = shift_r(pz, (int16_t)(e3 - refE));

  c11 = (int16_t)-mul15(px, d.nx);
  c8 = (int16_t)-mul15(py, d.ny);
  c9 = (int16_t)-mul15(pz, d.nz);
  c12 = (int16_t)(c11 + c8 + c9);

  aux4 = c12;
  refE = (int16_t)(16 - refE);
  if (refE >= 0) aux4 = (int32_t)((uint32_t)aux4 << refE);
  else aux4 >>= -refE;
  if (aux4 == -1) aux4 = 0;
  aux4 >>= 1;

  aux = (int32_t)(uint16_t)d.g_les + aux4;
  normalize_double(aux, &c10, &e2);
  e2 = (int16_t)(15 - e2);

  inverse(c10, 0, &c4, &e4);
  c2 = mul15(c4, d.c_les);

  e7 = 0;
  c16 = mul15(px, mul15(d.cosAas, 0x7fff));
  c20 = mul15(py, mul15(d.sinAas, 0x7fff));
  c17 = (int16_t)(c16 + c20);
  c18 = mul15(c17, c2);
  normalize(c18, &c19, &e7);
  *h = truncate_ce(c19, (int16_t)(d.e_les - e2 + refE + e7));

  e6 = 0;
  c21 = mul15(px, mul15(d.cosAzs, -d.sinAas));
  c22 = mul15(py, mul15(d.cosAzs, d.cosAas));
  c23 = mul15(pz, mul15(-d.sinAzs, 0x7fff));
  c24 = (int16_t)(c21 + c22 + c23);
  c26 = mul15(c24, c2);
  normalize(c26, &c25, &e6);
  *v = truncate_ce(c25, (int16_t)(d.e_les - e2 + refE + e6));

  normalize(c2, &c6, &e4);
  *m = truncate_ce(c6, (int16_t)(e4 + d.e_les - e2 - 7));
}

// ---------------------------------------------------------------- $0E target
static void op_target(int16_t h, int16_t v, int16_t* x, int16_t* y) {
  int16_t c, e, c1, e1;
  inverse((int16_t)(mul15(v, d.sinAzs) + d.vOffset), 8, &c, &e);
  e = (int16_t)(e + d.vPlane_E);
  c1 = mul15(c, d.vPlane_C);
  e1 = (int16_t)(e + d.secAZS_E1);
  h = (int16_t)(h << 8);
  normalize(c1, &c, &e);
  c = mul15(truncate_ce(c, e), h);
  *x = (int16_t)(d.centreX + mul15(c, d.cosAas));
  *y = (int16_t)(d.centreY - mul15(c, d.sinAas));
  v = (int16_t)(v << 8);
  normalize(mul15(c1, d.secAZS_C1), &c, &e1);
  c = mul15(truncate_ce(c, e1), v);
  *x = (int16_t)(*x + mul15(c, -d.sinAas));
  *y = (int16_t)(*y + mul15(c, d.cosAas));
}

// ---------------------------------------------------------------- attitude / coordinates
static void op_attitude(int n, int16_t m, int16_t zr, int16_t yr, int16_t xr) {
  int16_t sz = dsp_sin(zr), cz = dsp_cos(zr), sy = dsp_sin(yr), cy = dsp_cos(yr);
  int16_t sx = dsp_sin(xr), cx = dsp_cos(xr);
  int16_t (*a)[3] = d.matrix[n];
  m >>= 1;
  a[0][0] = mul15(mul15(m, cz), cy);
  a[0][1] = (int16_t)-mul15(mul15(m, sz), cy);
  a[0][2] = mul15(m, sy);
  a[1][0] = (int16_t)(mul15(mul15(m, sz), cx) + mul15(mul15(mul15(m, cz), sx), sy));
  a[1][1] = (int16_t)(mul15(mul15(m, cz), cx) - mul15(mul15(mul15(m, sz), sx), sy));
  a[1][2] = (int16_t)-mul15(mul15(m, sx), cy);
  a[2][0] = (int16_t)(mul15(mul15(m, sz), sx) - mul15(mul15(mul15(m, cz), cx), sy));
  a[2][1] = (int16_t)(mul15(mul15(m, cz), sx) + mul15(mul15(mul15(m, sz), cx), sy));
  a[2][2] = mul15(mul15(m, cx), cy);
}

static void op_objective(int n, int16_t x, int16_t y, int16_t z, int16_t* f, int16_t* l, int16_t* u) {
  int16_t (*a)[3] = d.matrix[n];
  *f = (int16_t)(mul15(x, a[0][0]) + mul15(y, a[0][1]) + mul15(z, a[0][2]));
  *l = (int16_t)(mul15(x, a[1][0]) + mul15(y, a[1][1]) + mul15(z, a[1][2]));
  *u = (int16_t)(mul15(x, a[2][0]) + mul15(y, a[2][1]) + mul15(z, a[2][2]));
}

static void op_subjective(int n, int16_t f, int16_t l, int16_t u, int16_t* x, int16_t* y, int16_t* z) {
  int16_t (*a)[3] = d.matrix[n];
  *x = (int16_t)(mul15(f, a[0][0]) + mul15(l, a[1][0]) + mul15(u, a[2][0]));
  *y = (int16_t)(mul15(f, a[0][1]) + mul15(l, a[1][1]) + mul15(u, a[2][1]));
  *z = (int16_t)(mul15(f, a[0][2]) + mul15(l, a[1][2]) + mul15(u, a[2][2]));
}

static int16_t op_scalar(int n, int16_t x, int16_t y, int16_t z) {
  int16_t (*a)[3] = d.matrix[n];
  return (int16_t)((x * a[0][0] + y * a[0][1] + z * a[0][2]) >> 15);
}

static void op_gyrate(int16_t zr, int16_t xr, int16_t yr, int16_t u, int16_t f, int16_t l,
                      int16_t* zrr, int16_t* xrr, int16_t* yrr) {
  int16_t csec, esec, c, e;
  int16_t sy = dsp_sin(yr), cy = dsp_cos(yr);
  inverse(dsp_cos(xr), 0, &csec, &esec);
  // rotation around Z
  normalize_double(u * cy - f * sy, &c, &e);
  e = (int16_t)(esec - e);
  normalize(mul15(c, csec), &c, &e);
  *zrr = (int16_t)(zr + truncate_ce(c, e));
  // rotation around X
  *xrr = (int16_t)(xr + mul15(u, sy) + mul15(f, cy));
  // rotation around Y
  normalize_double(u * cy + f * sy, &c, &e);
  e = (int16_t)(esec - e);
  int16_t csin;
  normalize(dsp_sin(xr), &csin, &e);
  normalize((int16_t)-mul15(c, mul15(csec, csin)), &c, &e);
  *yrr = (int16_t)(yr + truncate_ce(c, e) + l);
}

static void op_polar(int16_t az, int16_t ay, int16_t ax, int16_t xbr, int16_t ybr, int16_t zbr,
                     int16_t* xar, int16_t* yar, int16_t* zar) {
  int16_t x1, y1, z1;
  // around Z
  x1 = (int16_t)(mul15(ybr, dsp_sin(az)) + mul15(xbr, dsp_cos(az)));
  y1 = (int16_t)(mul15(ybr, dsp_cos(az)) - mul15(xbr, dsp_sin(az)));
  xbr = x1; ybr = y1;
  // around Y
  z1 = (int16_t)(mul15(xbr, dsp_sin(ay)) + mul15(zbr, dsp_cos(ay)));
  x1 = (int16_t)(mul15(xbr, dsp_cos(ay)) - mul15(zbr, dsp_sin(ay)));
  *xar = x1; zbr = z1;
  // around X
  y1 = (int16_t)(mul15(zbr, dsp_sin(ax)) + mul15(ybr, dsp_cos(ax)));
  z1 = (int16_t)(mul15(zbr, dsp_cos(ax)) - mul15(ybr, dsp_sin(ax)));
  *yar = y1; *zar = z1;
}

static int16_t op_distance(int16_t x, int16_t y, int16_t z) {
  int64_t r2 = (int64_t)x * x + (int64_t)y * y + (int64_t)z * z;
  if (r2 <= 0) return 0;
  double r = sqrt((double)r2);
  if (r > 32767) r = 32767;
  return (int16_t)r;
}

// ---------------------------------------------------------------- host protocol
static int params_for(uint8_t cmd) {
  switch (cmd & 0x3f) {
    case 0x00: case 0x20: return 2;              // multiply
    case 0x10: case 0x30: return 2;              // inverse
    case 0x04: case 0x24: return 2;              // triangle
    case 0x08: return 3;                         // radius
    case 0x18: case 0x38: return 4;              // range
    case 0x28: return 3;                         // distance
    case 0x0c: case 0x2c: return 3;              // rotate
    case 0x1c: case 0x3c: return 6;              // polar
    case 0x02: case 0x12: case 0x22: case 0x32: return 7;  // parameter
    case 0x0a: case 0x1a: case 0x2a: case 0x3a: return 1;  // raster
    case 0x06: case 0x16: case 0x26: case 0x36: return 3;  // project
    case 0x0e: case 0x1e: case 0x2e: case 0x3e: return 2;  // target
    case 0x01: case 0x05: case 0x31: case 0x35:
    case 0x11: case 0x15: case 0x21: case 0x25: return 4;  // attitude A/B/C
    case 0x0d: case 0x09: case 0x39: case 0x3d:
    case 0x1d: case 0x19: case 0x2d: case 0x29: return 3;  // objective
    case 0x03: case 0x33: case 0x13: case 0x23: return 3;  // subjective
    case 0x0b: case 0x3b: case 0x1b: case 0x2b: return 3;  // scalar
    case 0x14: case 0x34: return 6;              // gyrate
    default: return 1;                           // memory test / dump / size
  }
}

static int matrix_of(uint8_t cmd) {
  int g = (cmd >> 4) & 3;
  return g == 3 ? 0 : g;  // $3x aliases of A
}

static void put_words(const int16_t* w, int n) {
  for (int i = 0; i < n; i++) {
    d.out[i * 2] = (uint8_t)w[i];
    d.out[i * 2 + 1] = (uint8_t)((uint16_t)w[i] >> 8);
  }
  d.outCount = (int16_t)(n * 2);
  d.outIndex = 0;
}

static void raster_line(void) {
  int16_t w[4];
  op_raster(d.rasterVs, &w[0], &w[1], &w[2], &w[3]);
  d.rasterVs++;
  put_words(w, 4);
}

static void execute(void) {
  int16_t p[8], r[4];
  for (int i = 0; i < 8; i++) p[i] = (int16_t)(d.in[i * 2] | (d.in[i * 2 + 1] << 8));
  uint8_t cmd = d.command & 0x3f;
  d.outCount = 0;
  d.streaming = 0;
  switch (cmd) {
    case 0x00: r[0] = mul15(p[0], p[1]); put_words(r, 1); break;
    case 0x20: r[0] = (int16_t)(mul15(p[0], p[1]) + 1); put_words(r, 1); break;
    case 0x10: case 0x30: inverse(p[0], p[1], &r[0], &r[1]); put_words(r, 2); break;
    case 0x04: case 0x24:
      r[0] = mul15(dsp_sin(p[0]), p[1]);
      r[1] = mul15(dsp_cos(p[0]), p[1]);
      put_words(r, 2);
      break;
    case 0x08: {
      int32_t size = (p[0] * p[0] + p[1] * p[1] + p[2] * p[2]) << 1;
      r[0] = (int16_t)size;
      r[1] = (int16_t)(size >> 16);
      put_words(r, 2);
      break;
    }
    case 0x18: case 0x38:
      r[0] = (int16_t)((p[0] * p[0] + p[1] * p[1] + p[2] * p[2] - p[3] * p[3]) >> 15);
      if (cmd == 0x38) r[0]++;
      put_words(r, 1);
      break;
    case 0x28: r[0] = op_distance(p[0], p[1], p[2]); put_words(r, 1); break;
    case 0x0c: case 0x2c: {
      int16_t s = dsp_sin(p[0]), c = dsp_cos(p[0]);
      r[0] = (int16_t)(mul15(p[2], s) + mul15(p[1], c));
      r[1] = (int16_t)(mul15(p[2], c) - mul15(p[1], s));
      put_words(r, 2);
      break;
    }
    case 0x1c: case 0x3c: op_polar(p[0], p[1], p[2], p[3], p[4], p[5], &r[0], &r[1], &r[2]); put_words(r, 3); break;
    case 0x02: case 0x12: case 0x22: case 0x32:
      op_parameter(p[0], p[1], p[2], p[3], p[4], p[5], p[6], &r[0], &r[1], &r[2], &r[3]);
      put_words(r, 4);
      break;
    case 0x0a: case 0x1a: case 0x2a: case 0x3a:
      d.rasterVs = p[0];
      raster_line();
      d.streaming = 1;
      break;
    case 0x06: case 0x16: case 0x26: case 0x36: op_project(p[0], p[1], p[2], &r[0], &r[1], &r[2]); put_words(r, 3); break;
    case 0x0e: case 0x1e: case 0x2e: case 0x3e: op_target(p[0], p[1], &r[0], &r[1]); put_words(r, 2); break;
    case 0x01: case 0x05: case 0x31: case 0x35:
    case 0x11: case 0x15: case 0x21: case 0x25:
      op_attitude(matrix_of(cmd), p[0], p[1], p[2], p[3]);
      break;
    case 0x0d: case 0x09: case 0x39: case 0x3d:
    case 0x1d: case 0x19: case 0x2d: case 0x29:
      op_objective(matrix_of(cmd), p[0], p[1], p[2], &r[0], &r[1], &r[2]);
      put_words(r, 3);
      break;
    case 0x03: case 0x33: case 0x13: case 0x23:
      op_subjective(matrix_of(cmd), p[0], p[1], p[2], &r[0], &r[1], &r[2]);
      put_words(r, 3);
      break;
    case 0x0b: case 0x3b: case 0x1b: case 0x2b:
      r[0] = op_scalar(matrix_of(cmd), p[0], p[1], p[2]);
      put_words(r, 1);
      break;
    case 0x14: case 0x34: op_gyrate(p[0], p[1], p[2], p[3], p[4], p[5], &r[0], &r[1], &r[2]); put_words(r, 3); break;
    case 0x2f: r[0] = 0x0100; put_words(r, 1); break;  // memory size
    default: r[0] = 0; put_words(r, 1); break;         // memory test ($0F etc.): passes
  }
  if (d.outCount == 0) d.waitCmd = 1;
#ifdef DSP1_DEBUG_LOG
  static FILE* lf; static int init;
  if (!init) { init = 1; const char* e = getenv("PW_DSPLOG"); if (e) lf = fopen(e, "w"); }
  if (lf && (cmd & 0x0f) != 0x0a) {
    fprintf(lf, "%02X in", cmd);
    for (int i = 0; i < d.inCount / 2; i++) fprintf(lf, " %d", p[i]);
    fprintf(lf, " out");
    for (int i = 0; i < d.outCount / 2; i++) fprintf(lf, " %d", (int16_t)(d.out[i*2] | d.out[i*2+1] << 8));
    fputc(10, lf);
  }
#endif
}

void dsp1_reset(void) {
  if (!s_tables) build_tables();
  memset(&d, 0, sizeof(d));
  d.waitCmd = 1;
}

#ifdef DSP1_DEBUG_LOG
static FILE* s_raw; static int s_rawInit;
extern uint32_t g_rtInsnPc;
static void raw(const char* k, uint16_t adr, uint8_t v) {
  if (!s_rawInit) { s_rawInit = 1; const char* e = getenv("PW_DSPRAW"); if (e) s_raw = fopen(e, "w"); }
  if (s_raw) fprintf(s_raw, "%s %04X %02X %06X", k, adr, v, g_rtInsnPc), fputc(10, s_raw);
}
#else
#define raw(k, a, v)
#endif
uint8_t dsp1_read(uint16_t adr) {
  if (adr >= 0xc000) return 0x80;
  if (d.outCount > 0) raw("R", adr, d.out[d.outIndex]); else raw("R", adr, 0xff);  // status: always ready for the next transfer
  if (d.outCount <= 0) return 0xff;
  uint8_t v = d.out[d.outIndex++];
  if (--d.outCount == 0) {
    if (d.streaming) raster_line();  // raster mode: the next line follows
    else d.waitCmd = 1;
  }
  return v;
}

void dsp1_write(uint16_t adr, uint8_t val) {
  if (adr >= 0xc000) return;
  raw(d.waitCmd || d.streaming || d.outCount > 0 ? "C" : "W", adr, val);
  if (d.streaming) {
    // raster mode: each write takes the place of one output byte; once the pending line is
    // used up the stream ends (Pilotwings writes 8 filler bytes to leave raster mode)
    if (d.outCount > 0) d.outIndex++;
    if (--d.outCount <= 0) { d.streaming = 0; d.outCount = 0; d.waitCmd = 1; }
    return;
  }
  if (d.outCount > 0) {
    // a write while results are still pending starts a new command
    d.outCount = 0;
    d.waitCmd = 1;
  }
  if (d.waitCmd) {
    if (val >= 0x40) return;  // not a command (e.g. $80 written to stop raster mode)
    d.command = val;
    d.inCount = (int16_t)(params_for(val) * 2);
    d.inIndex = 0;
    d.waitCmd = 0;
    return;
  }
  d.in[d.inIndex++] = val;
  if (d.inIndex >= d.inCount) execute();
}

void dsp1_handleState(StateHandler* sh) {
  sh_handleByteArray(sh, (uint8_t*)&d, sizeof(d));
}
