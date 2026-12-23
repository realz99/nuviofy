// RBTV+ live games (the RBTV+ Android app's live-match feed) and StevenBlack hosts ad
// blocking. See RBTV-LIVE-GAMES.md for the protocol and the APK audit.
#ifndef NV_RBTV_H
#define NV_RBTV_H

#include <stddef.h>

#define RBTV_SOURCE_ID "rbtv:live"
#define RBTV_SOURCE_NAME "RBTV+"

typedef struct {
  long long matchId;
  int sportType;
  char leagueName[128];
  char leagueLogo[512];
  char homeName[128], awayName[128];
  char homeLogo[512], awayLogo[512];
  int homeScore, awayScore, hasScore;
  int status;
  long long startMs;
  int hasStream;
} RbtvGame;

typedef struct {
  long long streamId;
  int siteType, priority;
  char name[128];
  char url[2048];
  char headers[1024]; /* "Name: value\r\n..." for the player */
} RbtvStream;

typedef struct { RbtvGame *games; int n; } RbtvGames;
typedef struct { RbtvStream *streams; int n; } RbtvStreams;

enum { RBTV_PRE = 0, RBTV_LIVE = 1, RBTV_POST = 2, RBTV_OFF = 3 };

int rbtv_estado(const RbtvGame *g);
const char *rbtv_esporte(int sportType);
const char *rbtv_liga_id(int sportType);
void rbtv_games_limpar(RbtvGames *g);
void rbtv_streams_limpar(RbtvStreams *s);

/* Every live and upcoming game the feed lists, across all its sports. Blocking: call from a worker. */
int rbtv_ao_vivo(RbtvGames *out);
/* The playable streams of one game (match detail + stream detail, ROT47 decoded). Blocking. */
int rbtv_streams(const RbtvGame *game, RbtvStreams *out);

void rbtv_rot47(const char *in, char *out, size_t n);
int rbtv_url_decodificar(const char *raw, char *out, size_t n);

/* StevenBlack hosts list + the AdMaven/MBridge/Mintegral domains the RBtv++ app bundles. */
int rbtv_adblock_iniciar(void); /* blocking fetch + parse; call from a worker */
int rbtv_adblock_pronto(void);
int rbtv_adblock_bloqueado(const char *host);
int rbtv_adblock_url_bloqueada(const char *url);

#endif
