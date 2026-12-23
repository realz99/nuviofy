// RBTV+ live games and StevenBlack hosts ad blocking. See rbtv.h and RBTV-LIVE-GAMES.md.
#define _GNU_SOURCE
#include "rbtv.h"
#include "rede.h"
#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#define RBTV_API "https://apis-data10.tcpwe138stya.ru"
#define RBTV_UA "rbapp/--dg-snd-app-324/3.0.324/android_34_14/Google_Pixel_7_arm64/UTC/en"
#define RBTV_ORIGIN "https://www.rbtv77.com"
#define RBTV_REFERER "https://teagan01bp.mvksstick9uq6cprotection.cfd/"
#define RBTV_HOSTS_URL "https://raw.githubusercontent.com/StevenBlack/hosts/master/hosts"

static const int RBTV_ESPORTES[] = {1, 2, 3, 4, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 90};

int rbtv_estado(const RbtvGame *g) {
  if (!g) return RBTV_OFF;
  if (g->status == 0) return RBTV_PRE;
  if (g->status == 10000) return RBTV_POST;
  if (g->status >= 10001 && g->status <= 10404) return RBTV_OFF;
  return RBTV_LIVE;
}

const char *rbtv_esporte(int sportType) {
  switch (sportType) {
    case 1: return "Football";
    case 2: return "Basketball";
    case 3: return "Tennis";
    case 4: return "Baseball";
    case 6: return "Cricket";
    case 7: return "Moto";
    case 8: return "Rugby";
    case 9: return "American Football";
    case 10: return "Aussie Rules";
    case 11: return "Hockey";
    case 12: return "Badminton";
    case 13: return "Volleyball";
    case 14: return "Fighting";
    case 15: return "Cycling";
    case 16: return "Handball";
    case 17: return "Golf";
    case 18: return "Darts";
    case 19: return "Athletics";
    default: return "Other";
  }
}

const char *rbtv_liga_id(int sportType) {
  switch (sportType) {
    case 1: return "rbtv/football";
    case 2: return "rbtv/basketball";
    case 3: return "rbtv/tennis";
    case 4: return "rbtv/baseball";
    case 6: return "rbtv/cricket";
    case 7: return "rbtv/moto";
    case 8: return "rbtv/rugby";
    case 9: return "rbtv/am-football";
    case 10: return "rbtv/aussie-rules";
    case 11: return "rbtv/hockey";
    case 12: return "rbtv/badminton";
    case 13: return "rbtv/volleyball";
    case 14: return "rbtv/fighting";
    case 15: return "rbtv/cycling";
    case 16: return "rbtv/handball";
    case 17: return "rbtv/golf";
    case 18: return "rbtv/darts";
    case 19: return "rbtv/athletics";
    default: return "rbtv/other";
  }
}

void rbtv_games_limpar(RbtvGames *g) {
  if (!g) return;
  free(g->games);
  g->games = NULL;
  g->n = 0;
}

void rbtv_streams_limpar(RbtvStreams *s) {
  if (!s) return;
  free(s->streams);
  s->streams = NULL;
  s->n = 0;
}

// ------------------------------------------------------------------ protobuf

typedef struct { const unsigned char *p, *end; } Pb;

static int pb_varint(Pb *b, unsigned long long *out) {
  unsigned long long v = 0;
  int shift = 0;
  while (b->p < b->end) {
    unsigned char c = *b->p++;
    v |= (unsigned long long)(c & 0x7f) << shift;
    if (!(c & 0x80)) { *out = v; return 1; }
    shift += 7;
    if (shift > 63) return 0;
  }
  return 0;
}

static int pb_tag(Pb *b, unsigned *field, unsigned *wire) {
  unsigned long long v;
  if (!pb_varint(b, &v)) return 0;
  *field = (unsigned)(v >> 3);
  *wire = (unsigned)(v & 7);
  return 1;
}

static int pb_bytes(Pb *b, const unsigned char **data, size_t *len) {
  unsigned long long n;
  if (!pb_varint(b, &n)) return 0;
  if (n > (unsigned long long)(b->end - b->p)) return 0;
  *data = b->p;
  *len = (size_t)n;
  b->p += n;
  return 1;
}

