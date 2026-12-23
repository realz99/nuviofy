#include "rbtvui.h"
#include "gfx.h"
#include "text.h"
#include "layout.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Network work never runs on the render thread. The worker publishes one result
 * under the lock; only the render thread owns the visible lists. */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static RbtvGames pendingGames, games;
static RbtvStreams pendingStreams, streams;
static int pendingKind, busy, mode, focus, scroll, chosen, leave, play;
static unsigned generation;
static Uint32 refreshed;

typedef struct { int kind; unsigned generation; RbtvGame game; } Request;
static void *fetch(void *arg) {
  Request *q = (Request *)arg;
  RbtvGames g = {0}; RbtvStreams s = {0};
  if (q->kind == 1) rbtv_ao_vivo(&g);
  else rbtv_streams(&q->game, &s);
  pthread_mutex_lock(&lock);
  if (q->generation == generation) {
    if (q->kind == 1) { rbtv_games_limpar(&pendingGames); pendingGames = g; g.games = NULL; }
    else { rbtv_streams_limpar(&pendingStreams); pendingStreams = s; s.streams = NULL; }
    pendingKind = q->kind;
  }
  pthread_mutex_unlock(&lock);
  rbtv_games_limpar(&g); rbtv_streams_limpar(&s); free(q);
  return NULL;
}
static void start(int kind) {
  pthread_t thread;
  Request *q = (Request *)calloc(1, sizeof *q);
  if (!q) return;
  q->kind = kind;
  pthread_mutex_lock(&lock);
  q->generation = generation;
  if (kind == 2 && chosen >= 0 && chosen < games.n) q->game = games.games[chosen];
  pthread_mutex_unlock(&lock);
  busy = kind;
  if (pthread_create(&thread, NULL, fetch, q)) { busy = 0; free(q); return; }
  pthread_detach(thread);
}
void rbtvui_abrir(void) {
  pthread_mutex_lock(&lock);
  generation++;
  pendingKind = 0;
  rbtv_games_limpar(&pendingGames); rbtv_streams_limpar(&pendingStreams);
  pthread_mutex_unlock(&lock);
  rbtv_games_limpar(&games); rbtv_streams_limpar(&streams);
  mode = focus = scroll = leave = play = 0; chosen = -1; refreshed = 0;
  start(1);
}
void rbtvui_atualizar(Uint32 agora) {
  pthread_mutex_lock(&lock);
  if (pendingKind == 1) {
    rbtv_games_limpar(&games); games = pendingGames; pendingGames.games = NULL; pendingGames.n = 0;
    focus = scroll = 0; refreshed = agora; busy = 0;
  } else if (pendingKind == 2) {
    rbtv_streams_limpar(&streams); streams = pendingStreams; pendingStreams.streams = NULL; pendingStreams.n = 0;
    mode = 1; focus = scroll = 0; busy = 0;
  }
  pendingKind = 0;
  pthread_mutex_unlock(&lock);
  if (!busy && mode == 0 && refreshed && agora - refreshed > 30000) start(1);
}
void rbtvui_evento(const SDL_Event *e) {
  if (e->type != SDL_KEYDOWN) return;
  SDL_Keycode k = e->key.keysym.sym;
  int n = mode ? streams.n : games.n;
  if (k == SDLK_AC_BACK || k == SDLK_ESCAPE || k == SDLK_BACKSPACE || k == SDLK_DELETE) {
    if (mode) { mode = 0; focus = chosen >= 0 ? chosen : 0; scroll = focus > 7 ? focus - 7 : 0; }
    else leave = 1;
    return;
  }
  if (k == SDLK_UP && focus > 0) focus--;
  if (k == SDLK_DOWN && focus + 1 < n) focus++;
  if (focus < scroll) scroll = focus;
  if (focus >= scroll + 8) scroll = focus - 7;
  if (k == SDLK_RETURN || k == SDLK_KP_ENTER) {
    if (busy || focus < 0 || focus >= n) return;
    if (!mode) { chosen = focus; start(2); }
    else play = 1;
  }
}
int rbtvui_quer_sair(void) { int v = leave; leave = 0; return v; }
int rbtvui_tocar(RbtvGame *game, RbtvStream *stream) {
  if (!play || chosen < 0 || chosen >= games.n || focus < 0 || focus >= streams.n) return 0;
  play = 0; *game = games.games[chosen]; *stream = streams.streams[focus]; return 1;
}
static void line(const char *s, float x, float y, int selected, int small) {
  TxtLinha t = txt_linha(small ? TXT_CAPTION : TXT_BODY, s,
                        selected ? 28 : 234, selected ? 28 : 234, selected ? 32 : 238, 255);
  txt_desenhar(t, x, y);
}
void rbtvui_desenhar(void) {
  const float x = 90.0f, top = 105.0f, width = NV_TELA_W - 180.0f;
  gfx_cor((GfxRect){0, 0, NV_TELA_W, NV_TELA_H}, 0, .045f, .05f, .07f, 1);
  gfx_icone((GfxRect){x, 33, 58, 58}, "rbtv", 1, 1, 1, 1);
  line(mode ? "RBTV+  /  Escolha a transmissão" : "RBTV+  /  Jogos ao vivo", x + 75, 43, 0, 0);
  if (busy) line(mode ? "Buscando transmissões…" : "Atualizando jogos…", x, top, 0, 0);
  else if (!(mode ? streams.n : games.n)) line(mode ? "Nenhuma transmissão disponível" : "Nenhum jogo disponível agora", x, top, 0, 0);
  for (int row = 0; row < 8; row++) {
    int i = scroll + row, n = mode ? streams.n : games.n;
    if (i >= n) break;
    float y = top + row * 100.0f;
    int selected = i == focus;
    if (selected) gfx_cor((GfxRect){x - 15, y - 10, width, 88}, .14f, .98f, .79f, .18f, 1);
    if (mode) {
      char label[180];
      snprintf(label, sizeof label, "%d. %s", i + 1, streams.streams[i].name[0] ? streams.streams[i].name : "Transmissão");
      line(label, x, y, selected, 0);
      line("HLS direto  ·  OK para assistir", x, y + 37, selected, 1);
    } else {
      const RbtvGame *g = &games.games[i]; char title[320], sub[220];
      snprintf(title, sizeof title, "%s  %s  %s", g->homeName[0] ? g->homeName : "Jogo", g->hasScore ? "x" : "vs", g->awayName);
      if (g->hasScore) snprintf(title, sizeof title, "%s  %d - %d  %s", g->homeName, g->homeScore, g->awayScore, g->awayName);
      snprintf(sub, sizeof sub, "%s  ·  %s%s", rbtv_esporte(g->sportType), g->leagueName, rbtv_estado(g) == RBTV_LIVE ? "  ·  AO VIVO" : "");
      line(title, x, y, selected, 0); line(sub, x, y + 37, selected, 1);
    }
  }
  line("↑↓ escolher   ·   OK abrir   ·   Voltar", x, NV_TELA_H - 55, 0, 1);
}
