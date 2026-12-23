#ifndef NV_RBTVUI_H
#define NV_RBTVUI_H
#include <SDL2/SDL.h>
#include "rbtv.h"
void rbtvui_abrir(void);
void rbtvui_evento(const SDL_Event *e);
void rbtvui_atualizar(Uint32 agora);
void rbtvui_desenhar(void);
int rbtvui_quer_sair(void);
int rbtvui_tocar(RbtvGame *game, RbtvStream *stream);
#endif