static int pb_skip(Pb *b, unsigned wire) {
  unsigned long long v;
  const unsigned char *d;
  size_t n;
  switch (wire) {
    case 0: return pb_varint(b, &v);
    case 1: if (b->end - b->p < 8) return 0; b->p += 8; return 1;
    case 2: return pb_bytes(b, &d, &n);
    case 5: if (b->end - b->p < 4) return 0; b->p += 4; return 1;
    default: return 0;
  }
}

static void copia(char *dst, size_t n, const unsigned char *s, size_t len) {
  if (!n) return;
  if (!s) { dst[0] = 0; return; }
  if (len >= n) len = n - 1;
  memcpy(dst, s, len);
  dst[len] = 0;
}

// A map<int32, string> entry: 1 = language, 2 = name. Language 0 (or the first) wins.
static void pb_name_map(const unsigned char *d, size_t n, char *out, size_t on) {
  Pb b = {d, d + n};
  int key = 0;
  char first[128] = "";
  if (on) out[0] = 0;
  while (b.p < b.end) {
    unsigned f, w;
    if (!pb_tag(&b, &f, &w)) break;
    if (f == 1 && w == 0) {
      unsigned long long k;
      if (!pb_varint(&b, &k)) break;
      key = (int)k;
    } else if (f == 2 && w == 2) {
      const unsigned char *s;
      size_t l;
      if (!pb_bytes(&b, &s, &l)) break;
      if (!first[0]) copia(first, sizeof first, s, l);
      if (key == 0) copia(out, on, s, l);
    } else if (!pb_skip(&b, w)) break;
  }
  if (on && !out[0]) copia(out, on, (const unsigned char *)first, strlen(first));
}

static void parse_league(const unsigned char *d, size_t n, char *name, size_t nn, char *logo, size_t nl) {
  Pb b = {d, d + n};
  if (nn) name[0] = 0;
  if (nl) logo[0] = 0;
  while (b.p < b.end) {
    unsigned f, w;
    if (!pb_tag(&b, &f, &w)) break;
    if (f == 3 && w == 2) {
      const unsigned char *s;
      size_t l;
      if (!pb_bytes(&b, &s, &l)) break;
      char tmp[128] = "";
      pb_name_map(s, l, tmp, sizeof tmp);
      if (tmp[0] && (!name[0] || nn == 0)) copia(name, nn, (const unsigned char *)tmp, strlen(tmp));
    } else if (f == 4 && w == 2) {
      const unsigned char *s;
      size_t l;
      if (!pb_bytes(&b, &s, &l)) break;
      copia(logo, nl, s, l);
    } else if (!pb_skip(&b, w)) break;
  }
}

static void parse_team(const unsigned char *d, size_t n, char *name, size_t nn, char *logo, size_t nl) {
  Pb b = {d, d + n};
  if (nn) name[0] = 0;
  if (nl) logo[0] = 0;
  while (b.p < b.end) {
    unsigned f, w;
    if (!pb_tag(&b, &f, &w)) break;
    if (f == 3 && w == 2) {
      const unsigned char *s;
      size_t l;
      if (!pb_bytes(&b, &s, &l)) break;
      char tmp[128] = "";
      pb_name_map(s, l, tmp, sizeof tmp);
      if (tmp[0]) copia(name, nn, (const unsigned char *)tmp, strlen(tmp));
    } else if (f == 4 && w == 2) {
      const unsigned char *s;
      size_t l;
      if (!pb_bytes(&b, &s, &l)) break;
      copia(logo, nl, s, l);
    } else if (!pb_skip(&b, w)) break;
  }
}

static void parse_contender(const unsigned char *d, size_t n, char *name, size_t nn, char *logo, size_t nl) {
  Pb b = {d, d + n};
  if (nn) name[0] = 0;
  if (nl) logo[0] = 0;
  while (b.p < b.end) {
    unsigned f, w;
    if (!pb_tag(&b, &f, &w)) break;
    if (f == 2 && w == 2) {
      const unsigned char *s;
      size_t l;
      if (!pb_bytes(&b, &s, &l)) break;
      copia(name, nn, s, l);
    } else if (f == 10 && w == 2) {
      const unsigned char *s;
      size_t l;
      if (!pb_bytes(&b, &s, &l)) break;
      char tn[128] = "", tl[512] = "";
      parse_team(s, l, tn, sizeof tn, tl, sizeof tl);
      if (!name[0] && tn[0]) copia(name, nn, (const unsigned char *)tn, strlen(tn));
      if (tl[0]) copia(logo, nl, (const unsigned char *)tl, strlen(tl));
    } else if (!pb_skip(&b, w)) break;
  }
}

