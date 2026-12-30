// app/dbg.h — hooks de debug do loop principal + ponte com o input do main
#pragma once
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include "sim.h"
#include "gfx.h"
#include "ui.h"

void dbgTick(double dt);              // chamado ao fim de cada quadro (WinMain)
void onKey(int vk, bool down);        // input do main — flyManual dispara teclas