static int parse_match(const unsigned char *d, size_t n, RbtvGame *g) {
  Pb b = {d, d + n};
  memset(g, 0, sizeof *g);
  while (b.p < b.end) {
    unsigned f, w;
    if (!pb_tag(&b, &f, &w)) break;
    if (f == 1 && w == 0) {
      unsigned long long v;
      if (!pb_varint(&b, &v)) break;
      g->matchId = (long long)v;
    } else if (f == 2 && w == 0) {
      unsigned long long v;
      if (!pb_varint(&b, &v)) break;
      g->sportType = (int)v;
    } else if (f == 3 && w == 0) {
      unsigned long long v;
      if (!pb_varint(&b, &v)) break;
      g->startMs = (long long)v;
    } else if (f == 4 && w == 0) {
      unsigned long long v;
      if (!pb_varint(&b, &v)) break;
      g->status = (int)v;
    } else if (f == 10 && w == 2) {
      const unsigned char *s;
      size_t l;
      if (!pb_bytes(&b, &s, &l)) break;
      parse_league(s, l, g->leagueName, sizeof g->leagueName, g->leagueLogo, sizeof g->leagueLogo);
    } else if (f == 20 && w == 2) {
      const unsigned char *s;
      size_t l;
      if (!pb_bytes(&b, &s, &l)) break;
      parse_contender(s, l, g->homeName, sizeof g->homeName, g->homeLogo, sizeof g->homeLogo);
    } else if (f == 21 && w == 2) {
      const unsigned char *s;
      size_t l;
      if (!pb_bytes(&b, &s, &l)) break;
      parse_contender(s, l, g->awayName, sizeof g->awayName, g->awayLogo, sizeof g->awayLogo);
    } else if (f == 22 && w == 0) {
      unsigned long long v;
      if (!pb_varint(&b, &v)) break;
      g->homeScore = (int)v;
      g->hasScore = 1;
    } else if (f == 23 && w == 0) {
      unsigned long long v;
      if (!pb_varint(&b, &v)) break;
      g->awayScore = (int)v;
      g->hasScore = 1;
    } else if (f == 30 && w == 2) {
      const unsigned char *s;
      size_t l;
      if (!pb_bytes(&b, &s, &l)) break;
      if (!g->homeName[0] && !g->awayName[0]) {
        char cn[128] = "", cl[512] = "";
        parse_contender(s, l, cn, sizeof cn, cl, sizeof cl);
        if (cn[0]) {
          if (!g->homeName[0]) {
            copia(g->homeName, sizeof g->homeName, (const unsigned char *)cn, strlen(cn));
            copia(g->homeLogo, sizeof g->homeLogo, (const unsigned char *)cl, strlen(cl));
          } else if (!g->awayName[0]) {
            copia(g->awayName, sizeof g->awayName, (const unsigned char *)cn, strlen(cn));
            copia(g->awayLogo, sizeof g->awayLogo, (const unsigned char *)cl, strlen(cl));
          }
        }
      }
    } else if (!pb_skip(&b, w)) break;
  }
  return g->matchId != 0;
}

static void parse_header(const unsigned char *d, size_t n, char *key, size_t kn, char *val, size_t vn) {
  Pb b = {d, d + n};
  if (kn) key[0] = 0;
  if (vn) val[0] = 0;
  while (b.p < b.end) {
    unsigned f, w;
    if (!pb_tag(&b, &f, &w)) break;
    if (f == 1 && w == 2) {
      const unsigned char *s;
      size_t l;
      if (!pb_bytes(&b, &s, &l)) break;
      copia(key, kn, s, l);
    } else if (f == 2 && w == 2) {
      const unsigned char *s;
      size_t l;
      if (!pb_bytes(&b, &s, &l)) break;
      copia(val, vn, s, l);
    } else if (!pb_skip(&b, w)) break;
  }
}

static int parse_stream(const unsigned char *d, size_t n, RbtvStream *s) {
  Pb b = {d, d + n};
  memset(s, 0, sizeof *s);
  while (b.p < b.end) {
    unsigned f, w;
    if (!pb_tag(&b, &f, &w)) break;
    if (f == 1 && w == 0) {
      unsigned long long v;
      if (!pb_varint(&b, &v)) break;
      s->streamId = (long long)v;
    } else if (f == 3 && w == 2) {
      const unsigned char *p;
      size_t l;
      if (!pb_bytes(&b, &p, &l)) break;
      copia(s->name, sizeof s->name, p, l);
    } else if (f == 4 && w == 2) {
      const unsigned char *p;
      size_t l;
      if (!pb_bytes(&b, &p, &l)) break;
      copia(s->url, sizeof s->url, p, l);
    } else if (f == 8 && w == 0) {
      unsigned long long v;
      if (!pb_varint(&b, &v)) break;
      s->priority = (int)v;
    } else if (f == 9 && w == 0) {
      unsigned long long v;
      if (!pb_varint(&b, &v)) break;
      s->siteType = (int)v;
    } else if (f == 20 && w == 2) {
      const unsigned char *p;
      size_t l;
      if (!pb_bytes(&b, &p, &l)) break;
      char k[64] = "", v[256] = "";
      parse_header(p, l, k, sizeof k, v, sizeof v);
      if (k[0] && v[0]) {
        size_t used = strlen(s->headers);
        snprintf(s->headers + used, sizeof s->headers - used, "%s: %s\r\n", k, v);
      }
    } else if (!pb_skip(&b, w)) break;
  }
  return s->streamId != 0 || s->url[0] != 0;
}

static int parse_stream_resp(const unsigned char *d, size_t n, RbtvStream *s) {
  Pb b = {d, d + n};
  while (b.p < b.end) {
    unsigned f, w;
    if (!pb_tag(&b, &f, &w)) break;
    if (f == 2 && w == 2) {
      const unsigned char *p;
      size_t l;
      if (!pb_bytes(&b, &p, &l)) break;
      return parse_stream(p, l, s);
    }
    if (!pb_skip(&b, w)) break;
  }
  return 0;
}

// PBResponse field 10 = data.
static int response_data(const unsigned char *d, size_t n, const unsigned char **out, size_t *on) {
  Pb b = {d, d + n};
  *out = NULL;
  *on = 0;
  while (b.p < b.end) {
    unsigned f, w;
    if (!pb_tag(&b, &f, &w)) break;
    if (f == 10 && w == 2) {
      const unsigned char *p;
      size_t l;
      if (!pb_bytes(&b, &p, &l)) break;
      *out = p;
      *on = l;
    } else if (!pb_skip(&b, w)) break;
  }
  return *out != NULL;
}

// PBBodySignatureResp field 1 = map entries {1: key, 2: value}; kv[100] is the version token.
static void parse_signature(const unsigned char *d, size_t n, char *version, size_t vn) {
  Pb b = {d, d + n};
  if (vn) version[0] = 0;
  while (b.p < b.end) {
    unsigned f, w;
    if (!pb_tag(&b, &f, &w)) break;
    if (f == 1 && w == 2) {
      const unsigned char *p;
      size_t l;
      if (!pb_bytes(&b, &p, &l)) break;
      Pb e = {p, p + l};
      int key = 0;
      char val[128] = "";
      while (e.p < e.end) {
        unsigned ef, ew;
        if (!pb_tag(&e, &ef, &ew)) break;
        if (ef == 1 && ew == 0) {
          unsigned long long k;
          if (!pb_varint(&e, &k)) break;
          key = (int)k;
        } else if (ef == 2 && ew == 2) {
          const unsigned char *s;
          size_t sl;
          if (!pb_bytes(&e, &s, &sl)) break;
          copia(val, sizeof val, s, sl);
        } else if (!pb_skip(&e, ew)) break;
      }
      if (key == 100 && val[0]) copia(version, vn, (const unsigned char *)val, strlen(val));
    } else if (!pb_skip(&b, w)) break;
  }
}

// ------------------------------------------------------------------ HTTP

static char *rbtv_get(const char *url, size_t *n_out) {
  static const char *cabs[] = {
    "user-agent: " RBTV_UA,
    "origin: " RBTV_ORIGIN,
    "referer: " RBTV_REFERER,
    NULL
  };
  RedePedido p;
  RedeResposta r;
  char *body;
  memset(&p, 0, sizeof p);
  memset(&r, 0, sizeof r);
  p.url = url;
  p.cabecalhos = cabs;
  p.prazo_ms = 20000;
  p.seguir = 1;
  p.max_bytes = 4u * 1024u * 1024u;
  if (!rede_pedir(&p, &r)) { rede_resposta_limpar(&r); return NULL; }
  if (r.status < 200 || r.status >= 300) { rede_resposta_limpar(&r); return NULL; }
  body = r.corpo;
  r.corpo = NULL;
  if (n_out) *n_out = r.n_corpo;
  rede_resposta_limpar(&r);
  return body;
}

static pthread_mutex_t g_versao_lock = PTHREAD_MUTEX_INITIALIZER;
static char g_versao[128];
static time_t g_versao_em;

static void rbtv_versao(char *out, size_t n) {
  time_t agora = time(NULL);
  pthread_mutex_lock(&g_versao_lock);
  if (!g_versao[0] || agora - g_versao_em > 300) {
    size_t nb = 0;
    char *body = rbtv_get(RBTV_API "/api/common/bs/home?sportType=1", &nb);
    if (body) {
      const unsigned char *data;
      size_t nd;
      if (response_data((const unsigned char *)body, nb, &data, &nd)) {
        char v[128] = "";
        parse_signature(data, nd, v, sizeof v);
        if (v[0]) {
          snprintf(g_versao, sizeof g_versao, "%s", v);
          g_versao_em = agora;
        }
      }
      free(body);
    }
  }
  snprintf(out, n, "%s", g_versao);
  pthread_mutex_unlock(&g_versao_lock);
}

// ------------------------------------------------------------------ stream URL

void rbtv_rot47(const char *in, char *out, size_t n) {
  size_t i = 0;
  if (!n) return;
  for (; in && in[i] && i + 1 < n; i++) {
    unsigned char c = (unsigned char)in[i];
    out[i] = (c >= 33 && c <= 126) ? (char)(((c + 14) % 94) + 33) : (char)c;
  }
  out[i] = 0;
}

int rbtv_url_decodificar(const char *raw, char *out, size_t n) {
  char tmp[2048];
  size_t len;
  if (!n) return 0;
  out[0] = 0;
  if (!raw) return 0;
  rbtv_rot47(raw, tmp, sizeof tmp);
  len = strlen(tmp);
  if (len <= 8) return 0;
  snprintf(out, n, "%s", tmp + 8);
  return out[0] != 0;
}

// ------------------------------------------------------------------ live games

static int tem_stream(const long long *ids, int n, long long id) {
  int i;
  for (i = 0; i < n; i++) if (ids[i] == id) return 1;
  return 0;
}

int rbtv_ao_vivo(RbtvGames *out) {
  char ver[128];
  RbtvGame *todos = NULL;
  int n = 0, cap = 0, i;
  long long *comStream = NULL;
  int nStream = 0, capStream = 0;
  if (!out) return 0;
  out->games = NULL;
  out->n = 0;
  rbtv_versao(ver, sizeof ver);
  if (!ver[0]) return 0;
  for (i = 0; i < (int)(sizeof RBTV_ESPORTES / sizeof RBTV_ESPORTES[0]); i++) {
    char url[512];
    size_t nb = 0;
    char *body;
    Pb b;
    snprintf(url, sizeof url, RBTV_API "/sfver%s/api/match/live?language=0&sportType=%d&stream=true", ver, RBTV_ESPORTES[i]);
    body = rbtv_get(url, &nb);
    if (!body) continue;
    b.p = (const unsigned char *)body;
    b.end = b.p + nb;
    while (b.p < b.end) {
      unsigned f, w;
      if (!pb_tag(&b, &f, &w)) break;
      if (f == 1 && w == 2) {
        const unsigned char *p;
        size_t l;
        if (!pb_bytes(&b, &p, &l)) break;
        RbtvGame g;
        if (parse_match(p, l, &g)) {
          if (n == cap) {
            int nc = cap ? cap * 2 : 64;
            RbtvGame *ng = (RbtvGame *)realloc(todos, (size_t)nc * sizeof *ng);
            if (!ng) break;
            todos = ng;
            cap = nc;
          }
          todos[n++] = g;
        }
      } else if (f == 2 && w == 2) {
        const unsigned char *p;
        size_t l;
        if (!pb_bytes(&b, &p, &l)) break;
        // A stream entry's matchId (field 50) marks that the match has a stream.
        {
          Pb sb = {p, p + l};
          while (sb.p < sb.end) {
            unsigned sf, sw;
            if (!pb_tag(&sb, &sf, &sw)) break;
            if (sf == 50 && sw == 0) {
              unsigned long long mid;
              if (!pb_varint(&sb, &mid)) break;
              if (mid) {
                if (nStream == capStream) {
                  int nc = capStream ? capStream * 2 : 64;
                  long long *ni = (long long *)realloc(comStream, (size_t)nc * sizeof *ni);
                  if (!ni) break;
                  comStream = ni;
                  capStream = nc;
                }
                comStream[nStream++] = (long long)mid;
              }
            } else if (!pb_skip(&sb, sw)) break;
          }
        }
      } else if (!pb_skip(&b, w)) break;
    }
    free(body);
  }
  // Distinct by matchId, with stream availability merged in.
  {
    RbtvGame *fim = (RbtvGame *)malloc((size_t)(n ? n : 1) * sizeof *fim);
    int m = 0;
    if (!fim) { free(todos); free(comStream); return 0; }
    for (i = 0; i < n; i++) {
      int j, dup = 0;
      for (j = 0; j < m; j++) if (fim[j].matchId == todos[i].matchId) { dup = 1; break; }
      if (dup) continue;
      todos[i].hasStream = tem_stream(comStream, nStream, todos[i].matchId);
      fim[m++] = todos[i];
    }
    free(todos);
    free(comStream);
    out->games = fim;
    out->n = m;
  }
  return out->n;
}

static int cmp_stream(const void *a, const void *b) {
  const RbtvStream *x = (const RbtvStream *)a;
  const RbtvStream *y = (const RbtvStream *)b;
  if (x->priority != y->priority) return y->priority - x->priority;
  return x->streamId < y->streamId ? -1 : x->streamId > y->streamId ? 1 : 0;
}

int rbtv_streams(const RbtvGame *game, RbtvStreams *out) {
  char ver[128], url[1024];
  size_t nb = 0;
  char *body;
  RbtvStream *lista = NULL;
  int n = 0, cap = 0, i;
  if (!out) return 0;
  out->streams = NULL;
  out->n = 0;
  if (!game) return 0;
  rbtv_versao(ver, sizeof ver);
  if (!ver[0]) return 0;
  snprintf(url, sizeof url, RBTV_API "/sfver%s/api/match/detail?matchId=%lld&language=0&sportType=%d&stream=true",
           ver, game->matchId, game->sportType);
  body = rbtv_get(url, &nb);
  if (!body) return 0;
  {
    Pb b;
    b.p = (const unsigned char *)body;
    b.end = b.p + nb;
    while (b.p < b.end) {
      unsigned f, w;
      if (!pb_tag(&b, &f, &w)) break;
      if (f == 2 && w == 2) {
        const unsigned char *p;
        size_t l;
        if (!pb_bytes(&b, &p, &l)) break;
        RbtvStream s;
        if (parse_stream(p, l, &s)) {
          if (n == cap) {
            int nc = cap ? cap * 2 : 8;
            RbtvStream *ns = (RbtvStream *)realloc(lista, (size_t)nc * sizeof *ns);
            if (!ns) break;
            lista = ns;
            cap = nc;
          }
          lista[n++] = s;
        }
      } else if (!pb_skip(&b, w)) break;
    }
  }
  free(body);
  // Resolve each stream's URL through the stream detail endpoint.
  {
    RbtvStream *fim = (RbtvStream *)malloc((size_t)(n ? n : 1) * sizeof *fim);
    int m = 0;
    if (!fim) { free(lista); return 0; }
    for (i = 0; i < n; i++) {
      char surl[1024];
      size_t snb = 0;
      char *sbody;
      snprintf(surl, sizeof surl,
               RBTV_API "/api/stream/detail?matchId=%lld&sportType=%d&streamId=%lld&siteType=%d&continent=EU&country=GB&digit=snd",
               game->matchId, game->sportType, lista[i].streamId, lista[i].siteType);
      sbody = rbtv_get(surl, &snb);
      if (!sbody) continue;
      {
        RbtvStream r;
        if (parse_stream_resp((const unsigned char *)sbody, snb, &r)) {
          char decoded[2048];
          if (rbtv_url_decodificar(r.url, decoded, sizeof decoded)) {
            RbtvStream o = lista[i];
            if (r.name[0]) snprintf(o.name, sizeof o.name, "%s", r.name);
            snprintf(o.url, sizeof o.url, "%s", decoded);
            /* The CDN requires the RBTV request headers even when stream detail
               supplies no per-stream headers. Keep any provided overrides last. */
            snprintf(o.headers, sizeof o.headers,
                     "User-Agent: %s\r\nOrigin: %s\r\nReferer: %s\r\n%s",
                     RBTV_UA, RBTV_ORIGIN, RBTV_REFERER, r.headers);
            fim[m++] = o;
          }
        }
      }
      free(sbody);
    }
    free(lista);
    if (m > 1) qsort(fim, (size_t)m, sizeof *fim, cmp_stream);
    out->streams = fim;
    out->n = m;
  }
  return out->n;
}

// ------------------------------------------------------------------ ad blocking

static const char *const RBTV_AD_EXTRA[] = {
  "ad-maven.com", "admaven.com", "mbridge.com", "mintegral.com", "mintegral.net", NULL
};

typedef struct { char **slots; size_t cap; size_t n; } HostSet;

static pthread_mutex_t g_ad_lock = PTHREAD_MUTEX_INITIALIZER;
static HostSet g_ad;

static unsigned long host_hash(const char *s) {
  unsigned long h = 2166136261UL;
  for (; *s; s++) { h ^= (unsigned char)*s; h *= 16777619UL; h &= 0xffffffffUL; }
  return h;
}

static int hostset_add(HostSet *hs, const char *host) {
  size_t i;
  if (!hs->cap) return 0;
  i = host_hash(host) & (hs->cap - 1);
  while (hs->slots[i]) {
    if (!strcmp(hs->slots[i], host)) return 1;
    i = (i + 1) & (hs->cap - 1);
  }
  hs->slots[i] = strdup(host);
  if (!hs->slots[i]) return 0;
  hs->n++;
  return 1;
}

static int hostset_has(const HostSet *hs, const char *host) {
  size_t i;
  if (!hs->cap || !hs->slots) return 0;
  i = host_hash(host) & (hs->cap - 1);
  while (hs->slots[i]) {
    if (!strcmp(hs->slots[i], host)) return 1;
    i = (i + 1) & (hs->cap - 1);
  }
  return 0;
}

static void hostset_free(HostSet *hs) {
  size_t i;
  if (hs->slots) {
    for (i = 0; i < hs->cap; i++) free(hs->slots[i]);
    free(hs->slots);
  }
  memset(hs, 0, sizeof *hs);
}

static int host_extra(const char *h) {
  int i;
  for (i = 0; RBTV_AD_EXTRA[i]; i++) {
    const char *d = RBTV_AD_EXTRA[i];
    size_t dl = strlen(d);
    size_t hl = strlen(h);
    if (hl == dl && !strcmp(h, d)) return 1;
    if (hl > dl && h[hl - dl - 1] == '.' && !strcmp(h + hl - dl, d)) return 1;
  }
  return 0;
}

static void host_lower(const char *in, char *out, size_t n) {
  size_t i = 0;
  if (!n) return;
  for (; in && in[i] && i + 1 < n; i++) out[i] = (char)tolower((unsigned char)in[i]);
  out[i] = 0;
  while (i > 0 && out[i - 1] == '.') out[--i] = 0;
}

static int host_blocked_locked(const char *h) {
  char part[256];
  size_t len = strlen(h);
  if (len == 0 || len >= sizeof part) return 0;
  memcpy(part, h, len + 1);
  for (;;) {
    char *dot;
    if (hostset_has(&g_ad, part)) return 1;
    dot = strchr(part, '.');
    if (!dot) break;
    memmove(part, dot + 1, strlen(dot + 1) + 1);
  }
  return 0;
}

int rbtv_adblock_pronto(void) {
  int r;
  pthread_mutex_lock(&g_ad_lock);
  r = g_ad.n > 0;
  pthread_mutex_unlock(&g_ad_lock);
  return r;
}

int rbtv_adblock_bloqueado(const char *host) {
  char h[256];
  int r;
  if (!host) return 0;
  host_lower(host, h, sizeof h);
  if (!h[0]) return 0;
  if (host_extra(h)) return 1;
  pthread_mutex_lock(&g_ad_lock);
  r = host_blocked_locked(h);
  pthread_mutex_unlock(&g_ad_lock);
  return r;
}

int rbtv_adblock_url_bloqueada(const char *url) {
  const char *p, *fim, *at = NULL, *q;
  char host[256];
  size_t k;
  if (!url) return 0;
  p = strstr(url, "://");
  if (!p) return 0;
  p += 3;
  fim = p + strcspn(p, "/?#");
  for (q = p; q < fim; q++) if (*q == '@') at = q;
  if (at) p = at + 1;
  if (p < fim && *p == '[') {
    const char *close = memchr(p, ']', (size_t)(fim - p));
    if (close) fim = close + 1;
  } else {
    const char *colon = memchr(p, ':', (size_t)(fim - p));
    if (colon) fim = colon;
  }
  k = (size_t)(fim - p);
  if (k == 0 || k >= sizeof host) return 0;
  memcpy(host, p, k);
  host[k] = 0;
  return rbtv_adblock_bloqueado(host);
}

int rbtv_adblock_iniciar(void) {
  RedePedido p;
  RedeResposta r;
  HostSet novo;
  char *line;
  size_t cap = 1u << 18;
  memset(&p, 0, sizeof p);
  memset(&r, 0, sizeof r);
  memset(&novo, 0, sizeof novo);
  p.url = RBTV_HOSTS_URL;
  p.prazo_ms = 30000;
  p.seguir = 1;
  p.max_bytes = 8u * 1024u * 1024u;
  if (!rede_pedir(&p, &r)) { rede_resposta_limpar(&r); return 0; }
  if (r.status < 200 || r.status >= 300 || !r.corpo) { rede_resposta_limpar(&r); return 0; }
  novo.slots = (char **)calloc(cap, sizeof *novo.slots);
  if (!novo.slots) { rede_resposta_limpar(&r); return 0; }
  novo.cap = cap;
  line = r.corpo;
  while (line && *line) {
    char *nl = strchr(line, '\n');
    char *hash;
    char *tok, *next;
    if (nl) *nl = 0;
    hash = strchr(line, '#');
    if (hash) *hash = 0;
    tok = line;
    while (*tok == ' ' || *tok == '\t' || *tok == '\r') tok++;
    next = tok;
    while (*next && *next != ' ' && *next != '\t' && *next != '\r') next++;
    if (*next) {
      *next++ = 0;
      if (!strcmp(tok, "0.0.0.0") || !strcmp(tok, "127.0.0.1") || !strcmp(tok, "::") || !strcmp(tok, "::1")) {
        for (;;) {
          char host[256];
          char *h = next;
          char *e;
          while (*h == ' ' || *h == '\t' || *h == '\r') h++;
          if (!*h) break;
          e = h;
          while (*e && *e != ' ' && *e != '\t' && *e != '\r') e++;
          if (*e) *e++ = 0;
          next = e;
          host_lower(h, host, sizeof host);
          if (!host[0] || !strchr(host, '.')) continue;
          if (!strcmp(host, "localhost.localdomain") || !strcmp(host, "local") ||
              !strcmp(host, "broadcasthost") || !strcmp(host, "ip6-localhost") ||
              !strcmp(host, "ip6-loopback") || !strcmp(host, "localhost")) continue;
          hostset_add(&novo, host);
        }
      }
    }
    line = nl ? nl + 1 : NULL;
  }
  rede_resposta_limpar(&r);
  if (novo.n > 0) {
    pthread_mutex_lock(&g_ad_lock);
    hostset_free(&g_ad);
    g_ad = novo;
    pthread_mutex_unlock(&g_ad_lock);
  } else {
    hostset_free(&novo);
  }
  return rbtv_adblock_pronto();
}
